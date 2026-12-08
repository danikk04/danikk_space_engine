#include <cmath>
#include <limits>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_voxel_octree_generator.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	PlanetVoxelOctreeNode::PlanetVoxelOctreeNode()
	{
		for(uint32 index = 0; index < 8; ++index)
		{
			child_indices[index] = planet_voxel_octree_invalid_index;
		}
		for(uint32 index = 0; index < 64; ++index)
		{
			atlas_slots[index] = -1;
		}
	}

	PlanetVoxelOctreeGenerator& getPlanetVoxelOctreeGenerator()
	{
		static PlanetVoxelOctreeGenerator generator;
		return generator;
	}

	size_t PlanetVoxelOctreeGenerator::voxelIndex(uint32 x, uint32 y, uint32 z)
	{
		return (static_cast<size_t>(z) * planet_voxel_octree_voxels_per_axis + y)
			* planet_voxel_octree_voxels_per_axis + x;
	}

	std::shared_ptr<PlanetTerrainEdits> PlanetVoxelOctreeGenerator::copyTerrainEdits(const PlanetTerrainEdits& source)
	{
		std::shared_ptr<PlanetTerrainEdits> copy = std::make_shared<PlanetTerrainEdits>();
		copy->root_index = source.root_index;
		copy->root_center = source.root_center;
		copy->root_half_extent = source.root_half_extent;
		copy->next_order = source.next_order;
		for(size_t index = 0; index < source.nodes.slotCount(); ++index)
		{
			if(source.nodes.isOccupied(index))
			{
				copy->nodes.emplaceAt(index, source.nodes[index]);
			}
		}
		for(size_t index = 0; index < source.records.slotCount(); ++index)
		{
			if(source.records.isOccupied(index))
			{
				copy->records.emplaceAt(index, source.records[index]);
			}
		}
		copy->ids = source.ids;
		copy->locations = source.locations;
		return copy;
	}

	double PlanetVoxelOctreeGenerator::sampleDensity(const GenerationJob& job, const glm::dvec3& position)
	{
		double density = job.planet->terrain_generator.sampleDensity(position, voxel_size);
		for(PlanetTerrainEditId edit_id : job.terrain_edits->iteratePoint(position))
		{
			density = job.terrain_edits->records[edit_id].applyToScalarField(position, density);
		}
		return density;
	}

	MaterialId PlanetVoxelOctreeGenerator::sampleMaterial(const GenerationJob& job, const glm::dvec3& position)
	{
		MaterialId material = job.planet->terrain_generator.sampleMaterial(position);
		for(PlanetTerrainEditId edit_id : job.terrain_edits->iteratePoint(position))
		{
			material = job.terrain_edits->records[edit_id].applyToMaterial(position, material);
		}
		return material;
	}

	void PlanetVoxelOctreeGenerator::generate(void* argument)
	{
		GenerationJob& job = *static_cast<GenerationJob*>(argument);
		std::shared_ptr<PlanetVoxelOctreeSnapshot> snapshot = std::make_shared<PlanetVoxelOctreeSnapshot>();
		snapshot->nodes = danikk_framework::DynamicArray<PlanetVoxelOctreeNode>(
			planet_voxel_octree_node_count, PlanetVoxelOctreeNode{});
		snapshot->atlas_materials = danikk_framework::DynamicArray<uint8>(atlas_byte_count, 0);
		snapshot->origin = job.origin;
		snapshot->planet_id = job.planet->id;
		snapshot->terrain_revision = job.terrain_revision;
		snapshot->lod_level = 0;
		for(uint32 octant = 0; octant < 8; ++octant)
		{
			snapshot->nodes[0].child_indices[octant] = 1 + octant;
		}
		for(uint32 level_1_index = 0; level_1_index < planet_voxel_octree_level_1_node_count; ++level_1_index)
		{
			PlanetVoxelOctreeNode& node = snapshot->nodes[1 + level_1_index];
			for(uint32 octant = 0; octant < 8; ++octant)
			{
				node.child_indices[octant] = 9 + level_1_index * 8 + octant;
			}
		}
		for(uint32 level_2_index = 0; level_2_index < planet_voxel_octree_level_2_node_count; ++level_2_index)
		{
			PlanetVoxelOctreeNode& node = snapshot->nodes[9 + level_2_index];
			for(uint32 octant = 0; octant < 8; ++octant)
			{
				node.child_indices[octant] = 73 + level_2_index * 8 + octant;
			}
		}
		for(uint32 level_3_index = 0; level_3_index < planet_voxel_octree_level_3_node_count; ++level_3_index)
		{
			PlanetVoxelOctreeNode& node = snapshot->nodes[73 + level_3_index];
			for(uint32 octant = 0; octant < 8; ++octant)
			{
				node.child_indices[octant] = planet_voxel_octree_leaf_node_offset + level_3_index * 8 + octant;
			}
		}
		danikk_framework::DynamicArray<float> densities(voxel_count, 0.0f);
		for(uint32 z = 0; z < planet_voxel_octree_voxels_per_axis; ++z)
		{
			for(uint32 y = 0; y < planet_voxel_octree_voxels_per_axis; ++y)
			{
				for(uint32 x = 0; x < planet_voxel_octree_voxels_per_axis; ++x)
				{
					const glm::dvec3 position = job.origin + (glm::dvec3(x, y, z) + glm::dvec3(0.5)) * voxel_size;
					densities[voxelIndex(x, y, z)] = static_cast<float>(sampleDensity(job, position));
				}
			}
		}
		const bool has_edits = !job.terrain_edits->ids.empty();
		for(uint32 z = 0; z < planet_voxel_octree_voxels_per_axis; ++z)
		{
			for(uint32 y = 0; y < planet_voxel_octree_voxels_per_axis; ++y)
			{
				for(uint32 x = 0; x < planet_voxel_octree_voxels_per_axis; ++x)
				{
					const size_t index = voxelIndex(x, y, z);
					if(densities[index] <= 0.0f)
					{
						continue;
					}
					const glm::dvec3 position = job.origin + (glm::dvec3(x, y, z) + glm::dvec3(0.5)) * voxel_size;
					bool is_surface_voxel = false;
					if(x > 0)
					{
						is_surface_voxel = densities[voxelIndex(x - 1, y, z)] <= 0.0f;
					}
					else
					{
						is_surface_voxel = sampleDensity(job, position - glm::dvec3(voxel_size, 0.0, 0.0)) <= 0.0;
					}
					if(!is_surface_voxel)
					{
						if(x + 1 < planet_voxel_octree_voxels_per_axis)
						{
							is_surface_voxel = densities[voxelIndex(x + 1, y, z)] <= 0.0f;
						}
						else
						{
							is_surface_voxel = sampleDensity(job, position + glm::dvec3(voxel_size, 0.0, 0.0)) <= 0.0;
						}
					}
					if(!is_surface_voxel)
					{
						if(y > 0)
						{
							is_surface_voxel = densities[voxelIndex(x, y - 1, z)] <= 0.0f;
						}
						else
						{
							is_surface_voxel = sampleDensity(job, position - glm::dvec3(0.0, voxel_size, 0.0)) <= 0.0;
						}
					}
					if(!is_surface_voxel)
					{
						if(y + 1 < planet_voxel_octree_voxels_per_axis)
						{
							is_surface_voxel = densities[voxelIndex(x, y + 1, z)] <= 0.0f;
						}
						else
						{
							is_surface_voxel = sampleDensity(job, position + glm::dvec3(0.0, voxel_size, 0.0)) <= 0.0;
						}
					}
					if(!is_surface_voxel)
					{
						if(z > 0)
						{
							is_surface_voxel = densities[voxelIndex(x, y, z - 1)] <= 0.0f;
						}
						else
						{
							is_surface_voxel = sampleDensity(job, position - glm::dvec3(0.0, 0.0, voxel_size)) <= 0.0;
						}
					}
					if(!is_surface_voxel)
					{
						if(z + 1 < planet_voxel_octree_voxels_per_axis)
						{
							is_surface_voxel = densities[voxelIndex(x, y, z + 1)] <= 0.0f;
						}
						else
						{
							is_surface_voxel = sampleDensity(job, position + glm::dvec3(0.0, 0.0, voxel_size)) <= 0.0;
						}
					}
					if(!is_surface_voxel)
					{
						continue;
					}
					MaterialId material = default_materials::stone;
					if(has_edits || densities[index] <= 6.0f)
					{
						material = sampleMaterial(job, position);
					}
					if(material == default_materials::void_material)
					{
						material = default_materials::stone;
					}
					snapshot->atlas_materials[index] = static_cast<uint8>(material);
					const uint32 brick_x = x / planet_voxel_octree_brick_size;
					const uint32 brick_y = y / planet_voxel_octree_brick_size;
					const uint32 brick_z = z / planet_voxel_octree_brick_size;
					const uint32 root_octant = ((brick_x >> 5u) & 1u) | (((brick_y >> 5u) & 1u) << 1u)
						| (((brick_z >> 5u) & 1u) << 2u);
					const uint32 level_1_octant = ((brick_x >> 4u) & 1u) | (((brick_y >> 4u) & 1u) << 1u)
						| (((brick_z >> 4u) & 1u) << 2u);
					const uint32 level_1_index = root_octant;
					const uint32 level_2_index = level_1_index * 8 + level_1_octant;
					const uint32 level_2_octant = ((brick_x >> 3u) & 1u) | (((brick_y >> 3u) & 1u) << 1u)
						| (((brick_z >> 3u) & 1u) << 2u);
					const uint32 level_3_index = level_2_index * 8 + level_2_octant;
					const uint32 level_3_octant = ((brick_x >> 2u) & 1u) | (((brick_y >> 2u) & 1u) << 1u)
						| (((brick_z >> 2u) & 1u) << 2u);
					const uint32 leaf_index = planet_voxel_octree_leaf_node_offset + level_3_index * 8 + level_3_octant;
					const uint32 local_slot = (brick_x & 3u) | ((brick_y & 3u) << 2u) | ((brick_z & 3u) << 4u);
					const int32 atlas_slot = static_cast<int32>((brick_z * planet_voxel_octree_bricks_per_axis + brick_y)
						* planet_voxel_octree_bricks_per_axis + brick_x);
				snapshot->nodes[leaf_index].atlas_slots[local_slot] = atlas_slot;
				}
			}
		}
		job.result = std::move(snapshot);
	}

	void PlanetVoxelOctreeGenerator::pollGeneration()
	{
		if(!job.active || !job.task.isEnd())
		{
			return;
		}
		job.task.waitFor();
		job.active = false;
		job.planet = nullptr;
		job.terrain_edits.reset();
		if(job.result != nullptr)
		{
			job.result->revision = next_snapshot_revision++;
			published_snapshot.store(std::move(job.result));
		}
	}

	void PlanetVoxelOctreeGenerator::tick()
	{
		pollGeneration();
		CameraSystem& camera = getCameraSystem();
		const glm::dvec3 world_camera_position = camera.getWorldPosition();
		const PlanetData* selected_planet = nullptr;
		glm::dvec3 selected_local_camera(0.0);
		double selected_height = std::numeric_limits<double>::infinity();
		uint64 selected_revision = 0;
		for(const PlanetData& planet : getPlanetSystem().getPlanets())
		{
			std::lock_guard terrain_lock(planet.terrain_edit_mutex);
			const WorldBody& body = getWorldBodySystem().getWorldBody(planet.world_body_id);
			const glm::dvec3 local_position = glm::conjugate(body.rotation) * (world_camera_position - body.position);
			const double height = getPlanetSystem().getPlanetHeightAboveSurface(planet.id, local_position);
			if(std::abs(height) < std::abs(selected_height))
			{
				selected_planet = &planet;
				selected_local_camera = local_position;
				selected_height = height;
				selected_revision = planet.terrain_revision;
			}
		}
		if(selected_planet == nullptr)
		{
			selected_planet_id.store(0);
			return;
		}
		selected_planet_id.store(selected_planet->id);
		glm::dvec3 generation_position = selected_local_camera;
		if(std::abs(selected_height) > region_size * 0.5 && glm::dot(generation_position, generation_position) > 0.0)
		{
			generation_position -= glm::normalize(generation_position) * selected_height;
		}
		const auto snapshot = getSnapshot();
		bool camera_inside_rebuild_margin = false;
		if(snapshot != nullptr && snapshot->planet_id == selected_planet->id)
		{
			const glm::dvec3 local = generation_position - snapshot->origin;
			camera_inside_rebuild_margin = glm::all(glm::greaterThanEqual(local, glm::dvec3(rebuild_margin)))
				&& glm::all(glm::lessThanEqual(local, glm::dvec3(region_size - rebuild_margin)));
		}
		const bool needs_generation = snapshot == nullptr || snapshot->planet_id != selected_planet->id
			|| snapshot->terrain_revision != selected_revision || !camera_inside_rebuild_margin;
		if(!needs_generation || job.active)
		{
			return;
		}
		glm::dvec3 origin;
		for(uint32 axis = 0; axis < 3; ++axis)
		{
			origin[axis] = std::floor((generation_position[axis] - region_size * 0.5) / 2.0) * 2.0;
		}
		job.planet = selected_planet;
		{
			std::lock_guard terrain_lock(selected_planet->terrain_edit_mutex);
			job.terrain_revision = selected_planet->terrain_revision;
			job.terrain_edits = copyTerrainEdits(selected_planet->terrain_edits);
		}
		job.origin = origin;
		job.result.reset();
		job.active = true;
		job.task = Task(&PlanetVoxelOctreeGenerator::generate, &job);
		job.task.run();
	}

	void PlanetVoxelOctreeGenerator::shutdown()
	{
		if(job.active)
		{
			job.task.waitFor();
			job.active = false;
		}
		job.result.reset();
		job.terrain_edits.reset();
		job.planet = nullptr;
		published_snapshot.store(nullptr);
		selected_planet_id.store(0);
	}

	std::shared_ptr<const PlanetVoxelOctreeSnapshot> PlanetVoxelOctreeGenerator::getSnapshot() const
	{
		return published_snapshot.load();
	}

	PlanetId PlanetVoxelOctreeGenerator::getSelectedPlanetId() const
	{
		return selected_planet_id.load();
	}
}

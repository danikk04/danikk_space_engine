#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_voxel_octree_generator.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/raycast/raycast.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <limits>

namespace danikk_space_engine
{
	PlanetVoxelOctreeNode::PlanetVoxelOctreeNode()
	{
		for(uint32 index = 0; index < 8; ++index)
		{
			child_indices[index] = planet_voxel_octree_invalid_index;
		}
		atlas_slot = -1;
	}

	PlanetVoxelOctreeGenerator& getPlanetVoxelOctreeGenerator()
	{
		static PlanetVoxelOctreeGenerator generator;
		return generator;
	}

	size_t PlanetVoxelOctreeGenerator::chunkVoxelIndex(uint32 x, uint32 y, uint32 z)
	{
		return (static_cast<size_t>(z) * planet_voxel_octree_chunk_voxels_per_axis + y)
			* planet_voxel_octree_chunk_voxels_per_axis + x;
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
		std::shared_ptr<PlanetVoxelOctreeChunkData> chunk = std::make_shared<PlanetVoxelOctreeChunkData>();
		chunk->material_ids = danikk_framework::DynamicArray<uint8>(chunk_voxel_count, 0);
		chunk->origin = job.chunk_origin;
		chunk->planet_id = job.planet->id;
		chunk->terrain_revision = job.terrain_revision;
		danikk_framework::DynamicArray<float> densities(chunk_voxel_count, 0.0f);
		for(uint32 z = 0; z < planet_voxel_octree_chunk_voxels_per_axis; ++z)
		{
			for(uint32 y = 0; y < planet_voxel_octree_chunk_voxels_per_axis; ++y)
			{
				for(uint32 x = 0; x < planet_voxel_octree_chunk_voxels_per_axis; ++x)
				{
					const glm::dvec3 position = job.chunk_origin
						+ (glm::dvec3(x, y, z) + glm::dvec3(0.5)) * voxel_size;
					densities[chunkVoxelIndex(x, y, z)] = static_cast<float>(sampleDensity(job, position));
				}
			}
		}
		const bool has_edits = !job.terrain_edits->ids.empty();
		for(uint32 z = 0; z < planet_voxel_octree_chunk_voxels_per_axis; ++z)
		{
			for(uint32 y = 0; y < planet_voxel_octree_chunk_voxels_per_axis; ++y)
			{
				for(uint32 x = 0; x < planet_voxel_octree_chunk_voxels_per_axis; ++x)
				{
					const size_t local_index = chunkVoxelIndex(x, y, z);
					if(densities[local_index] <= 0.0f)
					{
						continue;
					}
					const glm::dvec3 position = job.chunk_origin
						+ (glm::dvec3(x, y, z) + glm::dvec3(0.5)) * voxel_size;
					bool is_surface_voxel = false;
					if(x > 0)
					{
						is_surface_voxel = densities[chunkVoxelIndex(x - 1, y, z)] <= 0.0f;
					}
					else
					{
						is_surface_voxel = sampleDensity(job, position - glm::dvec3(voxel_size, 0.0, 0.0)) <= 0.0;
					}
					if(!is_surface_voxel)
					{
						if(x + 1 < planet_voxel_octree_chunk_voxels_per_axis)
						{
							is_surface_voxel = densities[chunkVoxelIndex(x + 1, y, z)] <= 0.0f;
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
							is_surface_voxel = densities[chunkVoxelIndex(x, y - 1, z)] <= 0.0f;
						}
						else
						{
							is_surface_voxel = sampleDensity(job, position - glm::dvec3(0.0, voxel_size, 0.0)) <= 0.0;
						}
					}
					if(!is_surface_voxel)
					{
						if(y + 1 < planet_voxel_octree_chunk_voxels_per_axis)
						{
							is_surface_voxel = densities[chunkVoxelIndex(x, y + 1, z)] <= 0.0f;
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
							is_surface_voxel = densities[chunkVoxelIndex(x, y, z - 1)] <= 0.0f;
						}
						else
						{
							is_surface_voxel = sampleDensity(job, position - glm::dvec3(0.0, 0.0, voxel_size)) <= 0.0;
						}
					}
					if(!is_surface_voxel)
					{
						if(z + 1 < planet_voxel_octree_chunk_voxels_per_axis)
						{
							is_surface_voxel = densities[chunkVoxelIndex(x, y, z + 1)] <= 0.0f;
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
					if(has_edits || densities[local_index] <= 6.0f)
					{
						material = sampleMaterial(job, position);
					}
					if(material == default_materials::void_material)
					{
						material = default_materials::stone;
					}
					chunk->material_ids[local_index] = static_cast<uint8>(material);
				}
			}
		}
		job.result = std::move(chunk);
	}

	size_t PlanetVoxelOctreeGenerator::findCachedChunk(
		const danikk_framework::DynamicArray<std::shared_ptr<PlanetVoxelOctreeChunkData>>& cache,
		PlanetId planet_id, const glm::dvec3& origin)
	{
		for(size_t index = 0; index < cache.size(); ++index)
		{
			if(cache[index]->planet_id == planet_id && glm::all(glm::equal(cache[index]->origin, origin)))
			{
				return index;
			}
		}
		return static_cast<size_t>(-1);
	}

	std::shared_ptr<PlanetVoxelOctreeSnapshot> PlanetVoxelOctreeGenerator::createRenderSnapshot(
		PlanetId planet_id, const glm::dvec3& window_origin)
	{
		std::shared_ptr<PlanetVoxelOctreeSnapshot> snapshot = std::make_shared<PlanetVoxelOctreeSnapshot>();
		snapshot->nodes = danikk_framework::DynamicArray<PlanetVoxelOctreeNode>(planet_voxel_octree_max_node_count);
		if(snapshot->nodes.capacity() != planet_voxel_octree_max_node_count)
		{
			formatFatalError("Cannot reserve fixed planet voxel octree node capacity");
		}
		snapshot->nodes.pushCtor();
		snapshot->origin = window_origin;
		snapshot->planet_id = planet_id;
		snapshot->revision = next_snapshot_revision++;
		snapshot->lod_level = 0;
		const glm::dvec3 window_maximum = window_origin + glm::dvec3(render_window_size);
		for(size_t chunk_index = 0; chunk_index < chunk_cache.size(); ++chunk_index)
		{
			const std::shared_ptr<PlanetVoxelOctreeChunkData>& chunk = chunk_cache[chunk_index];
			if(chunk->planet_id != planet_id || glm::any(glm::lessThan(chunk->origin, window_origin))
				|| glm::any(glm::greaterThanEqual(chunk->origin, window_maximum)))
			{
				continue;
			}
			const glm::ivec3 chunk_coordinate = glm::ivec3(glm::round((chunk->origin - window_origin) / chunk_world_size));
			if(glm::any(glm::lessThan(chunk_coordinate, glm::ivec3(0)))
				|| glm::any(glm::greaterThanEqual(chunk_coordinate,
					glm::ivec3(planet_voxel_octree_chunks_per_window_axis))))
			{
				continue;
			}
			snapshot->chunks.pushMove(std::shared_ptr<const PlanetVoxelOctreeChunkData>(chunk));
			uint32 node_index = 0;
			for(int32 bit = 8; bit >= 0; --bit)
			{
				const uint32 octant = ((static_cast<uint32>(chunk_coordinate.x) >> bit) & 1u)
					| (((static_cast<uint32>(chunk_coordinate.y) >> bit) & 1u) << 1u)
					| (((static_cast<uint32>(chunk_coordinate.z) >> bit) & 1u) << 2u);
				uint32 child_index = snapshot->nodes[node_index].child_indices[octant];
				if(child_index == planet_voxel_octree_invalid_index)
				{
					if(snapshot->nodes.size() >= planet_voxel_octree_max_node_count)
					{
						formatFatalError("Planet voxel octree exceeded its fixed node capacity");
					}
					child_index = static_cast<uint32>(snapshot->nodes.size());
					snapshot->nodes.pushCtor();
					snapshot->nodes[node_index].child_indices[octant] = child_index;
				}
				node_index = child_index;
			}
			snapshot->nodes[node_index].atlas_slot = static_cast<int32>(chunk->atlas_slot);
		}
		return snapshot;
	}

	void PlanetVoxelOctreeGenerator::updateLookTarget()
	{
		const RaycastHit hit = getRaycastSystem().castFromCamera(target_raycast_max_distance);
		if(!hit.hit || !hit.hit_terrain || !getPlanetSystem().isPlanet(hit.planet_id))
		{
			has_target_region = false;
			return;
		}
		const PlanetData& planet = getPlanetSystem().getPlanet(hit.planet_id);
		const WorldBody& body = getWorldBodySystem().getWorldBody(planet.world_body_id);
		const glm::dvec3 local_hit = glm::conjugate(body.rotation) * (hit.position - body.position);
		const glm::dvec3 region_origin = glm::floor(local_hit / generation_region_size) * generation_region_size;
		has_target_region = true;
		target_planet_id = hit.planet_id;
		target_region_origin = region_origin;
	}

	void PlanetVoxelOctreeGenerator::updateRenderWindow()
	{
		CameraSystem& camera = getCameraSystem();
		const glm::dvec3 world_camera_position = camera.getWorldPosition();
		const PlanetData* selected_planet = nullptr;
		glm::dvec3 selected_local_camera(0.0);
		double selected_height = std::numeric_limits<double>::infinity();
		for(const PlanetData& planet : getPlanetSystem().getPlanets())
		{
			std::lock_guard terrain_lock(planet.terrain_edit_mutex);
			const WorldBody& body = getWorldBodySystem().getWorldBody(planet.world_body_id);
			const glm::dvec3 local_position = glm::conjugate(body.rotation)
				* (world_camera_position - body.position);
			const double height = getPlanetSystem().getPlanetHeightAboveSurface(planet.id, local_position);
			if(std::abs(height) < std::abs(selected_height))
			{
				selected_planet = &planet;
				selected_local_camera = local_position;
				selected_height = height;
			}
		}
		if(selected_planet == nullptr)
		{
			if(has_render_window)
			{
				published_snapshot.store(nullptr);
			}
			has_render_window = false;
			render_planet_id = 0;
			selected_planet_id.store(0);
			return;
		}
		constexpr double render_window_reanchor_distance = render_window_size / 8.0;
		const glm::dvec3 window_origin = glm::floor(
			(selected_local_camera - glm::dvec3(render_window_size * 0.5))
			/ render_window_reanchor_distance) * render_window_reanchor_distance;
		const bool window_changed = !has_render_window || render_planet_id != selected_planet->id
			|| glm::any(glm::notEqual(render_window_origin, window_origin));
		render_planet_id = selected_planet->id;
		render_window_origin = window_origin;
		has_render_window = true;
		selected_planet_id.store(render_planet_id);
		if(window_changed || render_snapshot_dirty)
		{
			published_snapshot.store(createRenderSnapshot(render_planet_id, render_window_origin));
			render_snapshot_dirty = false;
		}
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
			const size_t cache_index = findCachedChunk(chunk_cache, job.result->planet_id, job.result->origin);
			size_t stored_index = cache_index;
			if(cache_index == static_cast<size_t>(-1))
			{
				if(chunk_cache.size() >= planet_voxel_octree_max_cached_chunk_count)
				{
					formatFatalError("Planet voxel texture atlas exceeded its fixed 4096 chunk slots");
				}
				job.result->atlas_slot = static_cast<uint32>(chunk_cache.size());
				chunk_cache.pushMove(job.result);
				stored_index = chunk_cache.size() - 1;
			}
			else
			{
				job.result->atlas_slot = chunk_cache[cache_index]->atlas_slot;
				chunk_cache[cache_index] = job.result;
			}
			const PlanetVoxelOctreeChunkData& completed_chunk = *chunk_cache[stored_index];
			if(has_render_window && completed_chunk.planet_id == render_planet_id
				&& glm::all(glm::greaterThanEqual(completed_chunk.origin, render_window_origin))
				&& glm::all(glm::lessThan(completed_chunk.origin,
					render_window_origin + glm::dvec3(render_window_size))))
			{
				render_snapshot_dirty = true;
			}
		}
		else
		{
			job.result.reset();
		}
	}

	void PlanetVoxelOctreeGenerator::tick()
	{
		if(ticks_until_target_refresh == 0)
		{
			updateLookTarget();
			ticks_until_target_refresh = target_refresh_tick_period;
		}
		else
		{
			--ticks_until_target_refresh;
		}
		pollGeneration();
		updateRenderWindow();
		if(has_target_region)
		{
			const PlanetData& planet = getPlanetSystem().getPlanet(target_planet_id);
			std::lock_guard terrain_lock(planet.terrain_edit_mutex);
			target_terrain_revision = planet.terrain_revision;
		}
		if(!has_target_region)
		{
			return;
		}
		if(job.active)
		{
			return;
		}
		for(uint32 z = 0; z < chunks_per_region_axis; ++z)
		{
			for(uint32 y = 0; y < chunks_per_region_axis; ++y)
			{
				for(uint32 x = 0; x < chunks_per_region_axis; ++x)
				{
					const glm::dvec3 chunk_origin = target_region_origin + glm::dvec3(x, y, z) * chunk_world_size;
					const size_t cache_index = findCachedChunk(chunk_cache, target_planet_id, chunk_origin);
					if(cache_index != static_cast<size_t>(-1)
						&& chunk_cache[cache_index]->terrain_revision == target_terrain_revision)
					{
						continue;
					}
					job.planet = &getPlanetSystem().getPlanet(target_planet_id);
					{
						std::lock_guard terrain_lock(job.planet->terrain_edit_mutex);
						job.terrain_revision = job.planet->terrain_revision;
						target_terrain_revision = job.terrain_revision;
						job.terrain_edits = copyTerrainEdits(job.planet->terrain_edits);
					}
					job.chunk_origin = chunk_origin;
					job.result.reset();
					job.active = true;
					job.task = Task(&PlanetVoxelOctreeGenerator::generate, &job);
					job.task.run();
					return;
				}
			}
		}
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
		has_render_window = false;
		render_planet_id = 0;
		render_snapshot_dirty = false;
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

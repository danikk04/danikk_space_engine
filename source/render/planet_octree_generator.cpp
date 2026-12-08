#include <cmath>
#include <limits>

#include <danikk_framework/log.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_octree_generator.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	PlanetOctreeGenerator& getPlanetOctreeGenerator()
	{
		static PlanetOctreeGenerator generator;
		return generator;
	}

	double PlanetOctreeGenerator::nodeSize(uint32 lod_level)
	{
		return std::ldexp(smallest_node_size, static_cast<int>(lod_level));
	}

	double PlanetOctreeGenerator::lodRadius(uint32 lod_level)
	{
		return std::ldexp(smallest_lod_radius, static_cast<int>(lod_level));
	}

	size_t PlanetOctreeGenerator::sampleIndex(uint32 x, uint32 y, uint32 z)
	{
		return (static_cast<size_t>(z) * samples_per_axis + y) * samples_per_axis + x;
	}

	std::shared_ptr<PlanetTerrainEdits> PlanetOctreeGenerator::copyTerrainEdits(const PlanetTerrainEdits& source)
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

	double PlanetOctreeGenerator::sampleDensity(const GenerationJob& job,
		const glm::dvec3& position, double sample_step)
	{
		double density = job.planet->terrain_generator.sampleDensity(position, sample_step);
		for(PlanetTerrainEditId edit_id : job.terrain_edits->iteratePoint(position))
		{
			density = job.terrain_edits->records[edit_id].applyToScalarField(position, density);
		}
		return density;
	}

	MaterialId PlanetOctreeGenerator::sampleMaterial(const GenerationJob& job, const glm::dvec3& position)
	{
		MaterialId material = job.planet->terrain_generator.sampleMaterial(position);
		for(PlanetTerrainEditId edit_id : job.terrain_edits->iteratePoint(position))
		{
			material = job.terrain_edits->records[edit_id].applyToMaterial(position, material);
		}
		return material;
	}

	uint32 PlanetOctreeGenerator::appendNode(PlanetOctreeSnapshot& snapshot, const PlanetOctreeNode& node)
	{
		if(snapshot.nodes.size() >= maximum_node_count)
		{
			formatFatalError("Planet octree exceeded its fixed 128 MiB node buffer (% nodes)", maximum_node_count);
		}
		snapshot.nodes.push(node);
		return static_cast<uint32>(snapshot.nodes.size() - 1);
	}

	void PlanetOctreeGenerator::expandRootToContain(PlanetOctreeSnapshot& snapshot,
		const glm::vec3& minimum, const glm::vec3& maximum)
	{
		while(true)
		{
			PlanetOctreeNode& root = snapshot.nodes[snapshot.root_index];
			const glm::vec3 root_minimum = root.center - glm::vec3(root.half_extent);
			const glm::vec3 root_maximum = root.center + glm::vec3(root.half_extent);
			if(glm::all(glm::greaterThanEqual(minimum, root_minimum))
				&& glm::all(glm::lessThanEqual(maximum, root_maximum)))
			{
				return;
			}
			const float old_half_extent = root.half_extent;
			glm::vec3 expansion_direction;
			for(uint32 axis = 0; axis < 3; ++axis)
			{
				expansion_direction[axis] = (minimum[axis] + maximum[axis]) * 0.5f < root.center[axis] ? -1.0f : 1.0f;
			}
			PlanetOctreeNode new_root{};
			new_root.half_extent = old_half_extent * 2.0f;
			new_root.center = root.center + expansion_direction * old_half_extent;
			const uint32 old_root_index = snapshot.root_index;
			const uint32 new_root_index = appendNode(snapshot, new_root);
			const uint32 old_root_octant = (expansion_direction.x < 0.0f ? 1u : 0u)
				| (expansion_direction.y < 0.0f ? 2u : 0u)
				| (expansion_direction.z < 0.0f ? 4u : 0u);
			snapshot.nodes[new_root_index].child_indices[old_root_octant] = old_root_index;
			snapshot.nodes[new_root_index].child_count = 1;
			snapshot.root_index = new_root_index;
		}
	}

	void PlanetOctreeGenerator::insertSurface(PlanetOctreeSnapshot& snapshot, const glm::vec3& center,
		float half_extent, const glm::vec3& normal, uint32 material_id, uint32 lod_level)
	{
		const glm::vec3 minimum = center - glm::vec3(half_extent);
		const glm::vec3 maximum = center + glm::vec3(half_extent);
		expandRootToContain(snapshot, minimum, maximum);
		uint32 node_index = snapshot.root_index;
		while(snapshot.nodes[node_index].half_extent > half_extent + half_extent * 1e-5f)
		{
			const glm::vec3 node_center = snapshot.nodes[node_index].center;
			const uint32 child_octant = (center.x >= node_center.x ? 1u : 0u)
				| (center.y >= node_center.y ? 2u : 0u)
				| (center.z >= node_center.z ? 4u : 0u);
			uint32 child_index = snapshot.nodes[node_index].child_indices[child_octant];
			if(child_index == invalid_node)
			{
				const float child_half_extent = snapshot.nodes[node_index].half_extent * 0.5f;
				PlanetOctreeNode child{};
				child.half_extent = child_half_extent;
				child.center = node_center + glm::vec3(
					(child_octant & 1u) != 0u ? child_half_extent : -child_half_extent,
					(child_octant & 2u) != 0u ? child_half_extent : -child_half_extent,
					(child_octant & 4u) != 0u ? child_half_extent : -child_half_extent);
				child_index = appendNode(snapshot, child);
				snapshot.nodes[node_index].child_indices[child_octant] = child_index;
				++snapshot.nodes[node_index].child_count;
			}
			node_index = child_index;
		}
		PlanetOctreeNode& node = snapshot.nodes[node_index];
		node.surface_normal = normal;
		node.material_id = material_id;
		node.lod_level = lod_level;
		node.flags |= surface_flag;
	}

	void PlanetOctreeGenerator::generate(void* argument)
	{
		GenerationJob& job = *static_cast<GenerationJob*>(argument);
		std::shared_ptr<PlanetOctreeSnapshot> snapshot = std::make_shared<PlanetOctreeSnapshot>();
		snapshot->nodes = danikk_framework::DynamicArray<PlanetOctreeNode>(maximum_node_count);
		if(snapshot->nodes.capacity() != maximum_node_count)
		{
			formatFatalError("Cannot reserve the fixed 128 MiB planet octree node buffer");
		}
		snapshot->anchor = job.camera_position;
		snapshot->planet_id = job.planet->id;
		snapshot->terrain_revision = job.terrain_revision;
		PlanetOctreeNode root{};
		root.center = glm::vec3(0.25f);
		root.half_extent = 0.25f;
		snapshot->root_index = appendNode(*snapshot, root);
		constexpr uint32 corner_offsets[8] = {
			0, 1, samples_per_axis, samples_per_axis + 1,
			samples_per_axis * samples_per_axis,
			samples_per_axis * samples_per_axis + 1,
			samples_per_axis * samples_per_axis + samples_per_axis,
			samples_per_axis * samples_per_axis + samples_per_axis + 1};
		constexpr uint32 edge_corners[12][2] = {
			{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3},
			{4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
		constexpr size_t sample_count = static_cast<size_t>(samples_per_axis) * samples_per_axis * samples_per_axis;
		danikk_framework::DynamicArray<float> densities(sample_count, 0.0f);
		for(int lod = static_cast<int>(lod_count) - 1; lod >= 0; --lod)
		{
			const double step = nodeSize(static_cast<uint32>(lod));
			const double radius = lodRadius(static_cast<uint32>(lod));
			const double inner_radius = lod == 0 ? 0.0 : radius * 0.5;
			const glm::dvec3 origin = job.camera_position - glm::dvec3(radius);
			for(uint32 z = 0; z < samples_per_axis; ++z)
			{
				for(uint32 y = 0; y < samples_per_axis; ++y)
				{
					for(uint32 x = 0; x < samples_per_axis; ++x)
					{
						const glm::dvec3 position = origin + glm::dvec3(x, y, z) * step;
						densities[sampleIndex(x, y, z)] = static_cast<float>(sampleDensity(job, position, step) / step);
					}
				}
			}
			for(uint32 z = 0; z < cells_per_axis; ++z)
			{
				for(uint32 y = 0; y < cells_per_axis; ++y)
				{
					for(uint32 x = 0; x < cells_per_axis; ++x)
					{
						const size_t base = sampleIndex(x, y, z);
						float corner_density[8];
						uint32 solid_corners = 0;
						for(uint32 corner = 0; corner < 8; ++corner)
						{
							corner_density[corner] = densities[base + corner_offsets[corner]];
							if(corner_density[corner] > 0.0f)
							{
								solid_corners |= 1u << corner;
							}
						}
						if(solid_corners == 0u || solid_corners == 0xffu)
						{
							continue;
						}
						const glm::dvec3 cell_center = origin + (glm::dvec3(x, y, z) + glm::dvec3(0.5)) * step;
						const glm::dvec3 relative_center = cell_center - job.camera_position;
						const glm::dvec3 absolute_center = glm::abs(relative_center);
						const double outer_axis = glm::max(absolute_center.x, glm::max(absolute_center.y, absolute_center.z));
						if(outer_axis + step * 0.5 > radius + 1e-6
							|| (lod > 0 && outer_axis - step * 0.5 < inner_radius - 1e-6))
						{
							continue;
						}
						glm::dvec3 crossing_sum(0.0);
						uint32 crossing_count = 0;
						for(uint32 edge = 0; edge < 12; ++edge)
						{
							const uint32 first = edge_corners[edge][0];
							const uint32 second = edge_corners[edge][1];
							if((corner_density[first] > 0.0f) == (corner_density[second] > 0.0f))
							{
								continue;
							}
							const double fraction = glm::clamp(
								static_cast<double>(corner_density[first] / (corner_density[first] - corner_density[second])), 0.0, 1.0);
							const glm::dvec3 first_position = origin + glm::dvec3(
								x + (first & 1u), y + ((first >> 1u) & 1u), z + ((first >> 2u) & 1u)) * step;
							const glm::dvec3 second_position = origin + glm::dvec3(
								x + (second & 1u), y + ((second >> 1u) & 1u), z + ((second >> 2u) & 1u)) * step;
							crossing_sum += glm::mix(first_position, second_position, fraction);
							++crossing_count;
						}
						if(crossing_count == 0)
						{
							continue;
						}
						const glm::dvec3 gradient(
							corner_density[1] + corner_density[3] + corner_density[5] + corner_density[7]
								- corner_density[0] - corner_density[2] - corner_density[4] - corner_density[6],
							corner_density[2] + corner_density[3] + corner_density[6] + corner_density[7]
								- corner_density[0] - corner_density[1] - corner_density[4] - corner_density[5],
							corner_density[4] + corner_density[5] + corner_density[6] + corner_density[7]
								- corner_density[0] - corner_density[1] - corner_density[2] - corner_density[3]);
						const glm::dvec3 normal = glm::dot(gradient, gradient) > 1e-16
							? -glm::normalize(gradient) : glm::normalize(cell_center);
						const glm::dvec3 surface_position = crossing_sum / static_cast<double>(crossing_count);
						MaterialId material = sampleMaterial(job, surface_position);
						if(material == default_materials::void_material)
						{
							material = default_materials::stone;
						}
						insertSurface(*snapshot, glm::vec3(cell_center - job.camera_position),
							static_cast<float>(step * 0.5), glm::vec3(normal), static_cast<uint32>(material),
							static_cast<uint32>(lod));
					}
				}
			}
		}
		job.result = std::move(snapshot);
	}

	void PlanetOctreeGenerator::pollGeneration()
	{
		if(!job.active || !job.task.isEnd())
		{
			return;
		}
		job.task.waitFor();
		job.active = false;
		job.planet = nullptr;
		if(job.result != nullptr)
		{
			job.result->revision = next_snapshot_revision++;
			published_snapshot.store(std::move(job.result));
		}
	}

	void PlanetOctreeGenerator::tick()
	{
		if(!lod_generation_enabled)
		{
			return;
		}
		pollGeneration();
		CameraSystem& camera = getCameraSystem();
		const glm::dvec3 world_camera_position = camera.getWorldPosition();
		const PlanetData* selected_planet = nullptr;
		glm::dvec3 selected_local_camera(0.0);
		double selected_height = std::numeric_limits<double>::infinity();
		uint64 selected_revision = 0;
		for(const PlanetData& planet_const : getPlanetSystem().getPlanets())
		{
			std::lock_guard terrain_lock(planet_const.terrain_edit_mutex);
			const WorldBody& body = getWorldBodySystem().getWorldBody(planet_const.world_body_id);
			const glm::dvec3 local_position = glm::conjugate(body.rotation) * (world_camera_position - body.position);
			const double height = getPlanetSystem().getPlanetHeightAboveSurface(planet_const.id, local_position);
			if(std::abs(height) < std::abs(selected_height))
			{
				selected_planet = &planet_const;
				selected_local_camera = local_position;
				selected_height = height;
				selected_revision = planet_const.terrain_revision;
			}
		}
		if(selected_planet == nullptr)
		{
			selected_planet_id.store(0);
			return;
		}
		selected_planet_id.store(selected_planet->id);
		glm::dvec3 generation_position = selected_local_camera;
		if(selected_height > lodRadius(lod_count - 1) * 0.25 && glm::dot(generation_position, generation_position) > 0.0)
		{
			generation_position -= glm::normalize(generation_position) * selected_height;
		}
		const auto snapshot = getSnapshot();
		const bool needs_generation = snapshot == nullptr || snapshot->planet_id != selected_planet->id
			|| snapshot->terrain_revision != selected_revision
			|| glm::dot(generation_position - last_generation_position, generation_position - last_generation_position)
				>= lodRadius(lod_count - 1) * lodRadius(lod_count - 1) * 0.0625;
		if(!needs_generation || job.active)
		{
			return;
		}
		last_generation_position = generation_position;
		job.planet = selected_planet;
		{
			std::lock_guard terrain_lock(selected_planet->terrain_edit_mutex);
			job.terrain_revision = selected_planet->terrain_revision;
			job.terrain_edits = copyTerrainEdits(selected_planet->terrain_edits);
		}
		job.camera_position = generation_position;
		job.result.reset();
		job.active = true;
		job.task = Task(&PlanetOctreeGenerator::generate, &job);
		job.task.run();
	}

	void PlanetOctreeGenerator::shutdown()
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

	std::shared_ptr<const PlanetOctreeSnapshot> PlanetOctreeGenerator::getSnapshot() const
	{
		return published_snapshot.load();
	}

	PlanetId PlanetOctreeGenerator::getSelectedPlanetId() const
	{
		return selected_planet_id.load();
	}
}

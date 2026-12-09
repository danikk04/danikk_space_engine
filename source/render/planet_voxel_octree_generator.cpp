#include <cmath>
#include <limits>

#include <danikk_framework/thread.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_voxel_octree_generator.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/raycast/raycast.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	PlanetVoxelOctreeNode::PlanetVoxelOctreeNode()
	{
		for(uint32 index = 0; index < 64; ++index)
		{
			child_indices[index] = planet_voxel_octree_invalid_index;
		}
	}

	PlanetVoxelOctreeGenerator& getPlanetVoxelOctreeGenerator()
	{
		static PlanetVoxelOctreeGenerator generator;
		return generator;
	}

	PlanetVoxelOctreeGenerator::PlanetVoxelOctreeGenerator()
		: chunk_lookup(chunk_lookup_capacity, ChunkLookupEntry{})
		, frontier_root_lookup(frontier_root_lookup_capacity, FrontierRootLookupEntry{})
	{
		worker_thread = std::thread(&PlanetVoxelOctreeGenerator::generationWorkerLoop, this);
	}

	PlanetVoxelOctreeGenerator::~PlanetVoxelOctreeGenerator()
	{
		shutdown();
	}

	void PlanetVoxelOctreeGenerator::generationWorkerLoop()
	{
		danikk_framework::thread_label = "VOXEL GENERATOR";
		std::unique_lock lock(worker_mutex);
		while(true)
		{
			if(worker_stop_requested)
			{
				return;
			}
			if(frontier_read_index >= frontier_paths.size() && frontier_read_index > 0)
			{
				frontier_paths.resize(0);
				frontier_read_index = 0;
			}
			publishSnapshotIfDue();
			if(frontier_read_index < frontier_paths.size())
			{
				processGenerationCandidate(lock);
				continue;
			}
			if(render_snapshot_dirty && has_published_snapshot)
			{
				worker_condition.wait_until(lock, last_snapshot_publish_time + std::chrono::seconds(1));
			}
			else
			{
				worker_condition.wait(lock);
			}
		}
	}

	void PlanetVoxelOctreeGenerator::processGenerationCandidate(std::unique_lock<std::mutex>& lock)
	{
		const uint64 frontier_path = frontier_paths[frontier_read_index++];
		PlanetId candidate_planet_id = 0;
		glm::ivec3 candidate_coordinate(0);
		if(!decodeFrontierVoxelPath(frontier_path, candidate_planet_id, candidate_coordinate)
			|| candidate_planet_id != crawl_planet_id)
		{
			return;
		}
		const size_t candidate_cache_index = findCachedChunk(crawl_planet_id,
			voxelChunkCoordinate(candidate_coordinate));
		if(candidate_cache_index == invalid_chunk_cache_index)
		{
			return;
		}
		const size_t candidate_local_index = localVoxelIndex(candidate_coordinate);
		const uint64 candidate_mask = uint64(1) << candidate_local_index;
		if((frontier_voxel_masks[candidate_cache_index] & candidate_mask) == 0)
		{
			return;
		}
		const bool candidate_is_seed = (frontier_seed_masks[candidate_cache_index] & candidate_mask) != 0;
		const uint8 voxel_state = chunk_cache[candidate_cache_index]->voxel_states[candidate_local_index];
		if(!isWithinGenerationBoundary(candidate_coordinate))
		{
			clearFrontierVoxel(crawl_planet_id, candidate_coordinate);
			return;
		}
		if(candidate_is_seed && voxel_state == voxel_state_surface)
		{
			clearFrontierVoxel(crawl_planet_id, candidate_coordinate);
			enqueueSurfaceNeighbors(candidate_coordinate);
			return;
		}
		if(candidate_is_seed && voxel_state == voxel_state_invalid)
		{
			makeCachedChunkMutable(candidate_cache_index);
			chunk_cache[candidate_cache_index]->voxel_states[candidate_local_index] = voxel_state_unknown;
			clearFrontierVoxel(crawl_planet_id, candidate_coordinate);
			enqueueVoxel(candidate_coordinate, true);
			return;
		}
		if(voxel_state != voxel_state_unknown)
		{
			clearFrontierVoxel(crawl_planet_id, candidate_coordinate);
			return;
		}
		GenerationJob calculation;
		calculation.planet = &getPlanetSystem().getPlanet(crawl_planet_id);
		calculation.terrain_edits = crawl_terrain_edits;
		calculation.voxel_coordinate = candidate_coordinate;
		calculation.terrain_revision = crawl_terrain_revision;
		calculation.wave_id = crawl_wave_id;
		for(uint32 sample_index = 0; sample_index < 15; ++sample_index)
		{
			const glm::ivec3 sample_coordinate = candidate_coordinate + densitySampleOffset(sample_index);
			const size_t sample_chunk_index = findCachedChunk(crawl_planet_id,
				voxelChunkCoordinate(sample_coordinate));
			if(sample_chunk_index != invalid_chunk_cache_index)
			{
				calculation.density_sample_states[sample_index]
					= chunk_cache[sample_chunk_index]->density_states[localVoxelIndex(sample_coordinate)];
			}
		}
		worker_is_generating = true;
		worker_planet_id = crawl_planet_id;
		worker_voxel_coordinate = candidate_coordinate;
		lock.unlock();
		generate(&calculation);
		lock.lock();
		worker_is_generating = false;
		if(worker_stop_requested || calculation.wave_id != crawl_wave_id
			|| calculation.planet->id != crawl_planet_id
			|| calculation.terrain_revision != crawl_terrain_revision)
		{
			return;
		}
		for(uint32 sample_index = 0; sample_index < 15; ++sample_index)
		{
			const uint8 density_state = calculation.density_sample_states[sample_index];
			if(density_state == 0)
			{
				continue;
			}
			const glm::ivec3 sample_coordinate = candidate_coordinate + densitySampleOffset(sample_index);
			const size_t sample_chunk_index = findCachedChunk(crawl_planet_id,
				voxelChunkCoordinate(sample_coordinate));
			if(sample_chunk_index == invalid_chunk_cache_index)
			{
				continue;
			}
			makeCachedChunkMutable(sample_chunk_index);
			chunk_cache[sample_chunk_index]->density_states[localVoxelIndex(sample_coordinate)] = density_state;
		}
		if(!isWithinGenerationBoundary(candidate_coordinate))
		{
			clearFrontierVoxel(crawl_planet_id, candidate_coordinate);
			return;
		}
		const size_t cache_index = findCachedChunk(crawl_planet_id, voxelChunkCoordinate(candidate_coordinate));
		if(cache_index == static_cast<size_t>(-1))
		{
			clearFrontierVoxel(crawl_planet_id, candidate_coordinate);
			return;
		}
		makeCachedChunkMutable(cache_index);
		PlanetVoxelOctreeChunkData& chunk = *chunk_cache[cache_index];
		const size_t local_index = localVoxelIndex(candidate_coordinate);
		const size_t data_offset = local_index * 4;
		const uint8 old_material_id = chunk.voxel_data[data_offset + 3];
		const uint32 old_atlas_slot = chunk.atlas_slot;
		chunk.voxel_states[local_index] = calculation.result_is_surface ? voxel_state_surface : voxel_state_invalid;
		const uint8 new_material_id = calculation.result_is_surface ? calculation.result_material_id : 0;
		if(calculation.result_is_surface && chunk.atlas_slot == planet_voxel_octree_invalid_index)
		{
			if(next_atlas_slot >= planet_voxel_octree_atlas_chunk_count)
			{
				formatFatalError("Planet voxel texture atlas exceeded its fixed chunk slot count");
			}
			chunk.atlas_slot = next_atlas_slot++;
		}
		const glm::dvec3 voxel_center = (glm::dvec3(candidate_coordinate) + glm::dvec3(0.5)) * voxel_size;
		const uint32 new_color = new_material_id == 0 ? 0 : sampleColor(new_material_id, voxel_center);
		const bool voxel_data_changed = old_material_id != new_material_id
			|| chunk.voxel_data[data_offset] != static_cast<uint8>(new_color)
			|| chunk.voxel_data[data_offset + 1] != static_cast<uint8>(new_color >> 8u)
			|| chunk.voxel_data[data_offset + 2] != static_cast<uint8>(new_color >> 16u);
		chunk.voxel_data[data_offset] = static_cast<uint8>(new_color);
		chunk.voxel_data[data_offset + 1] = static_cast<uint8>(new_color >> 8u);
		chunk.voxel_data[data_offset + 2] = static_cast<uint8>(new_color >> 16u);
		chunk.voxel_data[data_offset + 3] = new_material_id;
		clearFrontierVoxel(crawl_planet_id, candidate_coordinate);
		if(voxel_data_changed || old_atlas_slot != chunk.atlas_slot)
		{
			++chunk.content_revision;
			if(chunk.content_revision == 0)
			{
				++chunk.content_revision;
			}
			if(has_render_window && chunk.planet_id == render_planet_id
				&& glm::all(glm::greaterThanEqual(chunk.origin, render_window_origin))
				&& glm::all(glm::lessThan(chunk.origin,
					render_window_origin + glm::dvec3(render_window_size))))
			{
				render_snapshot_dirty = true;
				if(old_atlas_slot != chunk.atlas_slot)
				{
					branch_index_atlas_dirty = true;
				}
				worker_condition.notify_one();
			}
		}
		if(calculation.result_is_surface)
		{
			enqueueSurfaceNeighbors(candidate_coordinate);
		}
	}

	void PlanetVoxelOctreeGenerator::publishSnapshotIfDue()
	{
		if(!has_render_window || !render_snapshot_dirty)
		{
			return;
		}
		const auto now = std::chrono::steady_clock::now();
		if(has_published_snapshot && now - last_snapshot_publish_time < std::chrono::seconds(1))
		{
			return;
		}
		published_snapshot.store(createRenderSnapshot(render_planet_id, render_window_origin));
		render_snapshot_dirty = false;
		last_snapshot_publish_time = now;
		has_published_snapshot = true;
	}

	size_t PlanetVoxelOctreeGenerator::chunkVoxelIndex(uint32 x, uint32 y, uint32 z)
	{
		return (static_cast<size_t>(z) * planet_voxel_octree_chunk_voxels_per_axis + y)
			* planet_voxel_octree_chunk_voxels_per_axis + x;
	}

	glm::ivec3 PlanetVoxelOctreeGenerator::voxelChunkCoordinate(const glm::ivec3& voxel_coordinate)
	{
		glm::ivec3 chunk_coordinate;
		for(int32 axis = 0; axis < 3; ++axis)
		{
			const int32 voxel = voxel_coordinate[axis];
			const int32 chunk_size = static_cast<int32>(planet_voxel_octree_chunk_voxels_per_axis);
			chunk_coordinate[axis] = voxel / chunk_size;
			if(voxel % chunk_size < 0)
			{
				--chunk_coordinate[axis];
			}
		}
		return chunk_coordinate;
	}

	glm::ivec3 PlanetVoxelOctreeGenerator::voxelChunkOrigin(const glm::ivec3& voxel_coordinate)
	{
		return voxelChunkCoordinate(voxel_coordinate)
			* static_cast<int32>(planet_voxel_octree_chunk_voxels_per_axis);
	}

	size_t PlanetVoxelOctreeGenerator::localVoxelIndex(const glm::ivec3& voxel_coordinate)
	{
		const glm::ivec3 local = voxel_coordinate - voxelChunkOrigin(voxel_coordinate);
		return chunkVoxelIndex(static_cast<uint32>(local.x), static_cast<uint32>(local.y), static_cast<uint32>(local.z));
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

	bool PlanetVoxelOctreeGenerator::sampleDensityIsSolid(GenerationJob& job, uint32 sample_index,
		const glm::dvec3& position)
	{
		uint8& density_state = job.density_sample_states[sample_index];
		if(density_state == 0)
		{
			density_state = sampleDensity(job, position) > 0.0 ? 2 : 1;
		}
		return density_state == 2;
	}

	glm::ivec3 PlanetVoxelOctreeGenerator::densitySampleOffset(uint32 sample_index)
	{
		if(sample_index == 0)
		{
			return glm::ivec3(0);
		}
		if(sample_index <= 6)
		{
			const int32 axis = static_cast<int32>((sample_index - 1) / 2);
			const int32 sign = ((sample_index - 1) & 1u) == 0 ? -1 : 1;
			glm::ivec3 offset(0);
			offset[axis] = sign;
			return offset;
		}
		const uint32 corner_index = sample_index - 7;
		const int32 x_sign = (corner_index & 1u) == 0 ? -1 : 1;
		const int32 y_sign = (corner_index & 2u) == 0 ? -1 : 1;
		const int32 z_sign = (corner_index & 4u) == 0 ? -1 : 1;
		return glm::ivec3(x_sign, y_sign, z_sign);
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

	uint32 PlanetVoxelOctreeGenerator::latticeHash3D(const glm::ivec3& cell)
	{
		const uint32 x = static_cast<uint32>(cell.x);
		const uint32 y = static_cast<uint32>(cell.y);
		const uint32 z = static_cast<uint32>(cell.z);
		uint32 hash = x * 1597334677u ^ y * 3812015801u ^ z * 2798796415u;
		hash ^= hash >> 16u;
		hash *= 2246822519u;
		hash ^= hash >> 13u;
		hash *= 3266489917u;
		hash ^= hash >> 16u;
		return hash & 0x00ffffffu;
	}

	float PlanetVoxelOctreeGenerator::valueNoise3D(const glm::dvec3& point, float frequency)
	{
		const glm::dvec3 tile_origin = glm::floor(point / 32.0);
		const glm::dvec3 local_point = point - tile_origin * 32.0;
		const glm::ivec3 tile_offset = glm::ivec3(tile_origin)
			* static_cast<int32>(std::round(32.0f * frequency));
		const glm::vec3 grid = glm::vec3(local_point) * frequency;
		const glm::ivec3 cell = glm::ivec3(glm::floor(grid));
		glm::vec3 blend = glm::fract(grid);
		blend = blend * blend * (glm::vec3(3.0f) - 2.0f * blend);
		float corners[8];
		for(int32 corner = 0; corner < 8; ++corner)
		{
			const glm::ivec3 offset(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
			corners[corner] = static_cast<float>(latticeHash3D(tile_offset + cell + offset)) / 16777215.0f;
		}
		const float x00 = glm::mix(corners[0], corners[1], blend.x);
		const float x10 = glm::mix(corners[2], corners[3], blend.x);
		const float x01 = glm::mix(corners[4], corners[5], blend.x);
		const float x11 = glm::mix(corners[6], corners[7], blend.x);
		return glm::mix(glm::mix(x00, x10, blend.y), glm::mix(x01, x11, blend.y), blend.z);
	}

	float PlanetVoxelOctreeGenerator::noiseSmoothstep(float edge0, float edge1, float value)
	{
		const float amount = glm::clamp((value - edge0) / (edge1 - edge0), 0.0f, 1.0f);
		return amount * amount * (3.0f - 2.0f * amount);
	}

	uint32 PlanetVoxelOctreeGenerator::sampleColor(uint8 material_id, const glm::dvec3& position)
	{
		constexpr float weights[4] = {0.42f, 0.30f, 0.19f, 0.09f};
		constexpr float frequencies[4] = {2.0f, 0.5f, 0.125f, 0.03125f};
		const float aggregate = valueNoise3D(position, frequencies[0]) * weights[0]
			+ valueNoise3D(position, frequencies[1]) * weights[1]
			+ valueNoise3D(position, frequencies[2]) * weights[2]
			+ valueNoise3D(position, frequencies[3]) * weights[3];
		const float strata = noiseSmoothstep(0.38f, 0.66f, aggregate);
		glm::vec3 dark_color(0.1384316150f);
		glm::vec3 light_color(0.2746773121f);
		if(material_id == default_materials::grass)
		{
			dark_color = glm::vec3(0.07227185068f, 0.1247718176f, 0.02842603950f);
			light_color = glm::vec3(0.08865558629f, 0.1529261520f, 0.03310476657f);
		}
		else if(material_id == default_materials::dirt)
		{
			dark_color = glm::vec3(0.1912016827f, 0.09084171118f, 0.04231141062f);
			light_color = glm::vec3(0.3049873141f, 0.1499597898f, 0.06847816984f);
		}
		else if(material_id == default_materials::sand)
		{
			dark_color = glm::vec3(0.5647115057f, 0.4178850708f, 0.1620293756f);
			light_color = glm::vec3(0.7912979403f, 0.6724431570f, 0.3467040564f);
		}
		const glm::vec3 color = glm::mix(dark_color, light_color, strata);
		const uint32 red = static_cast<uint32>(glm::clamp(color.r * 255.0f + 0.5f, 0.0f, 255.0f));
		const uint32 green = static_cast<uint32>(glm::clamp(color.g * 255.0f + 0.5f, 0.0f, 255.0f));
		const uint32 blue = static_cast<uint32>(glm::clamp(color.b * 255.0f + 0.5f, 0.0f, 255.0f));
		return red | (green << 8u) | (blue << 16u);
	}

	void PlanetVoxelOctreeGenerator::generate(void* argument)
	{
		GenerationJob& job = *static_cast<GenerationJob*>(argument);
		const glm::dvec3 position = (glm::dvec3(job.voxel_coordinate) + glm::dvec3(0.5)) * voxel_size;
		if(!sampleDensityIsSolid(job, 0, position))
		{
			job.result_is_surface = false;
			job.result_material_id = 0;
			return;
		}
		const glm::dvec3 x_offset(voxel_size, 0.0, 0.0);
		const glm::dvec3 y_offset(0.0, voxel_size, 0.0);
		const glm::dvec3 z_offset(0.0, 0.0, voxel_size);
		bool has_empty_neighbor = !sampleDensityIsSolid(job, 1, position - x_offset)
			|| !sampleDensityIsSolid(job, 2, position + x_offset)
			|| !sampleDensityIsSolid(job, 3, position - y_offset)
			|| !sampleDensityIsSolid(job, 4, position + y_offset)
			|| !sampleDensityIsSolid(job, 5, position - z_offset)
			|| !sampleDensityIsSolid(job, 6, position + z_offset);
		uint32 corner_sample_index = 7;
		for(int32 z_sign = -1; z_sign <= 1 && !has_empty_neighbor; z_sign += 2)
		{
			for(int32 y_sign = -1; y_sign <= 1 && !has_empty_neighbor; y_sign += 2)
			{
				for(int32 x_sign = -1; x_sign <= 1 && !has_empty_neighbor; x_sign += 2)
				{
					const glm::dvec3 corner_offset(
						x_sign * voxel_size, y_sign * voxel_size, z_sign * voxel_size);
					has_empty_neighbor = !sampleDensityIsSolid(job, corner_sample_index, position + corner_offset);
					++corner_sample_index;
				}
			}
		}
		job.result_is_surface = has_empty_neighbor;
		job.result_material_id = 0;
		if(!has_empty_neighbor)
		{
			return;
		}
		MaterialId material = default_materials::stone;
		material = sampleMaterial(job, position);
		if(material == default_materials::void_material)
		{
			material = default_materials::stone;
		}
		job.result_material_id = static_cast<uint8>(material);
	}

	uint32 PlanetVoxelOctreeGenerator::hashChunkKey(PlanetId planet_id, const glm::ivec3& chunk_coordinate)
	{
		uint32 hash = 2166136261u;
		hash = (hash ^ planet_id) * 16777619u;
		hash = (hash ^ static_cast<uint32>(chunk_coordinate.x)) * 16777619u;
		hash = (hash ^ static_cast<uint32>(chunk_coordinate.y)) * 16777619u;
		hash = (hash ^ static_cast<uint32>(chunk_coordinate.z)) * 16777619u;
		hash ^= hash >> 16u;
		hash *= 0x7feb352du;
		hash ^= hash >> 15u;
		hash *= 0x846ca68bu;
		hash ^= hash >> 16u;
		return hash;
	}

	uint32 PlanetVoxelOctreeGenerator::hashFrontierRootKey(PlanetId planet_id,
		const glm::ivec3& root_coordinate)
	{
		uint32 hash = 2166136261u;
		hash = (hash ^ planet_id) * 16777619u;
		hash = (hash ^ static_cast<uint32>(root_coordinate.x)) * 16777619u;
		hash = (hash ^ static_cast<uint32>(root_coordinate.y)) * 16777619u;
		hash = (hash ^ static_cast<uint32>(root_coordinate.z)) * 16777619u;
		hash ^= hash >> 16u;
		hash *= 0x7feb352du;
		hash ^= hash >> 15u;
		hash *= 0x846ca68bu;
		hash ^= hash >> 16u;
		return hash;
	}

	size_t PlanetVoxelOctreeGenerator::findCachedChunk(PlanetId planet_id,
		const glm::ivec3& chunk_coordinate) const
	{
		size_t bucket = hashChunkKey(planet_id, chunk_coordinate) & chunk_lookup_mask;
		for(size_t probe = 0; probe < chunk_lookup_capacity; ++probe)
		{
			const ChunkLookupEntry& entry = chunk_lookup[bucket];
			if(entry.cache_index == invalid_chunk_cache_index)
			{
				return invalid_chunk_cache_index;
			}
			if(entry.planet_id == planet_id && entry.chunk_coordinate == chunk_coordinate)
			{
				return entry.cache_index;
			}
			bucket = (bucket + 1) & chunk_lookup_mask;
		}
		return invalid_chunk_cache_index;
	}

	void PlanetVoxelOctreeGenerator::insertCachedChunk(PlanetId planet_id,
		const glm::ivec3& chunk_coordinate, size_t cache_index)
	{
		size_t bucket = hashChunkKey(planet_id, chunk_coordinate) & chunk_lookup_mask;
		for(size_t probe = 0; probe < chunk_lookup_capacity; ++probe)
		{
			ChunkLookupEntry& entry = chunk_lookup[bucket];
			if(entry.cache_index == invalid_chunk_cache_index
				|| (entry.planet_id == planet_id && entry.chunk_coordinate == chunk_coordinate))
			{
				entry.planet_id = planet_id;
				entry.chunk_coordinate = chunk_coordinate;
				entry.cache_index = cache_index;
				return;
			}
			bucket = (bucket + 1) & chunk_lookup_mask;
		}
		formatFatalError("Planet voxel chunk lookup table is full");
	}

	size_t PlanetVoxelOctreeGenerator::getOrCreateFrontierRoot(PlanetId planet_id,
		const glm::ivec3& chunk_coordinate)
	{
		glm::ivec3 root_coordinate;
		for(int32 axis = 0; axis < 3; ++axis)
		{
			const int32 chunk = chunk_coordinate[axis];
			const int32 root_span = static_cast<int32>(frontier_root_chunk_span);
			root_coordinate[axis] = chunk / root_span;
			if(chunk % root_span < 0)
			{
				--root_coordinate[axis];
			}
		}
		size_t bucket = hashFrontierRootKey(planet_id, root_coordinate) & frontier_root_lookup_mask;
		for(size_t probe = 0; probe < frontier_root_lookup_capacity; ++probe)
		{
			FrontierRootLookupEntry& entry = frontier_root_lookup[bucket];
			if(entry.root_index == invalid_chunk_cache_index)
			{
				entry.planet_id = planet_id;
				entry.root_coordinate = root_coordinate;
				entry.root_index = bucket;
				return bucket;
			}
			if(entry.planet_id == planet_id && entry.root_coordinate == root_coordinate)
			{
				return bucket;
			}
			bucket = (bucket + 1) & frontier_root_lookup_mask;
		}
		formatFatalError("Planet voxel frontier root lookup table is full");
		return invalid_chunk_cache_index;
	}

	uint64 PlanetVoxelOctreeGenerator::encodeFrontierVoxelPath(PlanetId planet_id,
		const glm::ivec3& voxel_coordinate)
	{
		const glm::ivec3 chunk_coordinate = voxelChunkCoordinate(voxel_coordinate);
		const size_t root_index = getOrCreateFrontierRoot(planet_id, chunk_coordinate);
		const glm::ivec3 root_origin = frontier_root_lookup[root_index].root_coordinate
			* static_cast<int32>(frontier_root_chunk_span);
		const glm::ivec3 local_chunk = chunk_coordinate - root_origin;
		uint32 path = 0;
		for(int32 level = 0; level < static_cast<int32>(planet_voxel_octree_chunk_tree_levels); ++level)
		{
			const int32 bit = static_cast<int32>((planet_voxel_octree_chunk_tree_levels - 1
				- static_cast<uint32>(level)) * 2);
			const uint32 child_index = (static_cast<uint32>(local_chunk.x >> bit) & 3u)
				| ((static_cast<uint32>(local_chunk.y >> bit) & 3u) << 2u)
				| ((static_cast<uint32>(local_chunk.z >> bit) & 3u) << 4u);
			path = (path << 6u) | child_index;
		}
		path = (path << frontier_local_voxel_bit_count) | static_cast<uint32>(localVoxelIndex(voxel_coordinate));
		return (static_cast<uint64>(root_index) << 32u) | path;
	}

	bool PlanetVoxelOctreeGenerator::decodeFrontierVoxelPath(uint64 path,
		PlanetId& planet_id, glm::ivec3& voxel_coordinate) const
	{
		const size_t root_index = static_cast<uint32>(path >> 32u);
		if(root_index >= frontier_root_lookup.size())
		{
			return false;
		}
		const FrontierRootLookupEntry& root_entry = frontier_root_lookup[root_index];
		if(root_entry.root_index != root_index)
		{
			return false;
		}
		planet_id = root_entry.planet_id;
		const uint32 packed_path = static_cast<uint32>(path);
		const uint32 local_voxel_index = packed_path & ((1u << frontier_local_voxel_bit_count) - 1u);
		const uint32 child_path = packed_path >> frontier_local_voxel_bit_count;
		glm::ivec3 local_chunk(0);
		for(int32 level = 0; level < static_cast<int32>(planet_voxel_octree_chunk_tree_levels); ++level)
		{
			const int32 path_shift = static_cast<int32>((planet_voxel_octree_chunk_tree_levels - 1
				- static_cast<uint32>(level)) * 6);
			const uint32 child_index = (child_path >> path_shift) & 0x3fu;
			const int32 coordinate_shift = static_cast<int32>((planet_voxel_octree_chunk_tree_levels - 1
				- static_cast<uint32>(level)) * 2);
			local_chunk.x |= static_cast<int32>(child_index & 3u) << coordinate_shift;
			local_chunk.y |= static_cast<int32>((child_index >> 2u) & 3u) << coordinate_shift;
			local_chunk.z |= static_cast<int32>((child_index >> 4u) & 3u) << coordinate_shift;
		}
		const glm::ivec3 chunk_coordinate = root_entry.root_coordinate
			* static_cast<int32>(frontier_root_chunk_span) + local_chunk;
		const glm::ivec3 local_voxel(
			static_cast<int32>(local_voxel_index % planet_voxel_octree_chunk_voxels_per_axis),
			static_cast<int32>((local_voxel_index / planet_voxel_octree_chunk_voxels_per_axis)
				% planet_voxel_octree_chunk_voxels_per_axis),
			static_cast<int32>(local_voxel_index
				/ (planet_voxel_octree_chunk_voxels_per_axis * planet_voxel_octree_chunk_voxels_per_axis)));
		voxel_coordinate = chunk_coordinate * static_cast<int32>(planet_voxel_octree_chunk_voxels_per_axis)
			+ local_voxel;
		return true;
	}

	void PlanetVoxelOctreeGenerator::clearFrontierVoxel(PlanetId planet_id,
		const glm::ivec3& voxel_coordinate)
	{
		const size_t cache_index = findCachedChunk(planet_id, voxelChunkCoordinate(voxel_coordinate));
		if(cache_index == invalid_chunk_cache_index)
		{
			return;
		}
		const uint64 voxel_bit = uint64(1) << localVoxelIndex(voxel_coordinate);
		frontier_voxel_masks[cache_index] &= ~voxel_bit;
		frontier_seed_masks[cache_index] &= ~voxel_bit;
	}

	size_t PlanetVoxelOctreeGenerator::getOrCreateCachedChunk(PlanetId planet_id,
		const glm::ivec3& voxel_coordinate)
	{
		const glm::ivec3 chunk_coordinate = voxelChunkCoordinate(voxel_coordinate);
		const glm::ivec3 chunk_origin_voxels = chunk_coordinate
			* static_cast<int32>(planet_voxel_octree_chunk_voxels_per_axis);
		const glm::dvec3 chunk_origin = glm::dvec3(chunk_origin_voxels) * voxel_size;
		const size_t cache_index = findCachedChunk(planet_id, chunk_coordinate);
		if(cache_index != static_cast<size_t>(-1))
		{
			return cache_index;
		}
		if(chunk_cache.size() >= planet_voxel_octree_max_cached_chunk_count)
		{
			formatFatalError("Planet voxel cache exceeded its fixed atlas slot count");
		}
		std::shared_ptr<PlanetVoxelOctreeChunkData> chunk = std::make_shared<PlanetVoxelOctreeChunkData>();
		chunk->voxel_data = danikk_framework::DynamicArray<uint8>(chunk_voxel_count * 4, 0);
		chunk->voxel_states = danikk_framework::DynamicArray<uint8>(chunk_voxel_count, voxel_state_unknown);
		chunk->density_states = danikk_framework::DynamicArray<uint8>(chunk_voxel_count, 0);
		chunk->chunk_coordinate = chunk_coordinate;
		chunk->origin = chunk_origin;
		chunk->planet_id = planet_id;
		chunk_cache.pushMove(chunk);
		frontier_voxel_masks.push(0);
		frontier_seed_masks.push(0);
		const size_t new_cache_index = chunk_cache.size() - 1;
		insertCachedChunk(planet_id, chunk_coordinate, new_cache_index);
		return new_cache_index;
	}

	void PlanetVoxelOctreeGenerator::makeCachedChunkMutable(size_t cache_index)
	{
		if(chunk_cache[cache_index].use_count() > 1)
		{
			chunk_cache[cache_index] = std::make_shared<PlanetVoxelOctreeChunkData>(*chunk_cache[cache_index]);
		}
	}

	uint8 PlanetVoxelOctreeGenerator::getVoxelState(PlanetId planet_id,
		const glm::ivec3& voxel_coordinate) const
	{
		const glm::ivec3 chunk_coordinate = voxelChunkCoordinate(voxel_coordinate);
		const size_t cache_index = findCachedChunk(planet_id, chunk_coordinate);
		if(cache_index == static_cast<size_t>(-1))
		{
			return voxel_state_unknown;
		}
		return chunk_cache[cache_index]->voxel_states[localVoxelIndex(voxel_coordinate)];
	}

	void PlanetVoxelOctreeGenerator::enqueueVoxel(const glm::ivec3& voxel_coordinate, bool is_seed)
	{
		if(!isWithinGenerationBoundary(voxel_coordinate))
		{
			return;
		}
		const size_t cache_index = getOrCreateCachedChunk(crawl_planet_id, voxel_coordinate);
		const size_t local_index = localVoxelIndex(voxel_coordinate);
		const uint8 voxel_state = chunk_cache[cache_index]->voxel_states[local_index];
		if(voxel_state != voxel_state_unknown && !(is_seed && voxel_state == voxel_state_surface))
		{
			return;
		}
		const uint64 voxel_bit = uint64(1) << local_index;
		if((frontier_voxel_masks[cache_index] & voxel_bit) != 0)
		{
			return;
		}
		frontier_voxel_masks[cache_index] |= voxel_bit;
		if(is_seed)
		{
			frontier_seed_masks[cache_index] |= voxel_bit;
		}
		frontier_paths.push(encodeFrontierVoxelPath(crawl_planet_id, voxel_coordinate));
	}

	bool PlanetVoxelOctreeGenerator::isWithinGenerationBoundary(const glm::ivec3& voxel_coordinate) const
	{
		const glm::dvec3 voxel_center = (glm::dvec3(voxel_coordinate) + glm::dvec3(0.5)) * voxel_size;
		const glm::dvec3 offset = voxel_center - generation_center;
		return glm::all(glm::lessThanEqual(glm::abs(offset), glm::dvec3(generation_window_half_size)));
	}

	void PlanetVoxelOctreeGenerator::enqueueSeedVoxel(const glm::ivec3& voxel_coordinate)
	{
		if(!isWithinGenerationBoundary(voxel_coordinate))
		{
			return;
		}
		const uint8 state = getVoxelState(crawl_planet_id, voxel_coordinate);
		if(state == voxel_state_unknown)
		{
			enqueueVoxel(voxel_coordinate, true);
			return;
		}
		if(state == voxel_state_invalid)
		{
			const size_t cache_index = getOrCreateCachedChunk(crawl_planet_id, voxel_coordinate);
			makeCachedChunkMutable(cache_index);
			chunk_cache[cache_index]->voxel_states[localVoxelIndex(voxel_coordinate)] = voxel_state_unknown;
			enqueueVoxel(voxel_coordinate, true);
			return;
		}
		enqueueVoxel(voxel_coordinate, true);
	}

	void PlanetVoxelOctreeGenerator::enqueueSurfaceNeighbors(const glm::ivec3& voxel_coordinate)
	{
		enqueueVoxel(voxel_coordinate + glm::ivec3(-1, 0, 0));
		enqueueVoxel(voxel_coordinate + glm::ivec3(1, 0, 0));
		enqueueVoxel(voxel_coordinate + glm::ivec3(0, -1, 0));
		enqueueVoxel(voxel_coordinate + glm::ivec3(0, 1, 0));
		enqueueVoxel(voxel_coordinate + glm::ivec3(0, 0, -1));
		enqueueVoxel(voxel_coordinate + glm::ivec3(0, 0, 1));
	}

	void PlanetVoxelOctreeGenerator::invalidateSurfaceCacheAroundTarget()
	{
		const glm::dvec3 target_position = (glm::dvec3(target_voxel_coordinate) + glm::dvec3(0.5)) * voxel_size;
		const double invalidation_radius_squared = terrain_edit_invalidation_radius * terrain_edit_invalidation_radius;
		for(size_t chunk_index = 0; chunk_index < chunk_cache.size(); ++chunk_index)
		{
			const std::shared_ptr<PlanetVoxelOctreeChunkData>& cached_chunk = chunk_cache[chunk_index];
			if(cached_chunk->planet_id != target_planet_id)
			{
				continue;
			}
			const glm::dvec3 closest_point = glm::clamp(target_position, cached_chunk->origin,
				cached_chunk->origin + glm::dvec3(chunk_world_size));
			const glm::dvec3 offset = closest_point - target_position;
			if(glm::dot(offset, offset) > invalidation_radius_squared)
			{
				continue;
			}
			makeCachedChunkMutable(chunk_index);
			PlanetVoxelOctreeChunkData& chunk = *chunk_cache[chunk_index];
			bool has_material = false;
			for(size_t voxel_index = 0; voxel_index < chunk.voxel_states.size(); ++voxel_index)
			{
				chunk.voxel_states[voxel_index] = voxel_state_unknown;
				chunk.density_states[voxel_index] = 0;
				const size_t data_offset = voxel_index * 4;
				if(chunk.voxel_data[data_offset + 3] != 0)
				{
					chunk.voxel_data[data_offset] = 0;
					chunk.voxel_data[data_offset + 1] = 0;
					chunk.voxel_data[data_offset + 2] = 0;
					chunk.voxel_data[data_offset + 3] = 0;
					has_material = true;
				}
			}
			if(!has_material)
			{
				continue;
			}
			++chunk.content_revision;
			if(chunk.content_revision == 0)
			{
				++chunk.content_revision;
			}
			if(has_render_window && chunk.planet_id == render_planet_id
				&& glm::all(glm::greaterThanEqual(chunk.origin, render_window_origin))
				&& glm::all(glm::lessThan(chunk.origin,
					render_window_origin + glm::dvec3(render_window_size))))
			{
				render_snapshot_dirty = true;
			}
		}
	}

	void PlanetVoxelOctreeGenerator::resetCrawl()
	{
		for(size_t chunk_index = 0; chunk_index < frontier_voxel_masks.size(); ++chunk_index)
		{
			frontier_voxel_masks[chunk_index] = 0;
			frontier_seed_masks[chunk_index] = 0;
		}
		frontier_paths.resize(0);
		frontier_read_index = 0;
		has_crawl_seed = false;
		++crawl_wave_id;
	}

	std::shared_ptr<PlanetVoxelOctreeSnapshot> PlanetVoxelOctreeGenerator::createRenderSnapshot(
		PlanetId planet_id, const glm::dvec3& window_origin)
	{
		std::shared_ptr<PlanetVoxelOctreeSnapshot> snapshot = std::make_shared<PlanetVoxelOctreeSnapshot>();
		snapshot->nodes.pushCtor();
		snapshot->origin = window_origin;
		snapshot->planet_id = planet_id;
		snapshot->revision = next_snapshot_revision++;
		snapshot->lod_level = 0;
		const glm::dvec3 window_maximum = window_origin + glm::dvec3(render_window_size);
		for(size_t chunk_index = 0; chunk_index < chunk_cache.size(); ++chunk_index)
		{
			const std::shared_ptr<PlanetVoxelOctreeChunkData>& chunk = chunk_cache[chunk_index];
			if(chunk->planet_id != planet_id || chunk->atlas_slot == planet_voxel_octree_invalid_index
				|| glm::any(glm::lessThan(chunk->origin, window_origin))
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
			for(int32 bit = static_cast<int32>((planet_voxel_octree_chunk_tree_levels - 1) * 2);
				bit >= 0; bit -= 2)
			{
				const uint32 child_index_in_node = ((static_cast<uint32>(chunk_coordinate.x) >> bit) & 3u)
					| (((static_cast<uint32>(chunk_coordinate.y) >> bit) & 3u) << 2u)
					| (((static_cast<uint32>(chunk_coordinate.z) >> bit) & 3u) << 4u);
				uint32 child_index = snapshot->nodes[node_index].child_indices[child_index_in_node];
				if(bit == 0)
				{
					snapshot->nodes[node_index].child_indices[child_index_in_node]
						= planet_voxel_octree_leaf_index_bit | chunk->atlas_slot;
					break;
				}
				if(child_index == planet_voxel_octree_invalid_index)
				{
					if(snapshot->nodes.size() >= planet_voxel_octree_max_node_count)
					{
						formatFatalError("Planet voxel octree exceeded its fixed node capacity");
					}
					child_index = static_cast<uint32>(snapshot->nodes.size());
					snapshot->nodes.pushCtor();
					snapshot->nodes[node_index].child_indices[child_index_in_node] = child_index;
				}
				node_index = child_index;
			}
		}
		if(branch_index_atlas_dirty)
		{
			const size_t index_count = snapshot->nodes.size() * 64;
			snapshot->branch_index_atlas_depth = static_cast<uint32>(
				(index_count + planet_voxel_octree_index_atlas_extent * planet_voxel_octree_index_atlas_extent - 1)
				/ (planet_voxel_octree_index_atlas_extent * planet_voxel_octree_index_atlas_extent));
			const size_t padded_index_count = static_cast<size_t>(snapshot->branch_index_atlas_depth)
				* planet_voxel_octree_index_atlas_extent * planet_voxel_octree_index_atlas_extent;
			snapshot->branch_index_atlas_data = danikk_framework::DynamicArray<uint32>(
				padded_index_count, planet_voxel_octree_invalid_index);
			for(size_t node_index = 0; node_index < snapshot->nodes.size(); ++node_index)
			{
				for(size_t child_index = 0; child_index < 64; ++child_index)
				{
					snapshot->branch_index_atlas_data[node_index * 64 + child_index]
						= snapshot->nodes[node_index].child_indices[child_index];
				}
			}
			branch_index_atlas_dirty = false;
			++branch_index_atlas_revision;
			if(branch_index_atlas_revision == 0)
			{
				++branch_index_atlas_revision;
			}
		}
		snapshot->branch_index_revision = branch_index_atlas_revision;
		return snapshot;
	}

	void PlanetVoxelOctreeGenerator::updateLookTarget()
	{
		const RaycastHit hit = getRaycastSystem().castFromCamera(target_raycast_max_distance);
		if(!hit.hit || !hit.hit_terrain || !getPlanetSystem().isPlanet(hit.planet_id))
		{
			has_target_voxel = false;
			return;
		}
		const PlanetData& planet = getPlanetSystem().getPlanet(hit.planet_id);
		const WorldBody& body = getWorldBodySystem().getWorldBody(planet.world_body_id);
		const glm::dvec3 local_hit = glm::conjugate(body.rotation) * (hit.position - body.position);
		const glm::dvec3 local_normal = glm::conjugate(body.rotation) * glm::dvec3(hit.normal);
		glm::dvec3 seed_position = local_hit;
		if(glm::length(local_normal) > 1e-6)
		{
			seed_position -= glm::normalize(local_normal) * (voxel_size * 0.5);
		}
		target_voxel_coordinate = glm::ivec3(glm::floor(seed_position / voxel_size));
		has_target_voxel = true;
		target_planet_id = hit.planet_id;
	}

	void PlanetVoxelOctreeGenerator::updateCrawlTarget()
	{
		if(!has_target_voxel && !has_crawl_seed)
		{
			return;
		}
		std::lock_guard worker_lock(worker_mutex);
		const PlanetId center_planet_id = has_target_voxel ? target_planet_id : crawl_planet_id;
		if(getPlanetSystem().isPlanet(center_planet_id))
		{
			const PlanetData& center_planet = getPlanetSystem().getPlanet(center_planet_id);
			const WorldBody& center_body = getWorldBodySystem().getWorldBody(center_planet.world_body_id);
			generation_center = glm::conjugate(center_body.rotation)
				* (getCameraSystem().getWorldPosition() - center_body.position);
		}
		worker_condition.notify_one();
		if(!has_target_voxel)
		{
			return;
		}
		const PlanetData& planet = getPlanetSystem().getPlanet(target_planet_id);
		std::shared_ptr<PlanetTerrainEdits> terrain_edits;
		bool terrain_changed = false;
		bool same_planet_terrain_changed = false;
		{
			std::lock_guard terrain_lock(planet.terrain_edit_mutex);
			target_terrain_revision = planet.terrain_revision;
			same_planet_terrain_changed = has_crawl_seed && crawl_planet_id == target_planet_id
				&& crawl_terrain_revision != target_terrain_revision;
			terrain_changed = !has_crawl_seed || crawl_planet_id != target_planet_id
				|| crawl_terrain_revision != target_terrain_revision;
			if(terrain_changed)
			{
				terrain_edits = copyTerrainEdits(planet.terrain_edits);
			}
		}
		const bool seed_changed = !has_crawl_seed
			|| glm::any(glm::notEqual(crawl_seed_coordinate, target_voxel_coordinate));
		if(!terrain_changed && !seed_changed)
		{
			return;
		}
		if(terrain_changed)
		{
			resetCrawl();
			if(same_planet_terrain_changed)
			{
				invalidateSurfaceCacheAroundTarget();
			}
			crawl_terrain_edits = std::move(terrain_edits);
			crawl_planet_id = target_planet_id;
			crawl_terrain_revision = target_terrain_revision;
			has_crawl_seed = true;
		}
		crawl_seed_coordinate = target_voxel_coordinate;
		enqueueSeedVoxel(crawl_seed_coordinate);
		worker_condition.notify_one();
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
			std::lock_guard worker_lock(worker_mutex);
			if(has_render_window)
			{
				published_snapshot.store(nullptr);
				has_published_snapshot = false;
				last_snapshot_publish_time = std::chrono::steady_clock::time_point{};
			}
			has_render_window = false;
			render_planet_id = 0;
			selected_planet_id.store(0);
			render_snapshot_dirty = false;
			return;
		}
		constexpr double render_window_reanchor_distance = render_window_size / 8.0;
		const glm::dvec3 window_origin = glm::floor(
			(selected_local_camera - glm::dvec3(render_window_size * 0.5))
			/ render_window_reanchor_distance) * render_window_reanchor_distance;
		std::lock_guard worker_lock(worker_mutex);
		const bool window_changed = !has_render_window || render_planet_id != selected_planet->id
			|| glm::any(glm::notEqual(render_window_origin, window_origin));
		if(window_changed)
		{
			render_snapshot_dirty = true;
			branch_index_atlas_dirty = true;
		}
		render_planet_id = selected_planet->id;
		render_window_origin = window_origin;
		has_render_window = true;
		selected_planet_id.store(render_planet_id);
		worker_condition.notify_one();
	}

	void PlanetVoxelOctreeGenerator::tick()
	{
		if(ticks_until_target_refresh > 0)
		{
			--ticks_until_target_refresh;
		}
		if(ticks_until_target_refresh == 0)
		{
			bool generator_idle = false;
			{
				std::lock_guard worker_lock(worker_mutex);
				generator_idle = !worker_is_generating && frontier_read_index >= frontier_paths.size();
			}
			if(generator_idle)
			{
				updateLookTarget();
				ticks_until_target_refresh = target_refresh_tick_period;
			}
		}
		updateCrawlTarget();
		updateRenderWindow();
	}

	void PlanetVoxelOctreeGenerator::shutdown()
	{
		{
			std::lock_guard lock(worker_mutex);
			worker_stop_requested = true;
		}
		worker_condition.notify_all();
		if(worker_thread.joinable())
		{
			worker_thread.join();
		}
		resetCrawl();
		frontier_paths.resize(0);
		frontier_read_index = 0;
		crawl_terrain_edits.reset();
		published_snapshot.store(nullptr);
		selected_planet_id.store(0);
		has_target_voxel = false;
		ticks_until_target_refresh = 0;
		has_render_window = false;
		has_published_snapshot = false;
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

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
			publishSnapshotIfDue();
			if(frontier_read_index < frontier.size())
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
		const FrontierVoxel candidate = frontier[frontier_read_index++];
		const uint8 voxel_state = getVoxelState(crawl_planet_id, candidate.coordinate);
		if(!isWithinGenerationBoundary(candidate.coordinate))
		{
			if(voxel_state == voxel_state_queued)
			{
				const size_t cache_index = getOrCreateCachedChunk(crawl_planet_id, candidate.coordinate);
				makeCachedChunkMutable(cache_index);
				chunk_cache[cache_index]->voxel_states[localVoxelIndex(candidate.coordinate)] = voxel_state_unknown;
			}
			return;
		}
		if(candidate.is_seed && voxel_state == voxel_state_surface)
		{
			enqueueSurfaceNeighbors(candidate.coordinate);
			return;
		}
		if(candidate.is_seed && voxel_state == voxel_state_invalid)
		{
			const size_t cache_index = getOrCreateCachedChunk(crawl_planet_id, candidate.coordinate);
			makeCachedChunkMutable(cache_index);
			chunk_cache[cache_index]->voxel_states[localVoxelIndex(candidate.coordinate)] = voxel_state_unknown;
			enqueueVoxel(candidate.coordinate, true);
			return;
		}
		if(voxel_state != voxel_state_queued)
		{
			return;
		}
		GenerationJob calculation;
		calculation.planet = &getPlanetSystem().getPlanet(crawl_planet_id);
		calculation.terrain_edits = crawl_terrain_edits;
		calculation.voxel_coordinate = candidate.coordinate;
		calculation.terrain_revision = crawl_terrain_revision;
		calculation.wave_id = crawl_wave_id;
		worker_is_generating = true;
		worker_planet_id = crawl_planet_id;
		worker_voxel_coordinate = candidate.coordinate;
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
		if(!isWithinGenerationBoundary(candidate.coordinate))
		{
			const size_t cache_index = findCachedChunk(chunk_cache, crawl_planet_id,
				glm::dvec3(voxelChunkOrigin(candidate.coordinate)) * voxel_size);
			if(cache_index != static_cast<size_t>(-1)
				&& chunk_cache[cache_index]->voxel_states[localVoxelIndex(candidate.coordinate)] == voxel_state_queued)
			{
				makeCachedChunkMutable(cache_index);
				chunk_cache[cache_index]->voxel_states[localVoxelIndex(candidate.coordinate)] = voxel_state_unknown;
			}
			return;
		}
		const glm::ivec3 chunk_origin_voxels = voxelChunkOrigin(candidate.coordinate);
		const glm::dvec3 chunk_origin = glm::dvec3(chunk_origin_voxels) * voxel_size;
		const size_t cache_index = findCachedChunk(chunk_cache, crawl_planet_id, chunk_origin);
		if(cache_index == static_cast<size_t>(-1))
		{
			return;
		}
		makeCachedChunkMutable(cache_index);
		PlanetVoxelOctreeChunkData& chunk = *chunk_cache[cache_index];
		const size_t local_index = localVoxelIndex(candidate.coordinate);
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
		const glm::dvec3 voxel_center = (glm::dvec3(candidate.coordinate) + glm::dvec3(0.5)) * voxel_size;
		const uint32 new_color = new_material_id == 0 ? 0 : sampleColor(new_material_id, voxel_center);
		const bool voxel_data_changed = old_material_id != new_material_id
			|| chunk.voxel_data[data_offset] != static_cast<uint8>(new_color)
			|| chunk.voxel_data[data_offset + 1] != static_cast<uint8>(new_color >> 8u)
			|| chunk.voxel_data[data_offset + 2] != static_cast<uint8>(new_color >> 16u);
		chunk.voxel_data[data_offset] = static_cast<uint8>(new_color);
		chunk.voxel_data[data_offset + 1] = static_cast<uint8>(new_color >> 8u);
		chunk.voxel_data[data_offset + 2] = static_cast<uint8>(new_color >> 16u);
		chunk.voxel_data[data_offset + 3] = new_material_id;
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
			enqueueSurfaceNeighbors(candidate.coordinate);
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
		return glm::ivec3(glm::floor(glm::dvec3(voxel_coordinate)
			/ static_cast<double>(planet_voxel_octree_chunk_voxels_per_axis)));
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

	float PlanetVoxelOctreeGenerator::srgbToLinearChannel(uint32 channel)
	{
		const float srgb = static_cast<float>(channel) / 255.0f;
		return srgb <= 0.04045f ? srgb / 12.92f : std::pow((srgb + 0.055f) / 1.055f, 2.4f);
	}

	uint32 PlanetVoxelOctreeGenerator::sampleColor(uint8 material_id, const glm::dvec3& position)
	{
		constexpr float weights[4] = {0.42f, 0.30f, 0.19f, 0.09f};
		constexpr float frequencies[4] = {2.0f, 0.5f, 0.125f, 0.03125f};
		constexpr float fade_levels[4] = {1.0f, 3.0f, 5.0f, 8.0f};
		float aggregate = 0.0f;
		float total_weight = 0.0f;
		for(int32 layer = 0; layer < 4; ++layer)
		{
			const float layer_weight = weights[layer]
				* (1.0f - noiseSmoothstep(fade_levels[layer] - 1.0f, fade_levels[layer] + 1.0f, 0.0f));
			if(layer_weight <= 0.001f)
			{
				continue;
			}
			aggregate += valueNoise3D(position, frequencies[layer]) * layer_weight;
			total_weight += layer_weight;
		}
		aggregate = total_weight > 0.0f ? aggregate / total_weight : 0.5f;
		const float strata = noiseSmoothstep(0.38f, 0.66f, aggregate);
		uint32 dark_color = 0x686868u;
		uint32 light_color = 0x8F8F8Fu;
		if(material_id == default_materials::grass)
		{
			dark_color = 0x4C632Fu;
			light_color = 0x546D33u;
		}
		else if(material_id == default_materials::dirt)
		{
			dark_color = 0x79553Au;
			light_color = 0x966C4Au;
		}
		else if(material_id == default_materials::sand)
		{
			dark_color = 0xC6AD70u;
			light_color = 0xE6D69Fu;
		}
		glm::vec3 color;
		for(int32 channel = 0; channel < 3; ++channel)
		{
			const int32 shift = 16 - channel * 8;
			const uint32 dark_channel = (dark_color >> shift) & 0xFFu;
			const uint32 light_channel = (light_color >> shift) & 0xFFu;
			color[channel] = glm::mix(srgbToLinearChannel(dark_channel), srgbToLinearChannel(light_channel), strata);
		}
		const uint32 red = static_cast<uint32>(glm::clamp(color.r * 255.0f + 0.5f, 0.0f, 255.0f));
		const uint32 green = static_cast<uint32>(glm::clamp(color.g * 255.0f + 0.5f, 0.0f, 255.0f));
		const uint32 blue = static_cast<uint32>(glm::clamp(color.b * 255.0f + 0.5f, 0.0f, 255.0f));
		return red | (green << 8u) | (blue << 16u);
	}

	void PlanetVoxelOctreeGenerator::generate(void* argument)
	{
		GenerationJob& job = *static_cast<GenerationJob*>(argument);
		const glm::dvec3 position = (glm::dvec3(job.voxel_coordinate) + glm::dvec3(0.5)) * voxel_size;
		if(sampleDensity(job, position) <= 0.0)
		{
			job.result_is_surface = false;
			job.result_material_id = 0;
			return;
		}
		const glm::dvec3 x_offset(voxel_size, 0.0, 0.0);
		const glm::dvec3 y_offset(0.0, voxel_size, 0.0);
		const glm::dvec3 z_offset(0.0, 0.0, voxel_size);
		bool has_empty_neighbor = sampleDensity(job, position - x_offset) <= 0.0
			|| sampleDensity(job, position + x_offset) <= 0.0
			|| sampleDensity(job, position - y_offset) <= 0.0
			|| sampleDensity(job, position + y_offset) <= 0.0
			|| sampleDensity(job, position - z_offset) <= 0.0
			|| sampleDensity(job, position + z_offset) <= 0.0;
		for(int32 z_sign = -1; z_sign <= 1 && !has_empty_neighbor; z_sign += 2)
		{
			for(int32 y_sign = -1; y_sign <= 1 && !has_empty_neighbor; y_sign += 2)
			{
				for(int32 x_sign = -1; x_sign <= 1 && !has_empty_neighbor; x_sign += 2)
				{
					const glm::dvec3 corner_offset(
						x_sign * voxel_size, y_sign * voxel_size, z_sign * voxel_size);
					has_empty_neighbor = sampleDensity(job, position + corner_offset) <= 0.0;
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

	size_t PlanetVoxelOctreeGenerator::getOrCreateCachedChunk(PlanetId planet_id,
		const glm::ivec3& voxel_coordinate)
	{
		const glm::ivec3 chunk_origin_voxels = voxelChunkOrigin(voxel_coordinate);
		const glm::dvec3 chunk_origin = glm::dvec3(chunk_origin_voxels) * voxel_size;
		const size_t cache_index = findCachedChunk(chunk_cache, planet_id, chunk_origin);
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
		chunk->origin = chunk_origin;
		chunk->planet_id = planet_id;
		chunk_cache.pushMove(chunk);
		return chunk_cache.size() - 1;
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
		const glm::ivec3 chunk_origin_voxels = voxelChunkOrigin(voxel_coordinate);
		const glm::dvec3 chunk_origin = glm::dvec3(chunk_origin_voxels) * voxel_size;
		const size_t cache_index = findCachedChunk(chunk_cache, planet_id, chunk_origin);
		if(cache_index == static_cast<size_t>(-1))
		{
			return voxel_state_unknown;
		}
		return chunk_cache[cache_index]->voxel_states[localVoxelIndex(voxel_coordinate)];
	}

	void PlanetVoxelOctreeGenerator::enqueueVoxel(const glm::ivec3& voxel_coordinate, bool is_seed)
	{
		if(!isWithinGenerationBoundary(voxel_coordinate)
			|| getVoxelState(crawl_planet_id, voxel_coordinate) != voxel_state_unknown)
		{
			return;
		}
		const size_t cache_index = getOrCreateCachedChunk(crawl_planet_id, voxel_coordinate);
		makeCachedChunkMutable(cache_index);
		chunk_cache[cache_index]->voxel_states[localVoxelIndex(voxel_coordinate)] = voxel_state_queued;
		FrontierVoxel candidate;
		candidate.coordinate = voxel_coordinate;
		candidate.is_seed = is_seed;
		frontier.pushMove(candidate);
	}

	bool PlanetVoxelOctreeGenerator::isWithinGenerationBoundary(const glm::ivec3& voxel_coordinate) const
	{
		const glm::dvec3 voxel_center = (glm::dvec3(voxel_coordinate) + glm::dvec3(0.5)) * voxel_size;
		const glm::dvec3 offset = voxel_center - generation_center;
		return glm::dot(offset, offset) <= generation_radius_squared;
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
		FrontierVoxel seed;
		seed.coordinate = voxel_coordinate;
		seed.is_seed = true;
		frontier.pushMove(seed);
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
		if(worker_is_generating)
		{
			const glm::ivec3 chunk_origin_voxels = voxelChunkOrigin(worker_voxel_coordinate);
			const glm::dvec3 chunk_origin = glm::dvec3(chunk_origin_voxels) * voxel_size;
			const size_t cache_index = findCachedChunk(chunk_cache, worker_planet_id, chunk_origin);
			if(cache_index != static_cast<size_t>(-1))
			{
				makeCachedChunkMutable(cache_index);
				chunk_cache[cache_index]->voxel_states[localVoxelIndex(worker_voxel_coordinate)] = voxel_state_unknown;
			}
		}
		for(size_t frontier_index = 0; frontier_index < frontier.size(); ++frontier_index)
		{
			const glm::ivec3 voxel_coordinate = frontier[frontier_index].coordinate;
			const glm::ivec3 chunk_origin_voxels = voxelChunkOrigin(voxel_coordinate);
			const glm::dvec3 chunk_origin = glm::dvec3(chunk_origin_voxels) * voxel_size;
			const size_t cache_index = findCachedChunk(chunk_cache, crawl_planet_id, chunk_origin);
			if(cache_index == static_cast<size_t>(-1))
			{
				continue;
			}
			makeCachedChunkMutable(cache_index);
			chunk_cache[cache_index]->voxel_states[localVoxelIndex(voxel_coordinate)] = voxel_state_unknown;
		}
		frontier.resize(0);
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
			for(int32 bit = 10; bit >= 0; bit -= 2)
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
		if(ticks_until_target_refresh == 0)
		{
			updateLookTarget();
			ticks_until_target_refresh = target_refresh_tick_period;
		}
		else
		{
			--ticks_until_target_refresh;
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
		frontier.resize(0);
		frontier_read_index = 0;
		crawl_terrain_edits.reset();
		published_snapshot.store(nullptr);
		selected_planet_id.store(0);
		has_target_voxel = false;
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

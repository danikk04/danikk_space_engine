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
		if(candidate.is_seed && voxel_state == voxel_state_surface)
		{
			enqueueSurfaceNeighbors(candidate.coordinate, 0);
			return;
		}
		if(candidate.is_seed && voxel_state == voxel_state_invalid)
		{
			const size_t cache_index = getOrCreateCachedChunk(crawl_planet_id, candidate.coordinate);
			makeCachedChunkMutable(cache_index);
			chunk_cache[cache_index]->voxel_states[localVoxelIndex(candidate.coordinate)] = voxel_state_unknown;
			enqueueVoxel(candidate.coordinate, 0, true);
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
		calculation.voxel_depth = candidate.depth;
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
		const uint8 old_material_id = chunk.material_ids[local_index];
		const uint32 old_atlas_slot = chunk.atlas_slot;
		chunk.voxel_states[local_index] = calculation.result_is_surface ? voxel_state_surface : voxel_state_invalid;
		const uint8 new_material_id = calculation.result_is_surface ? calculation.result_material_id : 0;
		if(calculation.result_is_surface && chunk.atlas_slot == planet_voxel_octree_invalid_index)
		{
			if(next_atlas_slot >= planet_voxel_octree_atlas_chunk_count)
			{
				formatFatalError("Planet voxel texture atlas exceeded its fixed 4096 chunk slots");
			}
			chunk.atlas_slot = next_atlas_slot++;
		}
		chunk.material_ids[local_index] = new_material_id;
		if(old_material_id != new_material_id || old_atlas_slot != chunk.atlas_slot)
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
				worker_condition.notify_one();
			}
		}
		if(calculation.result_is_surface)
		{
			enqueueSurfaceNeighbors(candidate.coordinate, candidate.depth);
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
			formatFatalError("Planet voxel cache exceeded its fixed 4096 chunk entries");
		}
		std::shared_ptr<PlanetVoxelOctreeChunkData> chunk = std::make_shared<PlanetVoxelOctreeChunkData>();
		chunk->material_ids = danikk_framework::DynamicArray<uint8>(chunk_voxel_count, 0);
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

	void PlanetVoxelOctreeGenerator::enqueueVoxel(const glm::ivec3& voxel_coordinate, uint8 depth, bool is_seed)
	{
		if(depth > maximum_surface_spread_voxels || getVoxelState(crawl_planet_id, voxel_coordinate) != voxel_state_unknown)
		{
			return;
		}
		const size_t cache_index = getOrCreateCachedChunk(crawl_planet_id, voxel_coordinate);
		makeCachedChunkMutable(cache_index);
		chunk_cache[cache_index]->voxel_states[localVoxelIndex(voxel_coordinate)] = voxel_state_queued;
		FrontierVoxel candidate;
		candidate.coordinate = voxel_coordinate;
		candidate.depth = depth;
		candidate.is_seed = is_seed;
		frontier.pushMove(candidate);
	}

	void PlanetVoxelOctreeGenerator::enqueueSeedVoxel(const glm::ivec3& voxel_coordinate)
	{
		const uint8 state = getVoxelState(crawl_planet_id, voxel_coordinate);
		if(state == voxel_state_unknown)
		{
			enqueueVoxel(voxel_coordinate, 0, true);
			return;
		}
		if(state == voxel_state_invalid)
		{
			const size_t cache_index = getOrCreateCachedChunk(crawl_planet_id, voxel_coordinate);
			makeCachedChunkMutable(cache_index);
			chunk_cache[cache_index]->voxel_states[localVoxelIndex(voxel_coordinate)] = voxel_state_unknown;
			enqueueVoxel(voxel_coordinate, 0, true);
			return;
		}
		FrontierVoxel seed;
		seed.coordinate = voxel_coordinate;
		seed.depth = 0;
		seed.is_seed = true;
		frontier.pushMove(seed);
	}

	void PlanetVoxelOctreeGenerator::enqueueSurfaceNeighbors(const glm::ivec3& voxel_coordinate, uint8 depth)
	{
		if(depth >= maximum_surface_spread_voxels)
		{
			return;
		}
		const uint8 neighbor_depth = depth + 1;
		enqueueVoxel(voxel_coordinate + glm::ivec3(-1, 0, 0), neighbor_depth);
		enqueueVoxel(voxel_coordinate + glm::ivec3(1, 0, 0), neighbor_depth);
		enqueueVoxel(voxel_coordinate + glm::ivec3(0, -1, 0), neighbor_depth);
		enqueueVoxel(voxel_coordinate + glm::ivec3(0, 1, 0), neighbor_depth);
		enqueueVoxel(voxel_coordinate + glm::ivec3(0, 0, -1), neighbor_depth);
		enqueueVoxel(voxel_coordinate + glm::ivec3(0, 0, 1), neighbor_depth);
	}

	void PlanetVoxelOctreeGenerator::invalidateSurfaceCacheAroundTarget()
	{
		const glm::dvec3 target_position = (glm::dvec3(target_voxel_coordinate) + glm::dvec3(0.5)) * voxel_size;
		const double invalidation_radius = maximum_surface_spread_voxels * voxel_size;
		const double invalidation_radius_squared = invalidation_radius * invalidation_radius;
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
			for(size_t voxel_index = 0; voxel_index < chunk.material_ids.size(); ++voxel_index)
			{
				chunk.voxel_states[voxel_index] = voxel_state_unknown;
				if(chunk.material_ids[voxel_index] != 0)
				{
					chunk.material_ids[voxel_index] = 0;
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
		if(!has_target_voxel)
		{
			return;
		}
		const PlanetData& planet = getPlanetSystem().getPlanet(target_planet_id);
		std::lock_guard worker_lock(worker_mutex);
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

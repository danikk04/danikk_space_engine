#include <cmath>
#include <cstddef>
#include <limits>
#include <utility>

#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/render/planet_render_system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	bool PlanetRenderSystem::LodCacheKey::operator==(const LodCacheKey& other) const
	{
		return planet_id == other.planet_id && lod_level == other.lod_level
			&& chunk_x == other.chunk_x && chunk_y == other.chunk_y && chunk_z == other.chunk_z;
	}

	size_t PlanetRenderSystem::LodCacheKeyHash::operator()(const LodCacheKey& key) const
	{
		size_t hash = std::hash<PlanetId>{}(key.planet_id);
		hash ^= std::hash<int>{}(key.lod_level) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		hash ^= std::hash<int64>{}(key.chunk_x) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		hash ^= std::hash<int64>{}(key.chunk_y) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		hash ^= std::hash<int64>{}(key.chunk_z) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		return hash;
	}

	int PlanetRenderSystem::targetBaseLod(double height, int maximum_lod)
	{
		if(height <= 0.0)
		{
			return 0;
		}
		const double scale = glm::max(height, 31.0) / 31.0;
		return glm::clamp(static_cast<int>(std::floor(std::log2(scale))), 0, maximum_lod);
	}

	size_t PlanetRenderSystem::sampleIndex(uint32 x, uint32 y, uint32 z)
	{
		return (static_cast<size_t>(z) * samples_per_lod + y) * samples_per_lod + x;
	}

	glm::dvec3 PlanetRenderSystem::lodOrigin(int level, const glm::dvec3& camera_position, double block_sample_count)
	{
		constexpr double base_voxel_step = 1.0;
		const double step = std::ldexp(base_voxel_step, level);
		const double block_size = block_sample_count * step;
		const glm::dvec3 snapped_center = glm::floor(camera_position / block_size + glm::dvec3(0.5)) * block_size;
		return snapped_center - glm::dvec3(23.5 * step);
	}

	PlanetRenderSystem::LodCacheKey PlanetRenderSystem::makeChunkCacheKey(PlanetId planet_id, int level,
		const glm::dvec3& lod_origin, uint32 chunk_x, uint32 chunk_y, uint32 chunk_z)
	{
		const double step = std::ldexp(1.0, level);
		const glm::dvec3 chunk_origin = lod_origin + glm::dvec3(chunk_x, chunk_y, chunk_z)
			* static_cast<double>(block_samples) * step;
		const double chunk_world_size = block_samples * step;
		const glm::dvec3 chunk_coordinate = (chunk_origin + glm::dvec3(23.5 * step)) / chunk_world_size;
		return {planet_id, level, static_cast<int64>(std::llround(chunk_coordinate.x)),
			static_cast<int64>(std::llround(chunk_coordinate.y)), static_cast<int64>(std::llround(chunk_coordinate.z))};
	}

	PlanetRenderSystem::PlanetRenderSystem()
		: lod_cache_clock(0), sampled_planet_id(0), sampled_base_lod(0), sampled_camera_position(0.0),
		  sampled_camera_height(0.0), sampled_terrain_revision(0), has_render_target(false)
	{
		lod_windows.resize(lod_count);
		lod_cache_entries.resize(lod_cache_capacity);
		for(LodWindow& lod : lod_windows)
		{
			for(int32& slot : lod.chunk_cache_slots)
			{
				slot = -1;
			}
		}
	}

	PlanetRenderSystem& getPlanetRenderSystem()
	{
		static PlanetRenderSystem system;
		return system;
	}

	void PlanetRenderSystem::shutdown()
	{
		lod_generator.shutdown();
		for(LodWindow& lod : lod_windows)
		{
			lod = {};
			for(int32& slot : lod.chunk_cache_slots)
			{
				slot = -1;
			}
		}
		for(size_t index = 0; index < lod_cache_entries.size(); ++index)
		{
			removeLodCacheEntry(index);
		}
		lod_cache_index.clear();
		lod_cache_clock = 0;
		sampled_planet_id = 0;
		has_render_target = false;
	}

	void PlanetRenderSystem::removeLodCacheEntry(size_t index)
	{
		LodCacheEntry& entry = lod_cache_entries[index];
		if(entry.key.planet_id != 0)
		{
			auto found = lod_cache_index.find(entry.key);
			if(found != lod_cache_index.end() && found->second == index)
			{
				lod_cache_index.erase(found);
			}
		}
		entry = {};
	}

	bool PlanetRenderSystem::isLodCacheSlotReferenced(size_t slot) const
	{
		for(const LodWindow& lod : lod_windows)
		{
			if(!lod.ready)
			{
				continue;
			}
			for(const int32 cache_slot : lod.chunk_cache_slots)
			{
				if(cache_slot == static_cast<int32>(slot))
				{
					return true;
				}
			}
		}
		return false;
	}

	int32 PlanetRenderSystem::storeLodCacheChunk(const LodCacheKey& key, uint64 terrain_revision,
		bool has_positive_density,
		DynamicArray<float>& terrain_density, DynamicArray<float>& fluid_density,
		DynamicArray<uint8>& materials, DynamicArray<glm::vec4>& gradient)
	{
		constexpr size_t chunk_sample_count = chunk_texture_size * chunk_texture_size * chunk_texture_size;
		if(terrain_density.size() != chunk_sample_count
			|| fluid_density.size() != terrain_density.size() || materials.size() != terrain_density.size()
			|| gradient.size() != terrain_density.size())
		{
			return -1;
		}
		auto found = lod_cache_index.find(key);
		size_t slot = lod_cache_capacity;
		if(found != lod_cache_index.end())
		{
			const size_t existing_slot = found->second;
			LodCacheEntry& entry = lod_cache_entries[existing_slot];
			if(entry.terrain_revision == terrain_revision && entry.terrain_density.size() == 0)
			{
				entry.last_used = ++lod_cache_clock;
				return static_cast<int32>(existing_slot);
			}
			if(entry.terrain_revision == terrain_revision)
			{
				entry.last_used = ++lod_cache_clock;
				return static_cast<int32>(existing_slot);
			}
		}
		for(size_t index = 0; index < lod_cache_entries.size(); ++index)
		{
			if(lod_cache_entries[index].key.planet_id == 0)
			{
				slot = index;
				break;
			}
		}
		if(slot == lod_cache_capacity)
		{
			uint64 least_recent_use = std::numeric_limits<uint64>::max();
			for(size_t index = 0; index < lod_cache_entries.size(); ++index)
			{
				if(!isLodCacheSlotReferenced(index) && lod_cache_entries[index].last_used < least_recent_use)
				{
					least_recent_use = lod_cache_entries[index].last_used;
					slot = index;
				}
			}
		}
		if(slot == lod_cache_capacity)
		{
			return -1;
		}
		removeLodCacheEntry(slot);
		LodCacheEntry& entry = lod_cache_entries[slot];
		entry.key = key;
		entry.terrain_revision = terrain_revision;
		entry.last_used = ++lod_cache_clock;
		entry.has_positive_density = has_positive_density;
		entry.terrain_density = std::move(terrain_density);
		entry.fluid_density = std::move(fluid_density);
		entry.materials = std::move(materials);
		entry.gradient = std::move(gradient);
		lod_cache_index[key] = slot;
		return static_cast<int32>(slot);
	}

	void PlanetRenderSystem::invalidateInactiveWindows(PlanetId planet_id, int base_lod,
		const glm::dvec3& camera_position)
	{
		for(LodWindow& lod : lod_windows)
		{
			bool resident_requested = false;
			if(planet_id != 0 && lod.planet_id == planet_id)
			{
				for(uint32 index = 0; index < lod_count; ++index)
				{
					const int requested_level = base_lod + static_cast<int>(index);
					if(lod.lod_level == requested_level)
					{
						resident_requested = true;
						break;
					}
				}
			}
			if(lod.ready && !resident_requested)
			{
				lod.ready = false;
				lod.lod_level = -1;
			}
			bool replacement_requested = false;
			if(planet_id != 0 && lod.replacement_planet_id == planet_id)
			{
				for(uint32 index = 0; index < lod_count; ++index)
				{
					const int requested_level = base_lod + static_cast<int>(index);
					if(lod.replacement_lod_level == requested_level
						&& lod.replacement_origin == lodOrigin(requested_level, camera_position, block_samples))
					{
						replacement_requested = true;
						break;
					}
				}
			}
			if(lod.replacement_upload_pending && !replacement_requested)
			{
				lod.replacement_upload_pending = false;
				lod.replacement_lod_level = -1;
			}
		}
	}

	void PlanetRenderSystem::tick()
	{
		pollGenerationJobs();
		CameraSystem& camera = getCameraSystem();
		const PlanetSystem& planet_system = getPlanetSystem();
		const WorldBodySystem& body_system = getWorldBodySystem();
		const glm::dvec3 world_camera_position = camera.getWorldPosition();
		const PlanetData* selected_planet = nullptr;
		glm::dvec3 selected_local_camera(0.0);
		double selected_height = std::numeric_limits<double>::infinity();
		for(const PlanetData& planet : planet_system.getPlanets())
		{
			const WorldBody& body = body_system.getWorldBody(planet.world_body_id);
			const glm::dvec3 local_position = glm::conjugate(body.rotation) * (world_camera_position - body.position);
			const double height = planet_system.getPlanetHeightAboveSurface(planet.id, local_position);
			if(std::abs(height) < std::abs(selected_height))
			{
				selected_planet = &planet;
				selected_local_camera = local_position;
				selected_height = height;
			}
		}
		if(selected_planet == nullptr)
		{
			invalidateInactiveWindows(0, -1, glm::dvec3(0.0));
			sampled_planet_id = 0;
			sampled_camera_height = 0.0;
			has_render_target = false;
			return;
		}
		const PlanetSettings& settings = planet_system.getPlanetSettings(selected_planet->settings_id);
		const double relief = settings.maximum_terrain_relief * settings.radius / settings.terrain_noise_reference_radius;
		const int maximum_lod = static_cast<int>(std::ceil(std::log2(glm::max(1.0, (settings.radius + relief) / 23.5))));
		const int base_lod = targetBaseLod(selected_height, maximum_lod);
		const bool changed_planet = sampled_planet_id != selected_planet->id;
		const bool changed_target = changed_planet || sampled_base_lod != base_lod
			|| sampled_terrain_revision != selected_planet->terrain_revision;
		if(changed_target)
		{
			sampled_planet_id = selected_planet->id;
			sampled_base_lod = base_lod;
			sampled_terrain_revision = selected_planet->terrain_revision;
		}
		sampled_camera_position = selected_local_camera;
		sampled_camera_height = selected_height;
		has_render_target = true;
		ensureGenerationJobs(*selected_planet, base_lod, selected_local_camera);
	}

	void PlanetRenderSystem::ensureGenerationJobs(const PlanetData& planet, int base_lod,
		const glm::dvec3& camera_position)
	{
		const uint64 revision = planet.terrain_revision;
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(planet.settings_id);
		const double relief = settings.maximum_terrain_relief * settings.radius / settings.terrain_noise_reference_radius;
		const int maximum_lod = static_cast<int>(std::ceil(std::log2(glm::max(1.0, (settings.radius + relief) / 23.5))));
		constexpr double base_voxel_step = 1.0;
		invalidateInactiveWindows(planet.id, base_lod, camera_position);
		for(uint32 index = 0; index < lod_count; ++index)
		{
			const int level = base_lod + static_cast<int>(index);
			if(level > maximum_lod)
			{
				continue;
			}
			const double step = std::ldexp(base_voxel_step, level);
			const glm::dvec3 origin = lodOrigin(level, camera_position, block_samples);
			LodWindow& resident = lod_windows[index];
			if(!resident.ready || resident.planet_id != planet.id
				|| resident.terrain_revision != revision || resident.lod_level != level || resident.origin != origin)
			{
				for(uint32 cached_index = 0; cached_index < lod_count; ++cached_index)
				{
					if(cached_index == index)
					{
						continue;
					}
					LodWindow& cached = lod_windows[cached_index];
					if(cached.ready && cached.planet_id == planet.id && cached.terrain_revision == revision
						&& cached.lod_level == level && cached.origin == origin)
					{
						std::swap(resident, cached);
						break;
					}
					if(cached.replacement_upload_pending && cached.replacement_planet_id == planet.id
						&& cached.replacement_terrain_revision == revision
						&& cached.replacement_lod_level == level && cached.replacement_origin == origin)
					{
						std::swap(resident, cached);
						break;
					}
				}
			}
			if(resident.ready && resident.planet_id == planet.id
				&& resident.terrain_revision == revision && resident.lod_level == level && resident.origin == origin)
			{
				continue;
			}
			if(resident.replacement_upload_pending && resident.replacement_planet_id == planet.id
				&& resident.replacement_terrain_revision == revision
				&& resident.replacement_lod_level == level
				&& resident.replacement_origin == origin)
			{
				continue;
			}
			bool all_chunks_cached = true;
			for(uint32 z = 0; z < blocks_per_axis; ++z)
			{
				for(uint32 y = 0; y < blocks_per_axis; ++y)
				{
					for(uint32 x = 0; x < blocks_per_axis; ++x)
					{
						const LodCacheKey chunk_key = makeChunkCacheKey(planet.id, level, origin, x, y, z);
						const auto cached_chunk = lod_cache_index.find(chunk_key);
						if(cached_chunk == lod_cache_index.end()
							|| lod_cache_entries[cached_chunk->second].terrain_revision != revision)
						{
							all_chunks_cached = false;
						}
						else
						{
							lod_cache_entries[cached_chunk->second].last_used = ++lod_cache_clock;
						}
					}
				}
			}
			if(all_chunks_cached)
			{
				resident.replacement_origin = origin;
				resident.replacement_lod_level = level;
				resident.replacement_planet_id = planet.id;
				resident.replacement_terrain_revision = revision;
				resident.replacement_upload_pending = true;
				continue;
			}
			if(lod_generator.hasMatchingJob(planet, revision, level, origin))
			{
				continue;
			}
			lod_generator.startJob(index, planet, origin, step, level, revision);
		}
	}

	void PlanetRenderSystem::pollGenerationJobs()
	{
		PlanetLodGenerator::Result job;
		while(lod_generator.takeCompleted(job))
		{
			const int destination_index = job.lod_level - sampled_base_lod;
			if(job.succeeded && job.planet != nullptr && job.planet->id == sampled_planet_id
				&& destination_index >= 0 && destination_index < static_cast<int>(lod_count)
				&& job.origin == lodOrigin(job.lod_level, sampled_camera_position, block_samples))
			{
				LodWindow& resident = lod_windows[destination_index];
				bool chunks_stored = true;
				constexpr size_t chunk_sample_count = chunk_texture_size * chunk_texture_size * chunk_texture_size;
				for(uint32 chunk_z = 0; chunk_z < blocks_per_axis; ++chunk_z)
				{
					for(uint32 chunk_y = 0; chunk_y < blocks_per_axis; ++chunk_y)
					{
						for(uint32 chunk_x = 0; chunk_x < blocks_per_axis; ++chunk_x)
						{
							DynamicArray<float> terrain_chunk;
							DynamicArray<float> fluid_chunk;
							DynamicArray<uint8> material_chunk;
							DynamicArray<glm::vec4> gradient_chunk;
							terrain_chunk.resize(chunk_sample_count);
							fluid_chunk.resize(chunk_sample_count);
							material_chunk.resize(chunk_sample_count);
							gradient_chunk.resize(chunk_sample_count);
							bool chunk_has_positive_density = false;
							for(uint32 z = 0; z < chunk_texture_size; ++z)
							{
								for(uint32 y = 0; y < chunk_texture_size; ++y)
								{
									for(uint32 x = 0; x < chunk_texture_size; ++x)
									{
										const uint32 source_x = glm::clamp(static_cast<int>(chunk_x * block_samples + x) - static_cast<int>(chunk_halo), 0,
											static_cast<int>(samples_per_lod) - 1);
										const uint32 source_y = glm::clamp(static_cast<int>(chunk_y * block_samples + y) - static_cast<int>(chunk_halo), 0,
											static_cast<int>(samples_per_lod) - 1);
										const uint32 source_z = glm::clamp(static_cast<int>(chunk_z * block_samples + z) - static_cast<int>(chunk_halo), 0,
											static_cast<int>(samples_per_lod) - 1);
										const size_t destination = (static_cast<size_t>(z) * chunk_texture_size + y) * chunk_texture_size + x;
										const size_t source = sampleIndex(source_x, source_y, source_z);
										terrain_chunk[destination] = job.terrain_density[source];
										fluid_chunk[destination] = job.fluid_density[source];
										material_chunk[destination] = job.materials[source];
										gradient_chunk[destination] = job.gradient[source];
										if(x >= chunk_halo && x < chunk_halo + block_samples
											&& y >= chunk_halo && y < chunk_halo + block_samples
											&& z >= chunk_halo && z < chunk_halo + block_samples)
										{
											chunk_has_positive_density |= job.terrain_density[source] > 0.0f
												|| job.fluid_density[source] > 0.0f;
										}
									}
								}
							}
							const LodCacheKey chunk_key = makeChunkCacheKey(job.planet->id, job.lod_level,
								job.origin, chunk_x, chunk_y, chunk_z);
							chunks_stored &= storeLodCacheChunk(chunk_key, job.terrain_revision,
								chunk_has_positive_density, terrain_chunk, fluid_chunk, material_chunk, gradient_chunk) >= 0;
						}
					}
				}
				resident.replacement_origin = job.origin;
				resident.replacement_lod_level = job.lod_level;
				resident.replacement_planet_id = job.planet->id;
				resident.replacement_terrain_revision = job.terrain_revision;
				resident.replacement_upload_pending = chunks_stored;
			}
		}
	}
}

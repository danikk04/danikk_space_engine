#include <cmath>
#include <cstring>
#include <span>
#include <utility>

#include <danikk_space_engine/render/planet_lod_window_manager.h>
#include <danikk_space_engine/render/planet_render_selector.h>
#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	PlanetLodWindowManager& getPlanetLodWindowManager()
	{
		static PlanetLodWindowManager manager;
		return manager;
	}

	PlanetLodWindowManager::PlanetLodWindowManager()
	{
		windows.resize(lod_count);
		for(Window& window : windows)
		{
			for(int32& slot : window.chunk_cache_slots)
			{
				slot = -1;
			}
		}
	}

	void PlanetLodWindowManager::shutdown()
	{
		lod_generator.shutdown();
		for(Window& window : windows)
		{
			window = {};
			for(int32& slot : window.chunk_cache_slots)
			{
				slot = -1;
			}
		}
		chunk_cache.shutdown();
	}

	bool PlanetLodWindowManager::hasReadyWindow(PlanetId planet_id, int base_lod) const
	{
		for(uint32 index = 0; index < lod_count; ++index)
		{
			const Window& window = windows[index];
			if(window.ready && window.planet_id == planet_id
				&& window.lod_level == base_lod + static_cast<int>(index))
			{
				return true;
			}
		}
		return false;
	}

	const PlanetLodWindowManager::Window& PlanetLodWindowManager::getWindow(uint32 index) const
	{
		return windows[index];
	}

	size_t PlanetLodWindowManager::getChunkUploadSlotCount() const
	{
		return chunk_cache.size();
	}

	int32 PlanetLodWindowManager::findChunk(const PlanetLodChunkCache::Key& key) const
	{
		return chunk_cache.find(key);
	}

	const PlanetLodChunkCache::Entry& PlanetLodWindowManager::getChunkUploadEntry(size_t slot) const
	{
		return chunk_cache.getEntry(slot);
	}

	void PlanetLodWindowManager::copyCollisionMasks(std::span<uint32> destination) const
	{
		constexpr size_t word_count = PlanetLodChunkCache::CollisionMask::word_count;
		const size_t expected_size = chunk_cache.size() * word_count;
		if(destination.size() != expected_size)
		{
			return;
		}
		for(size_t slot = 0; slot < chunk_cache.size(); ++slot)
		{
			const PlanetLodChunkCache::CollisionMask& mask = chunk_cache.getEntry(slot).collision_mask;
			std::memcpy(destination.data() + slot * word_count, mask.words, sizeof(mask.words));
		}
	}

	void PlanetLodWindowManager::removeChunk(size_t slot)
	{
		chunk_cache.remove(slot);
	}

	void PlanetLodWindowManager::markChunkUploaded(size_t slot)
	{
		PlanetLodChunkCache::Entry& entry = chunk_cache.getEntry(slot);
		entry.terrain_density.resize(0);
		entry.fluid_density.resize(0);
		entry.materials.resize(0);
		entry.gradient.resize(0);
	}

	void PlanetLodWindowManager::cancelReplacementUpload(uint32 index)
	{
		Window& window = windows[index];
		window.replacement_upload_pending = false;
		window.replacement_lod_level = -1;
	}

	void PlanetLodWindowManager::completeReplacementUpload(uint32 index,
		std::span<const int32> resolved_chunk_slots, bool has_positive_density)
	{
		if(resolved_chunk_slots.size() != 27)
		{
			return;
		}
		Window& window = windows[index];
		std::memcpy(window.chunk_cache_slots, resolved_chunk_slots.data(), sizeof(window.chunk_cache_slots));
		window.origin = window.replacement_origin;
		window.lod_level = window.replacement_lod_level;
		window.planet_id = window.replacement_planet_id;
		window.terrain_revision = window.replacement_terrain_revision;
		window.has_positive_density = has_positive_density;
		window.ready = true;
		window.replacement_upload_pending = false;
	}

	size_t PlanetLodWindowManager::sampleIndex(uint32 x, uint32 y, uint32 z)
	{
		return (static_cast<size_t>(z) * samples_per_lod + y) * samples_per_lod + x;
	}

	glm::dvec3 PlanetLodWindowManager::lodOrigin(int level, const glm::dvec3& camera_position,
		double block_sample_count)
	{
		const double step = std::ldexp(1.0, level);
		const double block_size = block_sample_count * step;
		const glm::dvec3 snapped_center = glm::floor(camera_position / block_size + glm::dvec3(0.5)) * block_size;
		return snapped_center - glm::dvec3(23.5 * step);
	}

	PlanetLodChunkCache::Key PlanetLodWindowManager::makeChunkCacheKey(PlanetId planet_id, int level,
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

	void PlanetLodWindowManager::invalidateInactiveWindows(PlanetId planet_id, int base_lod,
		const glm::dvec3& camera_position)
	{
		for(Window& window : windows)
		{
			bool resident_requested = false;
			if(planet_id != 0 && window.planet_id == planet_id)
			{
				for(uint32 index = 0; index < lod_count; ++index)
				{
					if(window.lod_level == base_lod + static_cast<int>(index))
					{
						resident_requested = true;
						break;
					}
				}
			}
			if(window.ready && !resident_requested)
			{
				window.ready = false;
				window.lod_level = -1;
			}
			bool replacement_requested = false;
			if(planet_id != 0 && window.replacement_planet_id == planet_id)
			{
				for(uint32 index = 0; index < lod_count; ++index)
				{
					const int requested_level = base_lod + static_cast<int>(index);
					if(window.replacement_lod_level == requested_level
						&& window.replacement_origin == lodOrigin(requested_level, camera_position, block_samples))
					{
						replacement_requested = true;
						break;
					}
				}
			}
			if(window.replacement_upload_pending && !replacement_requested)
			{
				window.replacement_upload_pending = false;
				window.replacement_lod_level = -1;
			}
		}
	}

	void PlanetLodWindowManager::pollGenerationJobs(PlanetId active_planet_id, int active_base_lod,
		const glm::dvec3& active_camera_position)
	{
		PlanetLodGenerator::Result job;
		while(lod_generator.takeCompleted(job))
		{
			const int destination_index = job.lod_level - active_base_lod;
			if(!job.succeeded || job.planet == nullptr || job.planet->id != active_planet_id
				|| destination_index < 0 || destination_index >= static_cast<int>(lod_count)
				|| job.origin != lodOrigin(job.lod_level, active_camera_position, block_samples))
			{
				continue;
			}
			Window& resident = windows[destination_index];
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
						PlanetLodChunkCache::CollisionMask collision_mask;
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
									const uint32 source_x = glm::clamp(static_cast<int>(chunk_x * block_samples + x)
										- static_cast<int>(chunk_halo), 0, static_cast<int>(samples_per_lod) - 1);
									const uint32 source_y = glm::clamp(static_cast<int>(chunk_y * block_samples + y)
										- static_cast<int>(chunk_halo), 0, static_cast<int>(samples_per_lod) - 1);
									const uint32 source_z = glm::clamp(static_cast<int>(chunk_z * block_samples + z)
										- static_cast<int>(chunk_halo), 0, static_cast<int>(samples_per_lod) - 1);
									const size_t destination = (static_cast<size_t>(z) * chunk_texture_size + y)
										* chunk_texture_size + x;
									const size_t source = sampleIndex(source_x, source_y, source_z);
									terrain_chunk[destination] = job.terrain_density[source];
									fluid_chunk[destination] = job.fluid_density[source];
									material_chunk[destination] = job.materials[source];
									gradient_chunk[destination] = job.gradient[source];
									// Include halo samples too: ray samples near chunk boundaries
									// interpolate across them. Fluid density is normalized by LOD
									// step, so retain chunks within half a voxel diagonal of zero.
									chunk_has_positive_density |= job.terrain_density[source] > 0.0f
										|| job.fluid_density[source] > -0.8660254f;
								}
							}
						}
						buildCollisionMask(terrain_chunk.data(), fluid_chunk.data(), collision_mask);
						const PlanetLodChunkCache::Key chunk_key = makeChunkCacheKey(job.planet->id,
							job.lod_level, job.origin, chunk_x, chunk_y, chunk_z);
						chunks_stored &= storeChunk(chunk_key, job.terrain_revision, chunk_has_positive_density,
							collision_mask,
							terrain_chunk, fluid_chunk, material_chunk, gradient_chunk) >= 0;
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

	void PlanetLodWindowManager::ensureGenerationJobs(const PlanetData& planet, int base_lod,
		const glm::dvec3& camera_position)
	{
		const uint64 revision = planet.terrain_revision;
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(planet.settings_id);
		const double relief = settings.maximum_terrain_relief * settings.radius / settings.terrain_noise_reference_radius;
		const int maximum_lod = static_cast<int>(std::ceil(std::log2(glm::max(1.0, (settings.radius + relief) / 23.5))));
		invalidateInactiveWindows(planet.id, base_lod, camera_position);
		for(uint32 index = 0; index < lod_count; ++index)
		{
			const int level = base_lod + static_cast<int>(index);
			if(level > maximum_lod)
			{
				continue;
			}
			const double step = std::ldexp(1.0, level);
			const glm::dvec3 origin = lodOrigin(level, camera_position, block_samples);
			Window& resident = windows[index];
			if(!resident.ready || resident.planet_id != planet.id || resident.terrain_revision != revision
				|| resident.lod_level != level || resident.origin != origin)
			{
				for(uint32 cached_index = 0; cached_index < lod_count; ++cached_index)
				{
					if(cached_index == index)
					{
						continue;
					}
					Window& cached = windows[cached_index];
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
			if(resident.ready && resident.planet_id == planet.id && resident.terrain_revision == revision
				&& resident.lod_level == level && resident.origin == origin)
			{
				continue;
			}
			if(resident.replacement_upload_pending && resident.replacement_planet_id == planet.id
				&& resident.replacement_terrain_revision == revision && resident.replacement_lod_level == level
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
						const PlanetLodChunkCache::Key key = makeChunkCacheKey(planet.id, level, origin, x, y, z);
						const int32 slot = chunk_cache.find(key);
						if(slot < 0 || chunk_cache.getEntry(slot).terrain_revision != revision)
						{
							all_chunks_cached = false;
						}
						else
						{
							chunk_cache.markUsed(static_cast<size_t>(slot));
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

	int32 PlanetLodWindowManager::storeChunk(const PlanetLodChunkCache::Key& key, uint64 terrain_revision,
		bool has_positive_density, const PlanetLodChunkCache::CollisionMask& collision_mask,
		DynamicArray<float>& terrain_density, DynamicArray<float>& fluid_density,
		DynamicArray<uint8>& materials, DynamicArray<glm::vec4>& gradient)
	{
		int32 referenced_slots[lod_count * 27];
		for(int32& slot : referenced_slots)
		{
			slot = -1;
		}
		uint32 index = 0;
		for(const Window& window : windows)
		{
			if(window.ready)
			{
				for(const int32 slot : window.chunk_cache_slots)
				{
					referenced_slots[index++] = slot;
				}
			}
		}
		return chunk_cache.store(key, terrain_revision, has_positive_density, collision_mask, terrain_density,
			fluid_density, materials, gradient, chunk_texture_size * chunk_texture_size * chunk_texture_size,
			std::span<const int32>(referenced_slots));
	}

	void PlanetLodWindowManager::buildCollisionMask(const float* terrain_density, const float* fluid_density,
		PlanetLodChunkCache::CollisionMask& collision_mask)
	{
		constexpr uint32 chunk_cell_count = block_samples;
		constexpr uint32 sample_edge = chunk_texture_size;
		constexpr uint32 level3_cell_edge = chunk_cell_count / 8;
		for(uint32 z = 0; z < 8; ++z)
		{
			for(uint32 y = 0; y < 8; ++y)
			{
				for(uint32 x = 0; x < 8; ++x)
				{
					bool empty = true;
					const uint32 first_x = chunk_halo + x * level3_cell_edge;
					const uint32 first_y = chunk_halo + y * level3_cell_edge;
					const uint32 first_z = chunk_halo + z * level3_cell_edge;
					for(uint32 sample_z = first_z; sample_z <= first_z + level3_cell_edge && empty; ++sample_z)
					{
						for(uint32 sample_y = first_y; sample_y <= first_y + level3_cell_edge && empty; ++sample_y)
						{
							for(uint32 sample_x = first_x; sample_x <= first_x + level3_cell_edge; ++sample_x)
							{
								const size_t sample = (static_cast<size_t>(sample_z) * sample_edge + sample_y)
									* sample_edge + sample_x;
								if(terrain_density[sample] > 0.0f || fluid_density[sample] > 0.0f)
								{
									empty = false;
									break;
								}
							}
						}
					}
					const uint32 node = (z * 8 + y) * 8 + x;
					collision_mask.setEmpty(3, node, empty);
				}
			}
		}
		for(int level = 2; level >= 0; --level)
		{
			const uint32 axis_count = 1u << level;
			const uint32 child_axis_count = axis_count * 2;
			for(uint32 z = 0; z < axis_count; ++z)
			{
				for(uint32 y = 0; y < axis_count; ++y)
				{
					for(uint32 x = 0; x < axis_count; ++x)
					{
						bool empty = true;
						for(uint32 child_z = 0; child_z < 2 && empty; ++child_z)
						{
							for(uint32 child_y = 0; child_y < 2 && empty; ++child_y)
							{
								for(uint32 child_x = 0; child_x < 2; ++child_x)
								{
									const uint32 child_index = (((z * 2 + child_z) * child_axis_count
										+ (y * 2 + child_y)) * child_axis_count) + (x * 2 + child_x);
									if(!collision_mask.isEmpty(static_cast<uint32>(level + 1), child_index))
									{
										empty = false;
										break;
									}
								}
							}
						}
						const uint32 node = (z * axis_count + y) * axis_count + x;
						collision_mask.setEmpty(static_cast<uint32>(level), node, empty);
					}
				}
			}
		}
	}
}

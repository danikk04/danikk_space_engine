#include <cmath>
#include <cstddef>
#include <limits>
#include <span>
#include <utility>

#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	bool PlanetRenderSystem::LodCacheKey::operator==(const LodCacheKey& other) const
	{
		return planet_id == other.planet_id && lod_level == other.lod_level
			&& window_x == other.window_x && window_y == other.window_y && window_z == other.window_z;
	}

	size_t PlanetRenderSystem::LodCacheKeyHash::operator()(const LodCacheKey& key) const
	{
		size_t hash = std::hash<PlanetId>{}(key.planet_id);
		hash ^= std::hash<int>{}(key.lod_level) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		hash ^= std::hash<int64>{}(key.window_x) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		hash ^= std::hash<int64>{}(key.window_y) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		hash ^= std::hash<int64>{}(key.window_z) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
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

	PlanetRenderSystem::LodCacheKey PlanetRenderSystem::makeLodCacheKey(PlanetId planet_id, int level,
		const glm::dvec3& origin)
	{
		const double step = std::ldexp(1.0, level);
		const double block_size = block_samples * step;
		const glm::dvec3 grid_position = (origin + glm::dvec3(23.5 * step)) / block_size;
		return {planet_id, level, static_cast<int64>(std::llround(grid_position.x)),
			static_cast<int64>(std::llround(grid_position.y)), static_cast<int64>(std::llround(grid_position.z))};
	}

	PlanetRenderSystem::PlanetRenderSystem()
		: lod_cache_clock(0), sampled_planet_id(0), sampled_base_lod(0), sampled_camera_position(0.0),
		  sampled_camera_height(0.0), sampled_terrain_revision(0), has_render_target(false)
	{
		lod_windows.resize(lod_count);
		generation_jobs.resize(lod_count);
	}

	PlanetRenderSystem& getPlanetRenderSystem()
	{
		static PlanetRenderSystem system;
		return system;
	}

	void PlanetRenderSystem::shutdown()
	{
		for(LodGenerationJob& job : generation_jobs)
		{
			if(job.active)
			{
				job.task.waitFor();
				job.active = false;
			}
		}
		for(LodWindow& lod : lod_windows) lod = {};
		for(LodGenerationJob& job : generation_jobs) job = {};
		lod_cache_entries.resize(0);
		lod_cache_index.clear();
		lod_cache_clock = 0;
		sampled_planet_id = 0;
		has_render_target = false;
	}

	void PlanetRenderSystem::removeLodCacheEntry(size_t index)
	{
		const LodCacheKey removed_key = lod_cache_entries[index].key;
		lod_cache_index.erase(removed_key);
		const size_t last_index = lod_cache_entries.size() - 1;
		if(index != last_index)
		{
			lod_cache_entries[index] = std::move(lod_cache_entries[last_index]);
			lod_cache_index[lod_cache_entries[index].key] = index;
		}
		lod_cache_entries.pop();
	}

	void PlanetRenderSystem::storeLodCacheWindow(const LodCacheKey& key, uint64 terrain_revision,
		bool has_positive_density,
		DynamicArray<float>& density, DynamicArray<uint8>& materials, DynamicArray<glm::vec4>& gradient)
	{
		if(density.size() != samples_per_lod * samples_per_lod * samples_per_lod
			|| materials.size() != density.size() || gradient.size() != density.size())
		{
			return;
		}
		auto found = lod_cache_index.find(key);
		if(found != lod_cache_index.end())
		{
			LodCacheEntry& entry = lod_cache_entries[found->second];
			entry.terrain_revision = terrain_revision;
			entry.last_used = ++lod_cache_clock;
			entry.has_positive_density = has_positive_density;
			entry.density = std::move(density);
			entry.materials = std::move(materials);
			entry.gradient = std::move(gradient);
			return;
		}
		if(lod_cache_entries.size() == lod_cache_capacity)
		{
			size_t least_recent_index = 0;
			for(size_t index = 1; index < lod_cache_entries.size(); ++index)
			{
				if(lod_cache_entries[index].last_used < lod_cache_entries[least_recent_index].last_used)
				{
					least_recent_index = index;
				}
			}
			removeLodCacheEntry(least_recent_index);
		}
		LodCacheEntry& entry = lod_cache_entries.pushCtor();
		entry.key = key;
		entry.terrain_revision = terrain_revision;
		entry.last_used = ++lod_cache_clock;
		entry.has_positive_density = has_positive_density;
		entry.density = std::move(density);
		entry.materials = std::move(materials);
		entry.gradient = std::move(gradient);
		lod_cache_index[key] = lod_cache_entries.size() - 1;
	}

	bool PlanetRenderSystem::restoreLodCacheWindow(const LodCacheKey& key, uint64 terrain_revision,
		bool& has_positive_density,
		DynamicArray<float>& density, DynamicArray<uint8>& materials, DynamicArray<glm::vec4>& gradient)
	{
		auto found = lod_cache_index.find(key);
		if(found == lod_cache_index.end())
		{
			return false;
		}
		const size_t index = found->second;
		if(lod_cache_entries[index].terrain_revision != terrain_revision)
		{
			removeLodCacheEntry(index);
			return false;
		}
		LodCacheEntry& entry = lod_cache_entries[index];
		has_positive_density = entry.has_positive_density;
		density = std::move(entry.density);
		materials = std::move(entry.materials);
		gradient = std::move(entry.gradient);
		removeLodCacheEntry(index);
		return true;
	}

	void PlanetRenderSystem::cacheInactiveWindows(PlanetId planet_id, uint64 terrain_revision,
		int base_lod, const glm::dvec3& camera_position)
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
				if(lod.planet_id != planet_id || lod.terrain_revision == terrain_revision)
				{
					storeLodCacheWindow(makeLodCacheKey(lod.planet_id, lod.lod_level, lod.origin), lod.terrain_revision,
						lod.has_positive_density, lod.density, lod.materials, lod.gradient);
				}
				lod.ready = false;
				lod.upload_pending = false;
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
				if(lod.replacement_planet_id != planet_id
					|| lod.replacement_terrain_revision == terrain_revision)
				{
					storeLodCacheWindow(makeLodCacheKey(lod.replacement_planet_id,
						lod.replacement_lod_level, lod.replacement_origin), lod.replacement_terrain_revision,
						lod.replacement_has_positive_density, lod.replacement_density,
						lod.replacement_materials, lod.replacement_gradient);
				}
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
			cacheInactiveWindows(0, 0, -1, glm::dvec3(0.0));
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
		constexpr uint32 sample_count_per_lod = samples_per_lod * samples_per_lod * samples_per_lod;
		cacheInactiveWindows(planet.id, revision, base_lod, camera_position);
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
				&& resident.replacement_lod_level == level
				&& resident.replacement_origin == origin)
			{
				continue;
			}
			if(restoreLodCacheWindow(makeLodCacheKey(planet.id, level, origin), revision,
				resident.replacement_has_positive_density,
				resident.replacement_density, resident.replacement_materials, resident.replacement_gradient))
			{
				resident.replacement_origin = origin;
				resident.replacement_lod_level = level;
				resident.replacement_planet_id = planet.id;
				resident.replacement_terrain_revision = revision;
				resident.replacement_upload_pending = true;
				continue;
			}
			bool matching_job_exists = false;
			for(const LodGenerationJob& candidate : generation_jobs)
			{
				matching_job_exists |= candidate.active && candidate.planet == &planet
					&& candidate.lod_level == level
					&& candidate.origin == origin;
			}
			if(matching_job_exists)
			{
				continue;
			}
			LodGenerationJob& job = generation_jobs[index];
			if(job.active)
			{
				continue;
			}
			job.planet = &planet;
			job.origin = origin;
			job.step = step;
			job.lod_level = level;
			job.terrain_revision = revision;
			job.has_positive_density = false;
			job.density.resize(sample_count_per_lod);
			job.materials.resize(sample_count_per_lod, uint8(0));
			job.gradient.resize(sample_count_per_lod, glm::vec4(0.0f));
			job.active = true;
			job.task = danikk_framework::Task(&PlanetRenderSystem::generateLod, &job);
			job.task.run();
		}
	}

	void PlanetRenderSystem::generateLod(void* argument)
	{
		LodGenerationJob& job = *static_cast<LodGenerationJob*>(argument);
		//warning This worker samples live PlanetData; terrain edits may mutate its octree concurrently.
		constexpr uint32 sample_count_per_lod = samples_per_lod * samples_per_lod * samples_per_lod;
		job.has_positive_density = false;
		DynamicArray<uint8> material_mask(sample_count_per_lod, uint8(0));
		DynamicArray<uint8> water_mask(sample_count_per_lod, uint8(0));
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(job.planet->settings_id);
		for(uint32 z = 0; z < samples_per_lod; ++z)
		{
			for(uint32 y = 0; y < samples_per_lod; ++y)
			{
				for(uint32 x = 0; x < samples_per_lod; ++x)
				{
					const size_t index = sampleIndex(x, y, z);
					const glm::dvec3 position = job.origin + glm::dvec3(x, y, z) * job.step;
					const double terrain_density = PlanetSystem::sampleDensity(*job.planet, position,
						PlanetTerrainMode::cave_field_with_edits, job.step);
					const double sea_depth = settings.radius - glm::length(position);
					const double water_density = terrain_density < 0.0
						? glm::min(sea_depth, -terrain_density) : -1.0;
					const double density = glm::max(terrain_density, water_density);
					job.density[index] = static_cast<float>(density / job.step);
					job.has_positive_density |= density > 0.0;
					material_mask[index] = density > 0.0 ? 1 : 0;
					water_mask[index] = water_density > 0.0 ? 1 : 0;
				}
			}
		}
		const std::span<uint8> material_span(job.materials.data(), job.materials.size());
		const std::span<const uint8> mask_span(material_mask.data(), material_mask.size());
		glm::ivec3 first_changed(static_cast<int>(samples_per_lod));
		glm::ivec3 last_changed(-1);
		PlanetSystem::sampleMaterialChunk(*job.planet, job.origin,
			glm::ivec3(samples_per_lod), job.step, PlanetTerrainMode::heightmap_with_edits,
			material_span, first_changed, last_changed, mask_span, std::span<const uint8>());
		for(size_t index = 0; index < job.materials.size(); ++index)
		{
			if(water_mask[index] != 0)
			{
				job.materials[index] = static_cast<uint8>(default_materials::water);
			}
		}
		for(uint32 z = 0; z < samples_per_lod; ++z)
		{
			for(uint32 y = 0; y < samples_per_lod; ++y)
			{
				for(uint32 x = 0; x < samples_per_lod; ++x)
				{
					const uint32 xm = x == 0 ? x : x - 1;
					const uint32 xp = x + 1 == samples_per_lod ? x : x + 1;
					const uint32 ym = y == 0 ? y : y - 1;
					const uint32 yp = y + 1 == samples_per_lod ? y : y + 1;
					const uint32 zm = z == 0 ? z : z - 1;
					const uint32 zp = z + 1 == samples_per_lod ? z : z + 1;
					const float dx = job.density[sampleIndex(xp, y, z)] - job.density[sampleIndex(xm, y, z)];
					const float dy = job.density[sampleIndex(x, yp, z)] - job.density[sampleIndex(x, ym, z)];
					const float dz = job.density[sampleIndex(x, y, zp)] - job.density[sampleIndex(x, y, zm)];
					const glm::vec3 normal = glm::normalize(glm::vec3(dx, dy, dz) + glm::vec3(1e-8f));
					job.gradient[sampleIndex(x, y, z)] = glm::vec4(normal, 0.0f);
				}
			}
		}
	}

	void PlanetRenderSystem::pollGenerationJobs()
	{
		for(uint32 index = 0; index < lod_count; ++index)
		{
			LodGenerationJob& job = generation_jobs[index];
			if(!job.active || !job.task.isEnd())
			{
				continue;
			}
			bool succeeded = true;
			try
			{
				job.task.waitFor();
			}
			catch(...)
			{
				succeeded = false;
			}
			const int destination_index = job.lod_level - sampled_base_lod;
			if(succeeded && job.planet != nullptr && job.planet->id == sampled_planet_id
				&& destination_index >= 0 && destination_index < static_cast<int>(lod_count)
				&& job.origin == lodOrigin(job.lod_level, sampled_camera_position, block_samples))
			{
				LodWindow& resident = lod_windows[destination_index];
				resident.replacement_density = std::move(job.density);
				resident.replacement_materials = std::move(job.materials);
				resident.replacement_gradient = std::move(job.gradient);
				resident.replacement_origin = job.origin;
				resident.replacement_lod_level = job.lod_level;
				resident.replacement_planet_id = job.planet->id;
				resident.replacement_terrain_revision = job.planet->terrain_revision;
				resident.replacement_has_positive_density = job.has_positive_density;
				resident.replacement_upload_pending = true;
			}
			job.active = false;
			job.planet = nullptr;
			job.task = danikk_framework::Task{};
		}
	}
}

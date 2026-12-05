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
	namespace
	{
		constexpr uint32 samples_per_lod = 48;
		constexpr uint32 sample_count_per_lod = samples_per_lod * samples_per_lod * samples_per_lod;
		constexpr double base_voxel_step = 1.0;

		int targetBaseLod(double height, int maximum_lod)
		{
			if(height <= 0.0)
			{
				return 0;
			}
			const double scale = glm::max(height, 31.0) / 31.0;
			return glm::clamp(static_cast<int>(std::floor(std::log2(scale))), 0, maximum_lod);
		}

		size_t sampleIndex(uint32 x, uint32 y, uint32 z)
		{
			return (static_cast<size_t>(z) * samples_per_lod + y) * samples_per_lod + x;
		}

		glm::dvec3 lodOrigin(int level, const glm::dvec3& camera_position, double block_sample_count)
		{
			const double step = std::ldexp(base_voxel_step, level);
			const double block_size = block_sample_count * step;
			const glm::dvec3 snapped_center = glm::floor(camera_position / block_size + glm::dvec3(0.5)) * block_size;
			return snapped_center - glm::dvec3(23.5 * step);
		}
	}

	PlanetRenderSystem::PlanetRenderSystem()
		: sampled_planet_id(0), sampled_base_lod(0), sampled_camera_position(0.0),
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
		sampled_planet_id = 0;
		has_render_target = false;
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
					if(cached.ready && cached.planet_id == planet.id
						&& cached.lod_level == level && cached.origin == origin)
					{
						std::swap(resident, cached);
						resident.upload_pending = resident.ready;
						cached.upload_pending = cached.ready;
						break;
					}
					if(cached.replacement_upload_pending && cached.replacement_planet_id == planet.id
						&& cached.replacement_terrain_revision == revision
						&& cached.replacement_lod_level == level && cached.replacement_origin == origin)
					{
						std::swap(resident, cached);
						resident.upload_pending = resident.ready;
						cached.upload_pending = cached.ready;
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
				&& resident.replacement_terrain_revision == revision && resident.replacement_lod_level == level
				&& resident.replacement_origin == origin)
			{
				continue;
			}
			bool matching_job_exists = false;
			for(const LodGenerationJob& candidate : generation_jobs)
			{
				matching_job_exists |= candidate.active && candidate.planet == &planet
					&& candidate.terrain_revision == revision && candidate.lod_level == level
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
				&& job.terrain_revision == sampled_terrain_revision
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
				resident.replacement_terrain_revision = job.terrain_revision;
				resident.replacement_upload_pending = true;
			}
			job.active = false;
			job.planet = nullptr;
			job.task = danikk_framework::Task{};
		}
	}
}

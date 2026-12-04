#include "internal.h"
#include <limits>

#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	using namespace scalar_field_planet_render_internal;

	void ScalarFieldPlanetRenderSystem::tick()
	{
		PROFILER_WATCH();
		const PlanetSystem& planets = getPlanetSystem();
		const WorldBodySystem& bodies = getWorldBodySystem();
		const CameraSystem& camera = getCameraSystem();
		const glm::dvec3 camera_position = camera.getWorldPosition();
		const PlanetData* selected_planet = nullptr;
		glm::dvec3 window_center(0.0);
		double nearest_surface = std::numeric_limits<double>::infinity();
		for(const PlanetData& planet : planets.getPlanets())
		{
			const WorldBody& body = bodies.getWorldBody(planet.world_body_id);
			const glm::dvec3 local_camera = glm::conjugate(body.rotation) * (camera_position - body.position);
			const double height = planets.getPlanetHeightAboveSurface(planet.id, local_camera);
			const double distance = std::abs(height);
			if(distance < nearest_surface)
			{
				nearest_surface = distance;
				selected_planet = &planet;
				window_center = local_camera;
			}
		}
		const std::lock_guard publication_lock(lodPublicationMutex());
		if(selected_planet == nullptr)
		{
			if(sampled_planet_id != 0)
			{
				resetWindow();
			}
			return;
		}
		if(sampled_planet_id != selected_planet->id)
		{
			resetWindow();
			sampled_planet_id = selected_planet->id;
			terrain_basis = makeTerrainBasis(window_center, glm::dmat3(1.0));
		}
		const int planet_lod_level = planetLodLevel(planets.getPlanetSettings(selected_planet->settings_id));
		pollLodGenerationJobs(*selected_planet);

		LodGenerationJob& planet_job = lod_generation_jobs[planet_lod_slot];
		if(!planet_job.is_active)
		{
			const bool matches = planet_job.planet_id == selected_planet->id
				&& planet_job.terrain_revision == selected_planet->terrain_revision
				&& planet_job.lod_level == planet_lod_level;
			if(matches && planet_job.density.size() == lod_sample_count)
			{
				publishLodSamples(planet_lod_slot);
			}
			else if(!matches || !lod_windows[planet_lod_slot].ready)
			{
				scheduleLodGeneration(*selected_planet, planet_lod_slot, planet_lod_level, glm::dvec3(0.0), glm::dmat3(1.0));
			}
		}

		tickDetail(*selected_planet, window_center);
	}

	void ScalarFieldPlanetRenderSystem::tickDetail(const PlanetData& planet, const glm::dvec3& camera_position)
	{
		LodWindow& window = lod_windows[0];
		LodGenerationJob& job = lod_generation_jobs[0];
		const double radius = glm::length(camera_position);
		const glm::dvec3 up = radius > 1e-12 ? camera_position / radius : terrain_basis[1];
		const bool basis_changed = glm::dot(up, terrain_basis[1]) < std::cos(glm::radians(3.0));
		const bool edited = sampled_terrain_revision != planet.terrain_revision;
		if(!window.ready || basis_changed)
		{
			detail_entries.resize(detail_count);
			std::fill_n(detail_entries.data(), detail_count, detail_pending);
			if(basis_changed)
			{
				terrain_basis = makeTerrainBasis(up, terrain_basis);
			}
			window.ready = true;
			window.gpu_upload_pending = true;
		}
		const glm::dvec3 center = glm::floor(glm::transpose(terrain_basis) * camera_position / double(samples_per_block));
		if(window.center_block != center)
		{
			for(int z = -detail_radius; z <= detail_radius; ++z)
			{
				for(int y = -detail_radius; y <= detail_radius; ++y)
				{
					for(int x = -detail_radius; x <= detail_radius; ++x)
					{
						const glm::dvec3 block = center + glm::dvec3(x, y, z);
						uint32& entry = detail_entries[detailIndex(block)];
						if(!detailContains(window.center_block, block) || (entry & detail_deferred) != 0)
						{
							entry = detail_pending;
						}
					}
				}
			}
			window.center_block = center;
			window.gpu_upload_pending = true;
		}
		if(edited)
		{
			if(pending_dirty_regions.empty())
			{
				for(uint32& entry : detail_entries)
				{
					if((entry & 3u) != detail_pending)
					{
						entry |= detail_dirty;
					}
				}
			}
			const glm::dmat3 inverse_basis = glm::transpose(terrain_basis);
			for(const PlanetTerrainDirtyRegion& region : pending_dirty_regions)
			{
				const glm::dvec3 local_center = inverse_basis * region.center;
				// Include blocks that read the edit through their gradient and material halo.
				const double extent = region.radius + block_halo;
				const glm::dvec3 first = glm::ceil((local_center - extent) / double(samples_per_block)) - 1.0;
				const glm::dvec3 last = glm::floor((local_center + extent) / double(samples_per_block));
				const glm::ivec3 lower(glm::clamp(first - center, glm::dvec3(-detail_radius), glm::dvec3(detail_radius + 1)));
				const glm::ivec3 upper(glm::clamp(last - center, glm::dvec3(-detail_radius - 1), glm::dvec3(detail_radius)));
				for(int z = lower.z; z <= upper.z; ++z)
				{
					for(int y = lower.y; y <= upper.y; ++y)
					{
						for(int x = lower.x; x <= upper.x; ++x)
						{
							uint32& entry = detail_entries[detailIndex(center + glm::dvec3(x, y, z))];
							entry = (entry & ~detail_deferred) | detail_dirty;
						}
					}
				}
			}
			sampled_terrain_revision = planet.terrain_revision;
			pending_dirty_regions.clear();
		}
		if(job.is_active || !job.detail_blocks.isEmpty())
		{
			return;
		}
		// Refresh visible edits before filling previously missing blocks.
		for(int pass = 0; pass < 2 && job.detail_blocks.size() < detail_batch_size; ++pass)
		{
			if(pass == 0 && !std::any_of(detail_entries.begin(), detail_entries.end(), detailIsDirty))
			{
				continue;
			}
			for(int shell = 0; shell <= detail_radius && job.detail_blocks.size() < detail_batch_size; ++shell)
			{
				for(int z = -shell; z <= shell && job.detail_blocks.size() < detail_batch_size; ++z)
				{
					for(int y = -shell; y <= shell && job.detail_blocks.size() < detail_batch_size; ++y)
					{
						for(int x = -shell; x <= shell && job.detail_blocks.size() < detail_batch_size; ++x)
						{
							const glm::dvec3 offset(x, y, z);
							if(detailDistance(offset) != shell)
							{
								continue;
							}
							const glm::dvec3 block = center + offset;
							const uint32 entry = detail_entries[detailIndex(block)];
							if(pass == 0 ? detailIsDirty(entry) : entry == detail_pending)
							{
								job.detail_blocks.push(DetailBlock{block, detail_pending});
							}
						}
					}
				}
			}
		}
		if(!job.detail_blocks.isEmpty())
		{
			job.planet_id = planet.id;
			job.terrain_revision = planet.terrain_revision;
			job.planet = &planet;
			job.lod_index = 0;
			job.step = 1.0;
			job.terrain_basis = terrain_basis;
			job.task = danikk_framework::Task(&ScalarFieldPlanetRenderSystem::generateDetailBatch, &job);
			job.is_active = true;
			job.task.run();
		}
	}

	void ScalarFieldPlanetRenderSystem::publishLodSamples(int index)
	{
		LodGenerationJob& job = lod_generation_jobs[index];
		LodWindow& lod = lod_windows[index];
		lod.density = static_cast<DynamicArray<uint16>&&>(job.density);
		lod.ocean_floor_depth = static_cast<DynamicArray<uint16>&&>(job.ocean_floor_depth);
		lod.materials = static_cast<DynamicArray<uint8>&&>(job.materials);
		lod.gradient = static_cast<DynamicArray<uint16>&&>(job.gradient);
		lod.center_block = job.target_center_block;
		lod.ready = true;
		lod.gpu_upload_pending = true;
	}
}

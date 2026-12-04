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
		double selected_height = 0.0;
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
				selected_height = height;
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
		const bool changed_planet = sampled_planet_id != selected_planet->id;
		const int planet_lod_level = planetLodLevel(planets.getPlanetSettings(selected_planet->settings_id));
		const int base_lod_level = glm::min(targetLodBaseLevel(selected_height), planet_lod_level);
		const int local_lod_count = glm::min(planet_lod_slot, planet_lod_level - base_lod_level);
		glm::dmat3 target_basis = changed_planet ? glm::dmat3(1.0) : terrain_basis;
		const double camera_radius = glm::length(window_center);
		const glm::dvec3 radial_up = camera_radius > 1e-12 ? window_center / camera_radius : target_basis[1];
		const double basis_alignment = std::cos(glm::radians(3.0));
		if(changed_planet || sampled_lod_base_level < 0 || glm::dot(radial_up, target_basis[1]) < basis_alignment)
		{
			const LodGenerationJob& pending = lod_generation_jobs[0];
			const bool can_keep_pending_basis = local_lod_count > 0 && pending.planet_id == selected_planet->id
				&& pending.lod_level == base_lod_level && glm::dot(radial_up, pending.terrain_basis[1]) >= basis_alignment;
			target_basis = can_keep_pending_basis ? pending.terrain_basis : makeTerrainBasis(radial_up, target_basis);
		}
		if(changed_planet)
		{
			resetWindow();
			sampled_planet_id = selected_planet->id;
		}
		pollLodGenerationJobs(*selected_planet);

		// With no visible local set yet, publish each ready window as it arrives.
		if(sampled_lod_base_level < 0)
		{
			terrain_basis = target_basis;
			sampled_lod_base_level = base_lod_level;
			sampled_terrain_revision = selected_planet->terrain_revision;
		}
		const bool active_set_matches = sampled_lod_base_level == base_lod_level
			&& sampled_terrain_revision == selected_planet->terrain_revision
			&& sameTerrainBasis(terrain_basis, target_basis);
		int remaining_publications = 2;
		for(int index = 0; index < local_lod_count; ++index)
		{
			if(lod_windows[index].gpu_upload_pending)
			{
				--remaining_publications;
			}
		}
		bool all_lods_ready = true;
		bool local_generation_blocked = false;
		bool lod_has_staged_samples[active_lod_count] = {};
		for(int index = 0; index < local_lod_count; ++index)
		{
			const LodWindow& lod = lod_windows[index];
			const double step = lodStep(base_lod_level + index);
			const double block_side = samples_per_block * step;
			const glm::dvec3 grid_camera = glm::transpose(target_basis) * window_center / block_side;
			const glm::dvec3 center_block = glm::floor(grid_camera + glm::dvec3(0.5));
			const bool active_window_is_current = active_set_matches && lod.ready && lod.center_block == center_block;
			LodGenerationJob& job = lod_generation_jobs[index];
			const bool job_matches_set = job.planet_id == selected_planet->id
				&& job.terrain_revision == selected_planet->terrain_revision
				&& job.lod_level == base_lod_level + index && sameTerrainBasis(job.terrain_basis, target_basis);
			const bool job_matches_target = job_matches_set && job.target_center_block == center_block;
			const bool staged_samples_ready = !job.is_active && job_matches_set && job.density.size() == lod_sample_count;
			if(active_window_is_current)
			{
				if(!job.is_active && job.planet_id != 0 && !job_matches_target)
				{
					job.planet_id = 0;
					job.density.clear();
					job.ocean_floor_depth.clear();
					job.materials.clear();
					job.gradient.clear();
				}
				continue;
			}
			if(staged_samples_ready && (job_matches_target || active_set_matches
				|| glm::all(glm::lessThan(glm::abs(grid_camera - job.target_center_block), glm::dvec3(1.0)))))
			{
				if(active_set_matches)
				{
					if(remaining_publications > 0)
					{
						publishLodSamples(index);
						--remaining_publications;
					}
					continue;
				}
				lod_has_staged_samples[index] = true;
				continue;
			}
			all_lods_ready = false;
			if(local_generation_blocked)
			{
				continue;
			}
			if(job.is_active)
			{
				local_generation_blocked = true;
				continue;
			}
			job.planet_id = 0;
			job.density.clear();
			job.ocean_floor_depth.clear();
			job.materials.clear();
			job.gradient.clear();
			scheduleLodGeneration(*selected_planet, index, base_lod_level + index, center_block, target_basis, active_set_matches && lod.ready);
			local_generation_blocked = true;
		}
		if(all_lods_ready)
		{
			for(int index = 0; index < local_lod_count; ++index)
			{
				if(!lod_has_staged_samples[index])
				{
					continue;
				}
				publishLodSamples(index);
			}
			terrain_basis = target_basis;
			sampled_lod_base_level = base_lod_level;
			sampled_terrain_revision = selected_planet->terrain_revision;
			pending_dirty_regions.clear();
		}

		LodGenerationJob& planet_job = lod_generation_jobs[planet_lod_slot];
		const LodWindow& planet_window = lod_windows[planet_lod_slot];
		if(!planet_job.is_active)
		{
			const bool matches = planet_job.planet_id == selected_planet->id
				&& planet_job.terrain_revision == selected_planet->terrain_revision
				&& planet_job.lod_level == planet_lod_level;
			if(matches && planet_job.density.size() == planet_sample_count * 2)
			{
				publishLodSamples(planet_lod_slot);
			}
			else if(!matches || (!planet_window.ready && !planet_window.gpu_upload_pending))
			{
				scheduleLodGeneration(*selected_planet, planet_lod_slot, planet_lod_level, glm::dvec3(0.0), glm::dmat3(1.0), false);
			}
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
		if(index == planet_lod_slot)
		{
			lod.uploaded_planet_slices = 0;
		}
		else
		{
			lod.ready = true;
		}
		lod.gpu_upload_pending = true;
	}
}

#include "internal.h"
#include <limits>

#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	using namespace scalar_field_planet_render_internal;

	void ScalarFieldPlanetRenderSystem::tick()
	{
		PROFILER_WATCH();
		const PlanetSystem& planets = world.getPlanetSystem();
		const WorldBodySystem& bodies = world.getWorldBodySystem();
		const CameraSystem& camera = world.getCameraSystem();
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
		if(selected_planet == nullptr)
		{
			if(sampled_planet_id != 0)
			{
				resetWindow();
			}
			return;
		}
		const bool changed_planet = sampled_planet_id != selected_planet->id;
		glm::dmat3 target_basis = terrain_basis;
		if(changed_planet)
		{
			target_basis = makeTerrainBasis(window_center, glm::dmat3(1.0));
		}
		else
		{
			const double camera_radius = glm::length(window_center);
			const glm::dvec3 radial_up = camera_radius > 1e-12 ? window_center / camera_radius : terrain_basis[1];
			if(glm::dot(radial_up, terrain_basis[1]) < std::cos(glm::radians(3.0)))
			{
				target_basis = makeTerrainBasis(radial_up, terrain_basis);
			}
		}
		if(changed_planet)
		{
			resetWindow();
			sampled_planet_id = selected_planet->id;
		}
		const int planet_lod_level = planetLodLevel(planets.getPlanetSettings(selected_planet->settings_id));
		const int base_lod_level = glm::min(targetLodBaseLevel(selected_height), planet_lod_level);
		const int local_lod_count = glm::min(planet_lod_slot, planet_lod_level - base_lod_level);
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
			else if(!matches || lod_windows[planet_lod_slot].density_state == 0)
			{
				scheduleLodGeneration(*selected_planet, planet_lod_slot, planet_lod_level, glm::dvec3(0.0), glm::dmat3(1.0));
			}
		}

		const bool active_set_matches = sampled_lod_base_level == base_lod_level
			&& sampled_terrain_revision == selected_planet->terrain_revision
			&& sameTerrainBasis(terrain_basis, target_basis);
		bool all_lods_ready = true;
		bool lod_has_staged_samples[active_lod_count] = {};
		for(int index = 0; index < local_lod_count; ++index)
		{
			const LodWindow& lod = lod_windows[index];
			const double step = lodStep(base_lod_level + index);
			const glm::dvec3 offset = glm::abs(glm::transpose(target_basis) * (window_center - lod.center));
			const bool keep_active_center = active_set_matches && lod.density_state != 0
				&& !glm::any(glm::greaterThan(offset, glm::dvec3(movement_threshold * step)));
			const glm::dvec3 center = keep_active_center
				? lod.center : target_basis * (glm::round(glm::transpose(target_basis) * window_center / step) * step);
			const bool active_window_is_current = keep_active_center;
			LodGenerationJob& job = lod_generation_jobs[index];
			const bool job_matches_target = job.planet_id == selected_planet->id
				&& job.terrain_revision == selected_planet->terrain_revision
				&& job.lod_level == base_lod_level + index && sameTerrainBasis(job.terrain_basis, target_basis)
				&& glm::all(glm::equal(job.center, center));
			const bool staged_samples_ready = !job.is_active && job_matches_target
				&& job.density.size() == lod_sample_count && job.fluid_density.size() == lod_sample_count
				&& job.materials.size() == lod_sample_count;
			if(active_window_is_current)
			{
				if(!job.is_active && job.planet_id != 0 && !job_matches_target)
				{
					job.planet_id = 0;
					job.density.clear();
					job.fluid_density.clear();
					job.materials.clear();
					job.gradient.clear();
				}
				continue;
			}
			if(staged_samples_ready)
			{
				lod_has_staged_samples[index] = true;
				continue;
			}
			all_lods_ready = false;
			if(job.is_active)
			{
				continue;
			}
			job.planet_id = 0;
			job.density.clear();
			job.fluid_density.clear();
			job.materials.clear();
			job.gradient.clear();
			scheduleLodGeneration(*selected_planet, index, base_lod_level + index, center, target_basis);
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
	}

	void ScalarFieldPlanetRenderSystem::publishLodSamples(int index)
	{
		LodGenerationJob& job = lod_generation_jobs[index];
		LodWindow& lod = lod_windows[index];
		const glm::ivec3 first(0);
		const glm::ivec3 last(cells_per_lod);
		uploadLodSamples(local_density_texture, local_fluid_density_texture, local_material_texture,
			local_gradient_texture, index, first, last, job.density, job.fluid_density, job.materials,
			job.gradient, first, last);
		lod.density = static_cast<DynamicArray<uint16>&&>(job.density);
		lod.fluid_density = static_cast<DynamicArray<uint16>&&>(job.fluid_density);
		lod.materials = static_cast<DynamicArray<uint8>&&>(job.materials);
		lod.center = job.center;
		lod.density_state = job.density_state;
		job.gradient.clear();
	}
}

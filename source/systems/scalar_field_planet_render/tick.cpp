#include "internal.h"
#include <limits>

#include <danikk_engine/profiler.h>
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
		if(changed_planet)
		{
			resetWindow();
			sampled_planet_id = selected_planet->id;
			terrain_basis = makeTerrainBasis(window_center, glm::dmat3(1.0));
		}
		else
		{
			const double camera_radius = glm::length(window_center);
			const glm::dvec3 radial_up = camera_radius > 1e-12 ? window_center / camera_radius : terrain_basis[1];
			if(glm::dot(radial_up, terrain_basis[1]) < std::cos(glm::radians(3.0)))
			{
				terrain_basis = makeTerrainBasis(radial_up, terrain_basis);
				for(int index = 0; index < active_lod_count; ++index)
				{
					lod_windows[index].density_state = 0;
				}
			}
		}
		const int base_lod_level = targetLodBaseLevel(selected_height);
		constexpr int lod_count = active_lod_count;
		const bool lod_base_changed = base_lod_level != sampled_lod_base_level;
		if(lod_base_changed)
		{
			for(int index = 0; index < lod_count; ++index)
			{
				lod_windows[index].density_state = 0;
			}
			sampled_lod_base_level = base_lod_level;
		}
		pollLodGenerationJobs(*selected_planet);
		bool all_lods_current = true;
		for(int index = 0; index < lod_count; ++index)
		{
			const LodWindow& lod = lod_windows[index];
			const double step = lodStep(base_lod_level + index);
			const glm::dvec3 offset = glm::abs(glm::transpose(terrain_basis) * (window_center - lod.center));
			const bool needs_center = lod.density_state == 0 || glm::any(glm::greaterThan(offset, glm::dvec3(movement_threshold * step)));
			const glm::dvec3 center = needs_center
				? terrain_basis * (glm::round(glm::transpose(terrain_basis) * window_center / step) * step) : lod.center;
			LodGenerationJob& job = lod_generation_jobs[index];
			const bool has_current_data = !job.is_active && job.planet_id == selected_planet->id
				&& job.terrain_revision == selected_planet->terrain_revision
				&& job.base_lod_level == base_lod_level && sameTerrainBasis(job.terrain_basis, terrain_basis)
				&& glm::all(glm::equal(job.center, center));
			if(!has_current_data)
			{
				scheduleLodGeneration(*selected_planet, index, base_lod_level, center);
				all_lods_current = false;
			}
		}
		if(all_lods_current)
		{
			sampled_terrain_revision = selected_planet->terrain_revision;
			pending_dirty_regions.clear();
		}
	}
}

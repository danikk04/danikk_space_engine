#include <algorithm>
#include <cmath>

#include <danikk_engine/danikk_engine.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	bool MeshOctreePlanetRenderSystem::isPlanetRenderRelevant(const PlanetData& planet,
		double& surface_height) const
	{
		const CameraSystem& camera = world.getCameraSystem();
		const glm::dvec3 camera_position = camera.getWorldPosition();
		const glm::dvec3 camera_front(camera.getFront());
		const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet.settings_id);
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet.world_body_id);
		const glm::dvec3 local_camera_position = glm::conjugate(body.rotation)
			* (camera_position - body.position);
		surface_height = world.getPlanetSystem().getPlanetHeightAboveSurface(
			planet.id, local_camera_position);
		const double nearby_activation_distance = planet_settings.atmosphere_height
			+ camera.far_clip_distance;
		if(std::abs(surface_height) <= nearby_activation_distance)
		{
			return true;
		}

		const glm::dvec3 to_planet = body.position - camera_position;
		const double center_distance = glm::length(to_planet);
		if(center_distance <= planet_settings.radius)
		{
			return true;
		}
		const double angular_radius = std::asin(glm::clamp(
			planet_settings.radius / center_distance, 0.0, 1.0));
		if(angular_radius * 2.0 < 0.01)
		{
			return false;
		}

		const glm::dvec3 direction = to_planet / center_distance;
		const double camera_front_length = glm::length(camera_front);
		if(camera_front_length <= 1e-9)
		{
			return false;
		}
		const glm::dvec3 normalized_front = camera_front / camera_front_length;
		const double center_angle = std::acos(glm::clamp(
			glm::dot(direction, normalized_front), -1.0, 1.0));
		const double aspect = glm::max(static_cast<double>(screen_ratio_gz), 0.1);
		const double half_diagonal_fov = std::atan(
			std::tan(glm::radians(camera.vertical_fov_degrees) * 0.5)
			* std::sqrt(1.0 + aspect * aspect));
		return center_angle <= half_diagonal_fov + angular_radius;
	}

	PlanetRenderData& MeshOctreePlanetRenderSystem::ensurePlanetRenderData(const PlanetData& planet)
	{
		PlanetRenderData* existing = findPlanetRenderData(planet.id);
		if(existing != nullptr)
		{
			return *existing;
		}
		const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet.settings_id);
		const uint64 runtime_generation_id = next_runtime_generation_id++;
		if(next_runtime_generation_id == 0)
		{
			next_runtime_generation_id = 1;
		}
		PlanetRenderData* render_data = planet_render_data.emplace(planet.id, planet, planet_settings, runtime_generation_id);
		if(render_data == nullptr)
		{
			danikk_engine::formatFatalError("Cannot allocate PlanetRenderData for ID %", planet.id);
		}
		return *render_data;
	}

	void MeshOctreePlanetRenderSystem::tickPlanetRender(const PlanetData& planet,
		PlanetRenderData& render_data, bool relevant)
	{
		const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet.settings_id);
		if(relevant)
		{
			const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet.world_body_id);
			const glm::dvec3 camera_position = glm::conjugate(body.rotation)
				* (world.getCameraSystem().getWorldPosition() - body.position);
			render_data.planet_camera_position = camera_position;
			const double camera_distance = glm::length(camera_position);
			render_data.camera_terrain_position = camera_position;
			if(camera_distance > 1e-9)
			{
				const double terrain_radius = camera_distance - render_data.planet_camera_height;
				render_data.camera_terrain_position = camera_position * (terrain_radius / camera_distance);
			}
			render_data.terrain_tree.updateRenderWindow(camera_position, render_data.planet_camera_height,
				planet_settings, render_data.render_window_minimum, render_data.render_window_maximum);
		}
		render_data.terrain_streaming_active = relevant;
		processTerrainNodes(render_data, planet, planet_settings, relevant);
	}

	void MeshOctreePlanetRenderSystem::tick()
	{
		world.getCameraSystem().validateBinding();
		terrain_mesh_generation_candidate_count = 0;
		const danikk_framework::SparsePool64<PlanetData>& planets = world.getPlanetSystem().getPlanets();
		for(const PlanetData& planet : planets)
		{
			double surface_height = 0.0;
			const bool relevant = isPlanetRenderRelevant(planet, surface_height);
			PlanetRenderData* render_data = findPlanetRenderData(planet.id);
			if(relevant && render_data == nullptr)
			{
				render_data = &ensurePlanetRenderData(planet);
			}
			if(render_data != nullptr)
			{
				render_data->planet_camera_height = surface_height;
				updateTargetDepths(*render_data);
				tickPlanetRender(planet, *render_data, relevant);
			}
		}
	}
}

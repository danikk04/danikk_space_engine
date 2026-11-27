#include <algorithm>
#include <cmath>

#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/system/system.h>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	PlanetRenderData* PlanetRenderSystem::findPlanetRenderData(PlanetId planet_id)
	{
		return planet_render_data.get(planet_id);
	}

	const PlanetRenderData* PlanetRenderSystem::findPlanetRenderData(PlanetId planet_id) const
	{
		return planet_render_data.get(planet_id);
	}

	bool PlanetRenderSystem::isPlanetRenderRelevant(const PlanetData& planet,
		const glm::dvec3& camera_position, const glm::dvec3& camera_front,
		double vertical_fov_degrees, double& surface_height) const
	{
		const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet.settings_id);
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet.world_body_id);
		const glm::dvec3 local_camera_position = glm::conjugate(body.rotation)
			* (camera_position - body.position);
		surface_height = world.getPlanetSystem().getPlanetHeightAboveSurface(
			planet.id, local_camera_position);
		const double nearby_activation_distance = planet_settings.atmosphere_height
			+ world.getCameraSystem().far_clip_distance;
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
			std::tan(glm::radians(vertical_fov_degrees) * 0.5)
			* std::sqrt(1.0 + aspect * aspect));
		return center_angle <= half_diagonal_fov + angular_radius;
	}

	PlanetRenderData& PlanetRenderSystem::ensurePlanetRenderData(const PlanetData& planet)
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

	void PlanetRenderSystem::updatePlanet(const PlanetData& planet,
		PlanetRenderData& render_data, double surface_height)
	{
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet.world_body_id);
		const glm::dvec3 camera_position = glm::conjugate(body.rotation)
			* (world.getCameraSystem().getWorldPosition() - body.position);
		const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet.settings_id);
		render_data.updateTerrainStreaming(planet, camera_position, surface_height,
			planet_settings, world.getTelemetrySystem().mesh_generation_telemetry);
	}

	void PlanetRenderSystem::update()
	{
		DSE_WATCH();
		const CameraSystem& camera = world.getCameraSystem();
		if(camera.isActive())
		{
			const glm::dvec3 camera_position = camera.getWorldPosition();
			const glm::dvec3 camera_front(camera.getFront());
			const danikk_framework::SparsePool64<PlanetData>& planets = world.getPlanetSystem().getPlanets();
			for(const PlanetData& planet : planets)
			{
				double surface_height = 0.0;
				const bool relevant = isPlanetRenderRelevant(planet, camera_position,
					camera_front, camera.vertical_fov_degrees, surface_height);
				PlanetRenderData* render_data = findPlanetRenderData(planet.id);
				if(relevant)
				{
					if(render_data == nullptr)
					{
						render_data = &ensurePlanetRenderData(planet);
					}
					updatePlanet(planet, *render_data, surface_height);
				}
				else if(render_data != nullptr)
				{
					const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet.settings_id);
					render_data->maintainTerrainCache(planet, planet_settings,
						world.getTelemetrySystem().mesh_generation_telemetry);
				}
			}
		}
		else
		{
			for(PlanetRenderData& render_data : planet_render_data)
			{
				const PlanetData* planet = world.getPlanetSystem().findPlanet(render_data.planet_id);
				if(planet == nullptr)
				{
					continue;
				}
				const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet->settings_id);
				render_data.maintainTerrainCache(*planet, planet_settings,
					world.getTelemetrySystem().mesh_generation_telemetry);
			}
		}
	}

	void PlanetRenderSystem::removePlanetRenderData(PlanetId planet_id,
		MeshDeletionReason reason)
	{
		PlanetRenderData* data = planet_render_data.get(planet_id);
		if(data == nullptr)
		{
			return;
		}
		world.getMeshGenerationSystem().cancelPlanetJobs(planet_id);
		data->destroyTerrainTree(world.getTelemetrySystem().mesh_generation_telemetry, reason);
		planet_render_data.erase(planet_id);
	}

	void PlanetRenderSystem::destroyPlanet(PlanetId planet_id)
	{
		removePlanetRenderData(planet_id, MeshDeletionReason::planet_removed);
	}

	void PlanetRenderSystem::markTerrainDirty(PlanetId planet_id,
		const PlanetTerrainDirtyRegion& region)
	{
		PlanetRenderData* data = findPlanetRenderData(planet_id);
		if(data != nullptr)
		{
			data->pending_terrain_dirty_regions.push(region);
		}
	}

	void PlanetRenderSystem::shutdown()
	{
		while(!planet_render_data.empty())
		{
			const PlanetId planet_id = planet_render_data.begin().id();
			removePlanetRenderData(planet_id, MeshDeletionReason::planet_system_shutdown);
		}
	}
}

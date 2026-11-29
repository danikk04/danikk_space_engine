#include <danikk_space_engine/scenario/base.h>
#include <danikk_space_engine/systems/world_body/system.h>

#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/controller/controller.h>

#include <cmath>

#include <danikk_space_engine/point.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/faction/faction.h>

namespace danikk_space_engine
{
	namespace
	{
		glm::dvec3 findSkyCameraPosition(const PlanetSystem& planets, PlanetId planet_id, double sea_radius)
		{
			constexpr double camera_altitude = 10.0;
			const glm::dvec3 north(0.0, 0.0, 1.0);
			const double north_surface = planets.getPlanetSurfaceRadius(planet_id, north, PlanetTerrainMode::heightmap_with_edits);
			if(north_surface >= sea_radius)
			{
				return north * (north_surface + camera_altitude);
			}
			constexpr int direction_count = 128;
			constexpr double golden_angle = 2.39996322972865332;
			for(int index = 0; index < direction_count; ++index)
			{
				const double z = 1.0 - 2.0 * (index + 0.5) / direction_count;
				const double xy = std::sqrt(1.0 - z * z);
				const double angle = index * golden_angle;
				const glm::dvec3 direction(xy * std::cos(angle), xy * std::sin(angle), z);
				const double surface = planets.getPlanetSurfaceRadius(planet_id, direction, PlanetTerrainMode::heightmap_with_edits);
				if(surface >= sea_radius + 1.0)
				{
					return direction * (surface + camera_altitude);
				}
			}
			return north * (sea_radius + camera_altitude);
		}

		/**
		 * @brief Finds a deterministic camera sample just below the surface in solid terrain.
		 * @param planet_id Planet whose persisted terrain edits are loaded for sampling.
		 * @param planet_settings Radius, seed, and protected core settings for the scalar field.
		 * @param camera_position Receives the first qualifying world-body-local position.
		 * @return True when a sample is found; false when the planet is too small or
		 *         all tested radial directions lack the required solid depth.
		 * Scans a bounded depth below the edited heightmap in ten fixed directions.
		 * Starting from each direction's actual surface avoids scanning from a
		 * planet-wide edit radius, while the depth limit prevents a cave opening from
		 * triggering millions of expensive density samples toward the core.
		 */
		bool findGroundCameraPosition(
			const World& world,
			PlanetId planet_id,
			const PlanetSettings& planet_settings,
			glm::dvec3& camera_position)
		{
			constexpr double surface_margin = planet_voxel_size * 2.0;
			constexpr double maximum_search_depth = 512.0;
			const double core_clearance = planet_settings.core_radius + surface_margin;
			if(planet_settings.radius <= core_clearance + planet_voxel_size) return false;
			const glm::dvec3 directions[] = {
				glm::dvec3(0.0, 0.0, 1.0), glm::dvec3(0.0, 0.0, -1.0),
				glm::dvec3(1.0, 0.0, 0.0), glm::dvec3(-1.0, 0.0, 0.0),
				glm::dvec3(0.0, 1.0, 0.0), glm::dvec3(0.0, -1.0, 0.0),
				glm::normalize(glm::dvec3(1.0, 1.0, 1.0)),
				glm::normalize(glm::dvec3(-1.0, 1.0, 1.0)),
				glm::normalize(glm::dvec3(1.0, -1.0, 1.0)),
				glm::normalize(glm::dvec3(1.0, 1.0, -1.0))};
			const double step = planet_voxel_size;
			const double required_solid_depth = glm::min(
				surface_margin,
				glm::max(step, (planet_settings.radius - core_clearance) * 0.25));
			const auto density_at = [&](const glm::dvec3& position)
			{
				return world.getPlanetSystem().getPlanetDensity(planet_id, position,
					PlanetTerrainMode::cave_field_with_edits);
			};

			for(const glm::dvec3& direction : directions)
			{
				double consecutive_solid_depth = 0.0;
				const double surface_radius = world.getPlanetSystem().getPlanetSurfaceRadius(
					planet_id, direction, PlanetTerrainMode::heightmap_with_edits);
				for(double depth = step; depth <= maximum_search_depth; depth += step)
				{
					const double distance = surface_radius - depth;
					if(distance < core_clearance) break;
					const glm::dvec3 sample_position = direction * distance;
					if(density_at(sample_position) <= 0.0)
					{
						consecutive_solid_depth = 0.0;
						continue;
					}
					consecutive_solid_depth += step;
					if(consecutive_solid_depth >= required_solid_depth)
					{
						camera_position = sample_position;
						return true;
					}
				}
			}
			return false;
		}
	}

	/**
	 * @brief Clears the world data and builds Earth with its camera and local controller.
	 * @param world World whose resource pools are initialized.
	 * Creates the configured Earth body and PlanetSystem record, then binds the camera
	 * directly to a body-local position. The camera's requested spawn mode comes
	 * from Settings; a failed underground search warns and uses the sky spawn.
	 */
	void startBaseScenario(World& world)
	{
		world.getWorldBodySystem().destroyAllWorldBodies();
		world.getPointData().clear();
		world.getWorldBodySystem().clear();
		world.getFactionSystem().create(faction_definition_ids::celestial_body);
		world.getFactionSystem().create(faction_definition_ids::player);
		world.getFactionSystem().create(faction_definition_ids::pirates);
		world.getFactionSystem().setRelation(base_faction_ids::player, base_faction_ids::pirates,
			{FactionRelationType::hostile, 0.0f});

		const WorldBodyId planet_frame_id = world.getWorldBodySystem().createWorldBody();
		world.getWorldBodySystem().getWorldBody(planet_frame_id).faction_id = base_faction_ids::celestial_body;
		const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet_settings_ids::earth);
		PlanetData& planet = world.getPlanetSystem().createPlanet(
			planet_settings_ids::earth, planet_frame_id);
		glm::dvec3 camera_body_local_position = findSkyCameraPosition(world.getPlanetSystem(), planet.id, planet_settings.radius);
		if(settings.default_camera_position == DefaultCameraPosition::ground
			&& !findGroundCameraPosition(world, planet.id, planet_settings, camera_body_local_position))
		{
			danikk_framework::formatLogWarning(
				"Unable to find solid underground camera position; spawning above the planet");
		}
		world.getCameraSystem().bind(planet_frame_id, camera_body_local_position);
		world.getCameraSystem().rotation.y = -pi_half;
		world.getControllerSystem().reset();
	}
}

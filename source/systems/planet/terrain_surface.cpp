#include <cmath>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	namespace
	{
		bool includesEdits(PlanetTerrainMode mode)
		{
			return mode == PlanetTerrainMode::heightmap_with_edits
				|| mode == PlanetTerrainMode::cave_field_with_edits;
		}
		double samplePlanetSurfaceRadius(const glm::dvec3& direction, const EarthTerrainGenerator& generator,
			double radius, const PlanetTerrainEdits& edits, double minimum_wavelength, PlanetTerrainMode mode)
		{
			double surface_radius = radius + generator.sampleSurfaceHeight(direction, minimum_wavelength);
			if(includesEdits(mode))
			{
				const double maximum_distance = edits.nodes.isOccupied(edits.root_index)
					? glm::length(edits.root_center)
						+ edits.root_half_extent * 1.7320508075688772
					: radius * 2.0;
				for(PlanetTerrainEditId edit_id : edits.iterateRay(glm::dvec3(0.0), direction, maximum_distance))
				{
					surface_radius = (*edits.pool)[edit_id].applyToSurfaceRadius(direction, surface_radius);
				}
			}
			return surface_radius;
		}
	}
	double PlanetSystem::getPlanetSurfaceRadius(PlanetId planet_id,
		const glm::dvec3& direction, PlanetTerrainMode mode, double minimum_wavelength) const
	{
		const double direction_length = glm::length(direction);
		if(direction_length <= 1e-12) return 0.0;
		const PlanetData& planet = getPlanet(planet_id);
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		return samplePlanetSurfaceRadius(direction / direction_length, planet.terrain_generator,
			settings.radius, planet.terrain_edits, minimum_wavelength, mode);
	}

	double PlanetSystem::getPlanetHeightAboveSurface(PlanetId planet_id, const glm::dvec3& position) const
	{
		const PlanetData& planet = getPlanet(planet_id);
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		const double distance_from_center = glm::length(position);
		if(distance_from_center <= 1e-9) return -settings.radius;
		const glm::dvec3 direction = position / distance_from_center;
		return distance_from_center - samplePlanetSurfaceRadius(
			direction, planet.terrain_generator, settings.radius,
			planet.terrain_edits, 0.0,
			PlanetTerrainMode::heightmap_with_edits);
	}
}

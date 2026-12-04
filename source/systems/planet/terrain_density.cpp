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
	}
	double PlanetSystem::getPlanetDensity(
		PlanetId planet_id, const glm::dvec3& position, PlanetTerrainMode mode, double sample_step) const
	{
		return sampleDensity(getPlanet(planet_id), position, mode, sample_step);
	}

	double PlanetSystem::sampleDensity(const PlanetData& planet,
		const glm::dvec3& position, PlanetTerrainMode mode, double sample_step, double* surface_density)
	{
		double density = planet.terrain_generator.sampleDensity(position, sample_step);
		if(surface_density != nullptr)
		{
			*surface_density = density;
		}
		if(includesEdits(mode))
		{
			for(PlanetTerrainEditId edit_id : planet.terrain_edits.iteratePoint(position))
			{
				density = planet.terrain_edits.records[edit_id].applyToScalarField(position, density);
			}
		}
		return density;
	}

}

#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	struct PlanetSettings;

	/** @brief Procedurally samples the current Earth-like base terrain without applying edits. */
	class EarthTerrainGenerator
	{
		PlanetSettingsId settings_id;

	public:
		/** @brief Creates an Earth-like terrain generator that reads configuration by settings index. */
		explicit EarthTerrainGenerator(PlanetSettingsId settings_id) : settings_id(settings_id) {}

		/** @brief Samples signed density of the unedited terrain and planetary core. */
		double sampleDensity(const glm::dvec3& position, double sample_step = 0.0) const;
		/** @brief Samples the unedited surface height along a normalized radial direction. */
		double sampleSurfaceHeight(const glm::dvec3& direction,
			double minimum_wavelength = 0.0, double sample_step = 0.0) const;
		/** @brief Samples the dominant unedited surface material at a point. */
		MaterialId sampleMaterial(const glm::dvec3& position) const;
		/** @brief Reports whether this surface location should omit grass and soil. */
		bool isHighAltitudeRock(const glm::dvec3& direction, double surface_height) const;
		/** @brief Samples large-scale continentality along a normalized radial direction. */
		double sampleContinentality(const glm::dvec3& direction) const;
	};
}

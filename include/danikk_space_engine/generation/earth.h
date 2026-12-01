#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	inline constexpr double earth_terrain_reference_radius = 6371000.0;

	/** @brief Procedurally samples the current Earth-like base terrain without applying edits. */
	class EarthTerrainGenerator
	{
		uint64 noise_seed = 0;

	public:
		/** @brief Creates a deterministic Earth-like terrain generator with the given seed. */
		explicit EarthTerrainGenerator(uint64 noise_seed = 0) : noise_seed(noise_seed) {}

		/** @brief Returns the seed used by all terrain noise samples. */
		uint64 getNoiseSeed() const { return noise_seed; }

		/** @brief Samples signed density of the unedited terrain and planetary core. */
		double sampleDensity(const glm::dvec3& position, double radius, double core_radius, double sample_step = 0.0) const;
		/** @brief Samples the unedited surface height along a normalized radial direction. */
		double sampleSurfaceHeight(const glm::dvec3& direction, double radius,
			double minimum_wavelength = 0.0, double sample_step = 0.0) const;
		/** @brief Samples the dominant unedited surface material at a point. */
		MaterialId sampleMaterial(const glm::dvec3& position, double radius) const;
		/** @brief Samples large-scale continentality along a normalized radial direction. */
		double sampleContinentality(const glm::dvec3& direction) const;
	};
}

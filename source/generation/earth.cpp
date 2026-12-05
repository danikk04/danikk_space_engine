#include <cmath>

#include <danikk_space_engine/generation/earth.h>
#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/math/noise.h>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	namespace
	{
		glm::dvec3 planetNoiseSeedOffset(uint64 seed)
		{
			const uint32 first = static_cast<uint32>(seed) * 0x9E3779B9u;
			const uint32 second = static_cast<uint32>(seed >> 32) * 0x85EBCA6Bu;
			const uint32 third = (first ^ second) * 0xC2B2AE35u;
			return glm::dvec3(first % 10000u, second % 10000u, third % 10000u) * 0.01;
		}

		struct PlanetTerrainNoiseLayer
		{
			double frequency;
			double amplitude;
			uint64 seed_offset;
		};

		double sampleTerrainNoise(const glm::dvec3& normalized_position, uint64 seed, double wavelength)
		{
			return math::simplexNoise3D(normalized_position / wavelength + planetNoiseSeedOffset(seed));
		}

		double terrainLayerWeight(double wavelength, double minimum_wavelength, double sample_step)
		{
			if(wavelength < minimum_wavelength)
			{
				return 0.0;
			}
			return sample_step > 0.0 ? glm::smoothstep(2.0 * sample_step, 8.0 * sample_step, wavelength) : 1.0;
		}

		double sampleTerrainRidge(const glm::dvec3& position, uint64 seed, double wavelength, double weight)
		{
			if(weight == 0.0)
			{
				return 0.0;
			}
			const double ridge = 1.0 - glm::clamp(std::abs(sampleTerrainNoise(position, seed, wavelength)), 0.0, 1.0);
			return ridge * ridge * weight;
		}

		double coastalRamp(double continentality)
		{
			const double t = glm::clamp(continentality / 0.005, 0.0, 1.0);
			return t * (1.0 + t * (1.0 - t));
		}
	}

	double EarthTerrainGenerator::sampleContinentality(const glm::dvec3& direction) const
	{
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(settings_id);
		constexpr double sea_threshold = 0.2166;
		const glm::dvec3 position = direction * settings.terrain_noise_reference_radius;
		const double continents = sampleTerrainNoise(position, settings.noise_seed ^ settings.earth_noise_salts.continents, 6000000.0);
		const double regions = sampleTerrainNoise(position, settings.noise_seed ^ settings.earth_noise_salts.continental_regions, 2000000.0);
		const double coastline = sampleTerrainNoise(position, settings.noise_seed ^ settings.earth_noise_salts.coastline, 600000.0);
		return continents + regions * 0.35 + coastline * 0.125 - sea_threshold;
	}

	double EarthTerrainGenerator::sampleSurfaceHeight(const glm::dvec3& direction,
		double minimum_wavelength, double sample_step) const
	{
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(settings_id);
		const glm::dvec3 position = direction * settings.terrain_noise_reference_radius;
		const double scale = settings.radius / settings.terrain_noise_reference_radius;
		const double continentality = sampleContinentality(direction);
		if(continentality <= 0.0)
		{
			const double shelf = glm::smoothstep(-0.36, -0.045, continentality);
			const double seabed = glm::mix(-4700.0, -180.0, shelf);
			return seabed * coastalRamp(-continentality) * scale;
		}

		const double inland = glm::smoothstep(0.0, 0.10, continentality);
		double height = 180.0 * coastalRamp(continentality) + 1000.0 * glm::smoothstep(0.0, 0.8, continentality);
		const double mountain_mask = glm::smoothstep(0.02, 0.14, continentality)
			* glm::smoothstep(0.02, 0.6, sampleTerrainNoise(position,
				settings.noise_seed ^ settings.earth_noise_salts.mountain_mask, 1200000.0));
		if(mountain_mask > 0.0)
		{
			const double ridge_weight = terrainLayerWeight(125000.0 * scale, minimum_wavelength, sample_step);
			const double detail_weight = terrainLayerWeight(12500.0 * scale, minimum_wavelength, sample_step);
			const double ridges = sampleTerrainRidge(position,
				settings.noise_seed ^ settings.earth_noise_salts.mountain_ridges, 125000.0, ridge_weight);
			const double foothills = sampleTerrainRidge(position,
				settings.noise_seed ^ settings.earth_noise_salts.mountain_foothills, 12500.0, detail_weight);
			height += mountain_mask * (4800.0 * ridges + 1000.0 * foothills);
		}
		const PlanetTerrainNoiseLayer planet_terrain_noise_layers[] = {
			{1.0 / 1250.0, 60.0, settings.earth_noise_salts.surface_detail_coarse},
			{1.0 / 125.0, 5.0, settings.earth_noise_salts.surface_detail_medium},
			{1.0 / 30.0, 1.5, settings.earth_noise_salts.surface_detail_fine}};
		for(const PlanetTerrainNoiseLayer& layer : planet_terrain_noise_layers)
		{
			const double wavelength = 1.0 / layer.frequency;
			const double weight = terrainLayerWeight(wavelength * scale, minimum_wavelength, sample_step);
			if(weight > 0.0)
			{
				const double roughness = glm::mix(0.55, 1.0, mountain_mask);
				height += sampleTerrainNoise(position, settings.noise_seed ^ layer.seed_offset, wavelength)
					* layer.amplitude * weight * inland * roughness;
			}
		}
		return glm::max(0.0, height) * scale;
	}

	double EarthTerrainGenerator::sampleDensity(const glm::dvec3& position, double sample_step) const
	{
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(settings_id);
		const double distance_from_center = glm::length(position);
		const glm::dvec3 direction = distance_from_center > 0.0
			? position / distance_from_center : glm::dvec3(0.0, 0.0, 1.0);
		return settings.radius + sampleSurfaceHeight(direction, 0.0, sample_step) - distance_from_center;
	}

	MaterialId EarthTerrainGenerator::sampleMaterial(const glm::dvec3& position) const
	{
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(settings_id);
		constexpr double grass_layer_depth = 1.0;
		constexpr double dirt_layer_depth = 5.0;
		const double distance_from_center = glm::length(position);
		MaterialId material_id = default_materials::stone;
		if(distance_from_center >= 0.000001)
		{
			const glm::dvec3 direction = position / distance_from_center;
			const double surface_height = sampleSurfaceHeight(direction);
			const double surface_depth = settings.radius + surface_height - distance_from_center;
			if(!isHighAltitudeRock(direction, surface_height))
			{
				if(surface_depth <= grass_layer_depth && surface_height >= 0.0)
				{
					material_id = default_materials::grass;
				}
				else if(surface_depth <= dirt_layer_depth)
				{
					material_id = default_materials::dirt;
				}
			}
		}
		return material_id;
	}

	bool EarthTerrainGenerator::isHighAltitudeRock(const glm::dvec3& direction, double surface_height) const
	{
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(settings_id);
		constexpr double high_altitude_rock_reference_height = 2500.0;
		constexpr double high_altitude_rock_threshold_amplitude = 200.0;
		constexpr double high_altitude_rock_noise_wavelength = 50000.0;
		const glm::dvec3 noise_position = direction * settings.terrain_noise_reference_radius;
		const double rock_threshold = high_altitude_rock_reference_height
			+ high_altitude_rock_threshold_amplitude * sampleTerrainNoise(noise_position,
				settings.noise_seed ^ settings.earth_noise_salts.high_altitude_rock,
				high_altitude_rock_noise_wavelength);
		return surface_height >= rock_threshold;
	}
}

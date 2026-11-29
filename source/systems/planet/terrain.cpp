#include <algorithm>
#include <cmath>
#include <limits>

#include <danikk_space_engine/config.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/math/noise.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/world.h>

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

		constexpr PlanetTerrainNoiseLayer planet_terrain_noise_layers[] = {
			{1.0 / 10000000.0, 6000.0, 0x243F6A8885A308D3ull},
			{1.0 / 1250000.0, 2750.0, 0x13198A2E03707344ull},
			{1.0 / 125000.0, 1000.0, 0xA4093822299F31D0ull},
			{1.0 / 12500.0, 300.0, 0x082EFA98EC4E6C89ull},
			{1.0 / 1250.0, 60.0, 0x452821E638D01377ull},
			{1.0 / 125.0, 8.5, 0xBE5466CF34E90C6Cull},
			{1.0 / 30.0, 3.0, 0x3F84D5B5B5470917ull}};

		bool includesEdits(PlanetTerrainMode mode)
		{
			return mode == PlanetTerrainMode::heightmap_with_edits
				|| mode == PlanetTerrainMode::cave_field_with_edits;
		}

		double samplePlanetTerrainHeight(const glm::dvec3& position, uint64 noise_seed,
			double planet_radius,
			double minimum_wavelength = 0.0)
		{
			const double terrain_height_scale = planet_radius / default_planet_radius;
			double height = 0.0;
			for(const PlanetTerrainNoiseLayer& layer : planet_terrain_noise_layers)
			{
				if(minimum_wavelength > 0.0 && 1.0 / layer.frequency < minimum_wavelength) continue;
				const glm::dvec3 noise_position = position * layer.frequency
					+ planetNoiseSeedOffset(noise_seed ^ layer.seed_offset);
				height += math::simplexNoise3D(noise_position) * layer.amplitude * terrain_height_scale;
			}
			return height;
		}

		double samplePlanetSurfaceRadius(const glm::dvec3& direction, double radius, uint64 noise_seed,
			const PlanetTerrainEdits& edits,
			double minimum_wavelength, PlanetTerrainMode mode)
		{
			double surface_radius = radius;
			constexpr double surface_radius_tolerance = 0.001;
			constexpr uint32 maximum_surface_radius_iterations = 64;
			uint32 iteration = 0;
			while(iteration++ < maximum_surface_radius_iterations)
			{
				const double next_surface_radius = radius + samplePlanetTerrainHeight(
					direction * surface_radius, noise_seed, radius, minimum_wavelength);
				const double radius_change = std::abs(next_surface_radius - surface_radius);
				surface_radius = next_surface_radius;
				if(radius_change <= surface_radius_tolerance) break;
			}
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

		double samplePlanetCoreDensity(const glm::dvec3& position, double distance_from_center,
			uint64 noise_seed, double core_radius, double core_surface_roughness)
		{
			const double surface_noise = math::fractalNoise3D(
				position * 0.25 + planetNoiseSeedOffset(noise_seed ^ 0x6C8E9CF570932BD5ull), 3, 0.5);
			return core_radius + core_surface_roughness * (surface_noise + 1.0) - distance_from_center;
		}

		double samplePlanetDensity(const glm::dvec3& position, double radius, uint64 noise_seed,
			const PlanetTerrainEdits& edits,
			double core_radius, PlanetTerrainMode mode)
		{
			const double distance_from_center = glm::length(position);
			double density = radius + samplePlanetTerrainHeight(position, noise_seed, radius) - distance_from_center;
			// Cave-field modes remain unchanged, but cave noise is temporarily excluded from sampling.

			if(includesEdits(mode))
			{
				for(PlanetTerrainEditId edit_id : edits.iteratePoint(position))
				{
					density = (*edits.pool)[edit_id].applyToScalarField(position, density);
				}
			}
			const double core_surface_roughness = 0.75 * radius / default_planet_radius;
			// The normalized core noise is in [-1, 1]. Leave room for floating-point rounding.
			const double maximum_core_density = core_radius + 3.0 * std::abs(core_surface_roughness) - distance_from_center;
			if(density >= maximum_core_density)
			{
				return density;
			}
			return std::max(density, samplePlanetCoreDensity(position, distance_from_center, noise_seed, core_radius, core_surface_roughness));
		}

		MaterialId sampleBasePlanetMaterial(const glm::dvec3& position, const PlanetSettings& settings, const PlanetTerrainEdits& edits)
		{
			// Density decides where geometry exists; material lookup still needs a surface layer
			// when a coarse triangle's representative sample lands slightly inside its empty side.
			constexpr double grass_layer_depth = 1.0;
			constexpr double dirt_layer_depth = 5.0;
			const double distance_from_center = glm::length(position);
			MaterialId material_id = default_materials::stone;
			if(distance_from_center >= 0.000001)
			{
				const glm::dvec3 direction = position / distance_from_center;
				const double surface_depth = samplePlanetSurfaceRadius(direction, settings.radius, settings.noise_seed,
					edits, 0.0, PlanetTerrainMode::heightmap) - distance_from_center;
				if(surface_depth <= grass_layer_depth) material_id = default_materials::grass;
				else if(surface_depth <= dirt_layer_depth) material_id = default_materials::dirt;
			}
			return material_id;
		}

		void applyChunkMaterialEdits(const PlanetTerrainEdits& edits, const glm::dvec3& first_position,
			const glm::ivec3& sample_counts, double step, std::span<const uint8> sample_mask, DynamicArray<MaterialId>& materials)
		{
			const glm::dvec3 last_sample(sample_counts - glm::ivec3(1));
			const auto candidates = edits.collectIntersectingEdits(first_position, first_position + last_sample * step);
			const size_t row = static_cast<size_t>(sample_counts.x);
			const size_t plane = row * sample_counts.y;
			// The last applicable fill wins. Visit it first so earlier edits cannot overwrite it.
			for(size_t candidate = candidates.size(); candidate > 0; --candidate)
			{
				const PlanetTerrainEdit& edit = (*edits.pool)[candidates[candidate - 1].edit_id];
				if(!edit.hasMaterialOverride())
				{
					continue;
				}
				const glm::dvec3 center = edit.getCenter() - first_position;
				const glm::dvec3 radius(edit.getRadius());
				const glm::ivec3 first(glm::clamp(glm::floor((center - radius) / step), glm::dvec3(0.0), last_sample));
				const glm::ivec3 last(glm::clamp(glm::ceil((center + radius) / step), glm::dvec3(0.0), last_sample));
				for(int z = first.z; z <= last.z; ++z)
				{
					for(int y = first.y; y <= last.y; ++y)
					{
						for(int x = first.x; x <= last.x; ++x)
						{
							const size_t index = z * plane + y * row + x;
							if(materials[index] != default_materials::void_material || (!sample_mask.empty() && sample_mask[index] == 0))
							{
								continue;
							}
							const glm::dvec3 position = first_position + glm::dvec3(x, y, z) * step;
							const glm::dvec3 delta = position - edit.getCenter();
							if(glm::dot(delta, delta) <= edit.getRadius() * edit.getRadius())
							{
								materials[index] = edit.applyToMaterial(position, default_materials::void_material);
							}
						}
					}
				}
			}
		}
	}

	double PlanetSystem::getPlanetDensity(
		PlanetId planet_id, const glm::dvec3& position, PlanetTerrainMode mode) const
	{
		const PlanetData& planet = getPlanet(planet_id);
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		return samplePlanetDensity(position, settings.radius, settings.noise_seed,
			planet.terrain_edits, settings.core_radius, mode);
	}

	MaterialId PlanetSystem::getPlanetMaterial(
		PlanetId planet_id, const glm::dvec3& position, PlanetTerrainMode mode) const
	{
		const PlanetData& planet = getPlanet(planet_id);
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		MaterialId material = sampleBasePlanetMaterial(position, settings, planet.terrain_edits);
		if(includesEdits(mode))
		{
			for(PlanetTerrainEditId edit_id : planet.terrain_edits.iteratePoint(position))
			{
				material = (*planet.terrain_edits.pool)[edit_id].applyToMaterial(position, material);
			}
		}
		return material;
	}

	DynamicArray<MaterialId> PlanetSystem::getPlanetMaterialChunk(PlanetId planet_id, const glm::dvec3& first_position,
		const glm::ivec3& sample_counts, double step, PlanetTerrainMode mode,
		std::span<const uint8> sample_mask, std::span<const uint8> exterior_mask) const
	{
		if(!std::isfinite(step) || step <= 0.0 || glm::any(glm::lessThanEqual(sample_counts, glm::ivec3(0))))
		{
			return {};
		}
		constexpr size_t maximum_sample_count = std::numeric_limits<size_t>::max() / sizeof(MaterialId);
		const size_t row = sample_counts.x;
		if(row > maximum_sample_count / sample_counts.y / sample_counts.z)
		{
			return {};
		}
		const size_t count = row * sample_counts.y * sample_counts.z;
		if((!sample_mask.empty() && sample_mask.size() != count) || (!exterior_mask.empty() && exterior_mask.size() != count))
		{
			return {};
		}
		const PlanetData& planet = getPlanet(planet_id);
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		DynamicArray<MaterialId> materials(count, default_materials::void_material);
		if(includesEdits(mode))
		{
			applyChunkMaterialEdits(planet.terrain_edits, first_position, sample_counts, step, sample_mask, materials);
		}
		size_t index = 0;
		for(int z = 0; z < sample_counts.z; ++z)
		{
			for(int y = 0; y < sample_counts.y; ++y)
			{
				for(int x = 0; x < sample_counts.x; ++x, ++index)
				{
					if(materials[index] == default_materials::void_material && (sample_mask.empty() || sample_mask[index] != 0))
					{
						if(!exterior_mask.empty() && exterior_mask[index] != 0)
						{
							materials[index] = default_materials::grass;
						}
						else
						{
							const glm::dvec3 position = first_position + glm::dvec3(x, y, z) * step;
							materials[index] = sampleBasePlanetMaterial(position, settings, planet.terrain_edits);
						}
					}
				}
			}
		}
		return materials;
	}

	double PlanetSystem::getPlanetSurfaceRadius(PlanetId planet_id,
		const glm::dvec3& direction, PlanetTerrainMode mode, double minimum_wavelength) const
	{
		const double direction_length = glm::length(direction);
		if(direction_length <= 1e-12) return 0.0;
		const PlanetData& planet = getPlanet(planet_id);
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		return samplePlanetSurfaceRadius(direction / direction_length, settings.radius, settings.noise_seed,
			planet.terrain_edits, minimum_wavelength, mode);
	}

	double PlanetSystem::getPlanetHeightAboveSurface(PlanetId planet_id, const glm::dvec3& position) const
	{
		const PlanetData& planet = getPlanet(planet_id);
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		const double distance_from_center = glm::length(position);
		if(distance_from_center <= 1e-9) return -settings.radius;
		const glm::dvec3 direction = position / distance_from_center;
		return distance_from_center - samplePlanetSurfaceRadius(
			direction, settings.radius, settings.noise_seed,
			planet.terrain_edits, 0.0,
			PlanetTerrainMode::heightmap_with_edits);
	}
}

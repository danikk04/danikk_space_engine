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
			{1.0 / 1250.0, 60.0, 0x452821E638D01377ull},
			{1.0 / 125.0, 5.0, 0xBE5466CF34E90C6Cull},
			{1.0 / 30.0, 1.5, 0x3F84D5B5B5470917ull}};

		bool includesEdits(PlanetTerrainMode mode)
		{
			return mode == PlanetTerrainMode::heightmap_with_edits
				|| mode == PlanetTerrainMode::cave_field_with_edits;
		}

		double sampleTerrainNoise(const glm::dvec3& normalized_position, uint64 seed, double wavelength)
		{
			return math::simplexNoise3D(normalized_position / wavelength + planetNoiseSeedOffset(seed));
		}

		double sampleContinentality(const glm::dvec3& position, uint64 seed)
		{
			// Calibrated on uniformly spaced directions for the Earth seed.
			constexpr double sea_threshold = 0.2166;
			const double continents = sampleTerrainNoise(position, seed ^ 0x243F6A8885A308D3ull, 6000000.0);
			const double regions = sampleTerrainNoise(position, seed ^ 0x13198A2E03707344ull, 2000000.0);
			const double coastline = sampleTerrainNoise(position, seed ^ 0x9E3779B97F4A7C15ull, 600000.0);
			return continents + regions * 0.35 + coastline * 0.125 - sea_threshold;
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
			// Keep a slope through sea level while flattening at the edge of the coastal band.
			return t * (1.0 + t * (1.0 - t));
		}

		double samplePlanetTerrainHeight(const glm::dvec3& direction, uint64 noise_seed, double planet_radius,
			double minimum_wavelength = 0.0, double sample_step = 0.0)
		{
			// Use a common angular layout and scale physical wavelengths and heights with the planet.
			const glm::dvec3 position = direction * default_planet_radius;
			const double scale = planet_radius / default_planet_radius;
			const double continentality = sampleContinentality(position, noise_seed);
			if(continentality <= 0.0)
			{
				const double shelf = glm::smoothstep(-0.36, -0.045, continentality);
				const double seabed = glm::mix(-4700.0, -180.0, shelf);
				return seabed * coastalRamp(-continentality) * scale;
			}

			const double inland = glm::smoothstep(0.0, 0.10, continentality);
			double height = 180.0 * coastalRamp(continentality) + 1000.0 * glm::smoothstep(0.0, 0.8, continentality);
			const double mountain_mask = glm::smoothstep(0.02, 0.14, continentality)
				* glm::smoothstep(0.02, 0.6, sampleTerrainNoise(position, noise_seed ^ 0x94D049BB133111EBull, 1200000.0));
			if(mountain_mask > 0.0)
			{
				const double ridge_weight = terrainLayerWeight(125000.0 * scale, minimum_wavelength, sample_step);
				const double detail_weight = terrainLayerWeight(12500.0 * scale, minimum_wavelength, sample_step);
				const double ridges = sampleTerrainRidge(position, noise_seed ^ 0xA4093822299F31D0ull, 125000.0, ridge_weight);
				const double foothills = sampleTerrainRidge(position, noise_seed ^ 0x082EFA98EC4E6C89ull, 12500.0, detail_weight);
				height += mountain_mask * (4800.0 * ridges + 1000.0 * foothills);
			}
			for(const PlanetTerrainNoiseLayer& layer : planet_terrain_noise_layers)
			{
				const double wavelength = 1.0 / layer.frequency;
				const double weight = terrainLayerWeight(wavelength * scale, minimum_wavelength, sample_step);
				if(weight > 0.0)
				{
					const double roughness = glm::mix(0.55, 1.0, mountain_mask);
					height += sampleTerrainNoise(position, noise_seed ^ layer.seed_offset, wavelength) * layer.amplitude * weight * inland * roughness;
				}
			}
			return glm::max(0.0, height) * scale;
		}

		double samplePlanetSurfaceRadius(const glm::dvec3& direction, double radius, uint64 noise_seed,
			const PlanetTerrainEdits& edits,
			double minimum_wavelength, PlanetTerrainMode mode)
		{
			double surface_radius = radius + samplePlanetTerrainHeight(direction, noise_seed, radius, minimum_wavelength);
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
			double core_radius, PlanetTerrainMode mode, double sample_step)
		{
			const double distance_from_center = glm::length(position);
			const glm::dvec3 direction = distance_from_center > 0.0 ? position / distance_from_center : glm::dvec3(0.0, 0.0, 1.0);
			double density = radius + samplePlanetTerrainHeight(direction, noise_seed, radius, 0.0, sample_step) - distance_from_center;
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

		MaterialId sampleBasePlanetMaterial(const glm::dvec3& position, const PlanetSettings& settings)
		{
			constexpr double grass_layer_depth = 1.0;
			constexpr double dirt_layer_depth = 5.0;
			const double distance_from_center = glm::length(position);
			MaterialId material_id = default_materials::stone;
			if(distance_from_center >= 0.000001)
			{
				const glm::dvec3 direction = position / distance_from_center;
				const double surface_height = samplePlanetTerrainHeight(direction, settings.noise_seed, settings.radius);
				const double surface_depth = settings.radius + surface_height - distance_from_center;
				if(surface_depth <= grass_layer_depth && surface_height >= 0.0)
				{
					material_id = default_materials::grass;
				}
				else if(surface_depth <= dirt_layer_depth)
				{
					material_id = default_materials::dirt;
				}
			}
			return material_id;
		}

		void updateChangedBounds(size_t index, const glm::ivec3& position, uint8 material, std::span<uint8> materials,
			glm::ivec3& first_changed, glm::ivec3& last_changed)
		{
			if(materials[index] == material)
			{
				return;
			}
			materials[index] = material;
			first_changed = glm::min(first_changed, position);
			last_changed = glm::max(last_changed, position);
		}

		void applyChunkMaterialEdits(const PlanetTerrainEdits& edits, const glm::dvec3& first_position,
			const glm::ivec3& sample_counts, double step, const glm::dmat3& basis, std::span<const uint8> sample_mask,
			DynamicArray<uint8>& assigned, std::span<uint8> materials,
			glm::ivec3& first_changed, glm::ivec3& last_changed)
		{
			const glm::dvec3 last_sample(sample_counts - glm::ivec3(1));
			const glm::dvec3 last_position = first_position + basis * (last_sample * step);
			const glm::dvec3 bounds_center = (first_position + last_position) * 0.5;
			const glm::dvec3 bounds_half_extent = glm::abs(basis[0]) * (last_sample.x * step * 0.5)
				+ glm::abs(basis[1]) * (last_sample.y * step * 0.5)
				+ glm::abs(basis[2]) * (last_sample.z * step * 0.5);
			const auto candidates = edits.collectIntersectingEdits(bounds_center - bounds_half_extent, bounds_center + bounds_half_extent);
			const glm::dmat3 inverse_basis = glm::transpose(basis);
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
				const glm::dvec3 center = inverse_basis * (edit.getCenter() - first_position);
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
							if(assigned[index] != 0 || (!sample_mask.empty() && sample_mask[index] == 0))
							{
								continue;
							}
							const glm::dvec3 position = first_position + basis * (glm::dvec3(x, y, z) * step);
							const glm::dvec3 delta = position - edit.getCenter();
							if(glm::dot(delta, delta) <= edit.getRadius() * edit.getRadius())
							{
								const MaterialId material = edit.applyToMaterial(position, default_materials::void_material);
								if(material != default_materials::void_material)
								{
									const uint8 packed_material = material <= default_materials::dirt
										? static_cast<uint8>(material) : static_cast<uint8>(default_materials::stone);
									updateChangedBounds(index, glm::ivec3(x, y, z), packed_material,
										materials, first_changed, last_changed);
									assigned[index] = 1;
								}
							}
						}
					}
				}
			}
		}
	}

	double PlanetSystem::getPlanetDensity(
		PlanetId planet_id, const glm::dvec3& position, PlanetTerrainMode mode, double sample_step) const
	{
		return sampleDensity(getPlanet(planet_id), position, mode, sample_step);
	}

	double PlanetSystem::sampleDensity(const PlanetData& planet,
		const glm::dvec3& position, PlanetTerrainMode mode, double sample_step)
	{
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		return samplePlanetDensity(position, settings.radius, settings.noise_seed,
			planet.terrain_edits, settings.core_radius, mode, sample_step);
	}

	MaterialId PlanetSystem::getPlanetMaterial(
		PlanetId planet_id, const glm::dvec3& position, PlanetTerrainMode mode) const
	{
		const PlanetData& planet = getPlanet(planet_id);
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		MaterialId material = sampleBasePlanetMaterial(position, settings);
		if(includesEdits(mode))
		{
			for(PlanetTerrainEditId edit_id : planet.terrain_edits.iteratePoint(position))
			{
				material = (*planet.terrain_edits.pool)[edit_id].applyToMaterial(position, material);
			}
		}
		return material;
	}

	bool PlanetSystem::getPlanetMaterialChunk(PlanetId planet_id, const glm::dvec3& first_position,
		const glm::ivec3& sample_counts, double step, PlanetTerrainMode mode,
		std::span<uint8> materials, glm::ivec3& first_changed, glm::ivec3& last_changed,
		std::span<const uint8> sample_mask, std::span<const uint8> exterior_mask) const
	{
		return sampleMaterialChunk(getPlanet(planet_id), first_position, sample_counts, step, mode,
			materials, first_changed, last_changed, sample_mask, exterior_mask, glm::dmat3(1.0));
	}

	bool PlanetSystem::sampleMaterialChunk(const PlanetData& planet, const glm::dvec3& first_position,
		const glm::ivec3& sample_counts, double step, PlanetTerrainMode mode,
		std::span<uint8> materials, glm::ivec3& first_changed, glm::ivec3& last_changed,
		std::span<const uint8> sample_mask, std::span<const uint8> exterior_mask,
		const glm::dmat3& basis)
	{
		if(!std::isfinite(step) || step <= 0.0 || glm::any(glm::lessThanEqual(sample_counts, glm::ivec3(0))))
		{
			return false;
		}
		constexpr size_t maximum_sample_count = std::numeric_limits<size_t>::max() / sizeof(MaterialId);
		const size_t row = sample_counts.x;
		if(row > maximum_sample_count / sample_counts.y / sample_counts.z)
		{
			return false;
		}
		const size_t count = row * sample_counts.y * sample_counts.z;
		if(materials.size() != count || (!sample_mask.empty() && sample_mask.size() != count)
			|| (!exterior_mask.empty() && exterior_mask.size() != count))
		{
			return false;
		}
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		DynamicArray<uint8> assigned(count, uint8(0));
		if(includesEdits(mode))
		{
			applyChunkMaterialEdits(planet.terrain_edits, first_position, sample_counts, step, basis,
				sample_mask, assigned, materials, first_changed, last_changed);
		}
		size_t index = 0;
		for(int z = 0; z < sample_counts.z; ++z)
		{
			for(int y = 0; y < sample_counts.y; ++y)
			{
				for(int x = 0; x < sample_counts.x; ++x, ++index)
				{
					if(assigned[index] == 0 && (sample_mask.empty() || sample_mask[index] != 0))
					{
						MaterialId material = default_materials::void_material;
						if(!exterior_mask.empty() && exterior_mask[index] != 0)
						{
							const glm::dvec3 position = first_position + basis * (glm::dvec3(x, y, z) * step);
							const double radius = glm::length(position);
							const glm::dvec3 direction = radius > 0.0 ? position / radius : glm::dvec3(0.0, 0.0, 1.0);
							const double continentality = sampleContinentality(direction * default_planet_radius, settings.noise_seed);
							material = continentality < 0.0 ? default_materials::dirt : default_materials::grass;
						}
						else
						{
							const glm::dvec3 position = first_position + basis * (glm::dvec3(x, y, z) * step);
							material = sampleBasePlanetMaterial(position, settings);
						}
						if(material != default_materials::void_material)
						{
							const uint8 packed_material = material <= default_materials::dirt
								? static_cast<uint8>(material) : static_cast<uint8>(default_materials::stone);
							const int x = static_cast<int>(index % row);
							const int y = static_cast<int>((index / row) % sample_counts.y);
							const int z = static_cast<int>(index / (row * sample_counts.y));
							updateChangedBounds(index, glm::ivec3(x, y, z), packed_material,
								materials, first_changed, last_changed);
						}
					}
				}
			}
		}
		return true;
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

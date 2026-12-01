#include <algorithm>
#include <cmath>
#include <limits>

#include <danikk_space_engine/config.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/world.h>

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
			double surface_radius = radius + generator.sampleSurfaceHeight(direction, radius, minimum_wavelength);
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
		double density = planet.terrain_generator.sampleDensity(position, settings.radius, settings.core_radius, sample_step);
		if(includesEdits(mode))
		{
			for(PlanetTerrainEditId edit_id : planet.terrain_edits.iteratePoint(position))
			{
				density = (*planet.terrain_edits.pool)[edit_id].applyToScalarField(position, density);
			}
		}
		return density;
	}

	MaterialId PlanetSystem::getPlanetMaterial(
		PlanetId planet_id, const glm::dvec3& position, PlanetTerrainMode mode) const
	{
		const PlanetData& planet = getPlanet(planet_id);
		const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
		MaterialId material = planet.terrain_generator.sampleMaterial(position, settings.radius);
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
							const double continentality = planet.terrain_generator.sampleContinentality(direction);
							material = continentality < 0.0 ? default_materials::dirt : default_materials::grass;
						}
						else
						{
							const glm::dvec3 position = first_position + basis * (glm::dvec3(x, y, z) * step);
							material = planet.terrain_generator.sampleMaterial(position, settings.radius);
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

#include "internal.h"
#include <algorithm>
#include <glad/glad.h>

#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine::scalar_field_planet_render_internal
{
	bool hasChangedSamples(const glm::ivec3& first, const glm::ivec3& last)
	{
		return glm::all(glm::lessThanEqual(first, last));
	}

	void buildDensityGradient(const DynamicArray<uint16>& density, const glm::ivec3& density_first,
		const glm::ivec3& density_last, DynamicArray<uint16>& gradient,
		glm::ivec3& gradient_first, glm::ivec3& gradient_last)
	{
		gradient_first = glm::max(density_first - glm::ivec3(1), glm::ivec3(0));
		gradient_last = glm::min(density_last + glm::ivec3(1), glm::ivec3(cells_per_lod));
		gradient.resize(lod_sample_count * 3, uint16(0));
		for(int z = gradient_first.z; z <= gradient_last.z; ++z)
		{
			for(int y = gradient_first.y; y <= gradient_last.y; ++y)
			{
				for(int x = gradient_first.x; x <= gradient_last.x; ++x)
				{
					const int left_x = glm::max(0, x - 1);
					const int right_x = glm::min(cells_per_lod, x + 1);
					const int lower_y = glm::max(0, y - 1);
					const int upper_y = glm::min(cells_per_lod, y + 1);
					const int lower_z = glm::max(0, z - 1);
					const int upper_z = glm::min(cells_per_lod, z + 1);
					// Density is stored divided by the LOD step, which cancels the spacing in world units.
					const float gradient_x = (glm::unpackHalf1x16(density[sampleIndex(right_x, y, z)])
						- glm::unpackHalf1x16(density[sampleIndex(left_x, y, z)])) / float(right_x - left_x);
					const float gradient_y = (glm::unpackHalf1x16(density[sampleIndex(x, upper_y, z)])
						- glm::unpackHalf1x16(density[sampleIndex(x, lower_y, z)])) / float(upper_y - lower_y);
					const float gradient_z = (glm::unpackHalf1x16(density[sampleIndex(x, y, upper_z)])
						- glm::unpackHalf1x16(density[sampleIndex(x, y, lower_z)])) / float(upper_z - lower_z);
					const size_t index = sampleIndex(x, y, z) * 3;
					gradient[index] = glm::packHalf1x16(glm::clamp(gradient_x, -65504.0f, 65504.0f));
					gradient[index + 1] = glm::packHalf1x16(glm::clamp(gradient_y, -65504.0f, 65504.0f));
					gradient[index + 2] = glm::packHalf1x16(glm::clamp(gradient_z, -65504.0f, 65504.0f));
				}
			}
		}
	}

	bool markAffectedSamples(const PlanetTerrainDirtyRegion& region, const glm::dvec3& center,
		const glm::dmat3& basis, double step, DynamicArray<uint8>& affected)
	{
		const glm::dvec3 center_in_grid = glm::transpose(basis) * (region.center - center) / step + glm::dvec3(half_side);
		const double radius = region.radius / step;
		const glm::dvec3 lower = glm::max(glm::floor(center_in_grid - radius), glm::dvec3(0.0));
		const glm::dvec3 upper = glm::min(glm::ceil(center_in_grid + radius), glm::dvec3(cells_per_lod));
		if(glm::any(glm::greaterThan(lower, upper)))
		{
			return false;
		}
		const glm::ivec3 first(lower);
		const glm::ivec3 last(upper);
		bool changed = false;
		for(int z = first.z; z <= last.z; ++z)
		{
			for(int y = first.y; y <= last.y; ++y)
			{
				for(int x = first.x; x <= last.x; ++x)
				{
					const glm::dvec3 delta = center + basis * (glm::dvec3(x - half_side, y - half_side, z - half_side) * step) - region.center;
					if(glm::dot(delta, delta) <= region.radius * region.radius)
					{
						affected[sampleIndex(x, y, z)] = 1;
						changed = true;
					}
				}
			}
		}
		return changed;
	}

	DynamicArray<uint8> classifyExcavatedSamples(const PlanetData& planet, const glm::dvec3& center,
		const glm::dmat3& basis, double step, const DynamicArray<uint16>& density)
	{
		DynamicArray<uint8> excavated(lod_sample_count, uint8(0));
		const glm::dvec3 half_extent = (glm::abs(basis[0]) + glm::abs(basis[1]) + glm::abs(basis[2])) * (half_side * step);
		const auto candidates = planet.terrain_edits.collectIntersectingEdits(center - half_extent, center + half_extent);
		for(const PlanetTerrainEditReference& candidate : candidates)
		{
			const PlanetTerrainEdit& edit = planet.terrain_edits.records[candidate.edit_id];
			if(edit.getForce() > 0.0 && !edit.hasMaterialOverride())
			{
				markAffectedSamples({edit.getCenter(), edit.getRadius()}, center, basis, step, excavated);
			}
		}
		for(int z = 0; z < samples_per_lod; ++z)
		{
			for(int y = 0; y < samples_per_lod; ++y)
			{
				for(int x = 0; x < samples_per_lod; ++x)
				{
					const size_t sample = sampleIndex(x, y, z);
					if(excavated[sample] == 0 || densityState(density[sample]) != empty_density)
					{
						continue;
					}
					const glm::dvec3 position = center + basis * (glm::dvec3(x - half_side, y - half_side, z - half_side) * step);
					const double unedited = PlanetSystem::sampleDensity(planet, position, PlanetTerrainMode::heightmap, step);
					excavated[sample] = densityState(encodeDensity(unedited, step)) != empty_density;
				}
			}
		}
		return excavated;
	}

	void markSurfaceSamples(const DynamicArray<uint16>& density, const DynamicArray<uint8>& affected,
		const DynamicArray<uint8>& excavated, DynamicArray<uint8>& sample_mask, DynamicArray<uint8>& exterior_mask,
		DynamicArray<uint8>& dirty_materials)
	{
		constexpr size_t row = samples_per_lod;
		constexpr size_t plane = row * row;
		constexpr size_t corner_offsets[8] = {0, 1, row, row + 1, plane, plane + 1, plane + row, plane + row + 1};
		for(int z = 0; z < cells_per_lod; ++z)
		{
			for(int y = 0; y < cells_per_lod; ++y)
			{
				for(int x = 0; x < cells_per_lod; ++x)
				{
					const size_t base = sampleIndex(x, y, z);
					unsigned solid_corners = 0;
					uint8 empty_corner_types = 0;
					bool cell_affected = false;
					for(unsigned corner = 0; corner < 8; ++corner)
					{
						const size_t sample = base + corner_offsets[corner];
						cell_affected |= !affected.empty() && affected[sample] != 0;
						if(densityState(density[sample]) != empty_density)
						{
							solid_corners |= 1U << corner;
						}
						else if(!excavated.empty())
						{
							empty_corner_types |= excavated[sample] != 0 ? solid_density : empty_density;
						}
					}
					const bool mixed_cell = solid_corners != 0 && solid_corners != 0xff;
					for(unsigned corner = 0; corner < 8; ++corner)
					{
						const size_t sample = base + corner_offsets[corner];
						dirty_materials[sample] |= cell_affected;
						if(mixed_cell && (solid_corners & (1U << corner)) != 0)
						{
							sample_mask[sample] = 1;
							exterior_mask[sample] |= empty_corner_types;
						}
					}
				}
			}
		}
		for(uint8& flags : exterior_mask)
		{
			// A corner shared with an excavated face keeps its underground material.
			flags = flags == empty_density;
		}
	}

	void uploadLodSamples(uint32 density_texture, uint32 ocean_floor_depth_texture, uint32 material_texture,
		uint32 gradient_texture, int lod, const glm::ivec3& first, const glm::ivec3& last,
		const DynamicArray<uint16>& density, const DynamicArray<uint16>& ocean_floor_depth,
		const DynamicArray<uint8>& materials, const DynamicArray<uint16>& gradient,
		const glm::ivec3& gradient_first, const glm::ivec3& gradient_last)
	{
		PROFILER_WATCH();
		const glm::ivec3 extent = last - first + glm::ivec3(1);
		const size_t first_index = sampleIndex(first.x, first.y, first.z);
		GLint old_alignment;
		GLint old_row_length;
		GLint old_image_height;
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &old_alignment);
		glGetIntegerv(GL_UNPACK_ROW_LENGTH, &old_row_length);
		glGetIntegerv(GL_UNPACK_IMAGE_HEIGHT, &old_image_height);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, samples_per_lod);
		glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, samples_per_lod);
		const int atlas_z = lod * samples_per_lod + first.z;
		glTextureSubImage3D(density_texture, 0, first.x, first.y, atlas_z, extent.x, extent.y, extent.z, GL_RED, GL_HALF_FLOAT, density.data() + first_index);
		glTextureSubImage3D(ocean_floor_depth_texture, 0, first.x, first.y, atlas_z, extent.x, extent.y, extent.z, GL_RED, GL_HALF_FLOAT, ocean_floor_depth.data() + first_index);
		glTextureSubImage3D(material_texture, 0, first.x, first.y, atlas_z, extent.x, extent.y, extent.z, GL_RED_INTEGER, GL_UNSIGNED_BYTE, materials.data() + first_index);
		if(!gradient.empty() && hasChangedSamples(gradient_first, gradient_last))
		{
			const glm::ivec3 gradient_extent = gradient_last - gradient_first + glm::ivec3(1);
			const size_t gradient_first_index = sampleIndex(gradient_first.x, gradient_first.y, gradient_first.z) * 3;
			const int gradient_atlas_z = lod * samples_per_lod + gradient_first.z;
			glTextureSubImage3D(gradient_texture, 0, gradient_first.x, gradient_first.y, gradient_atlas_z,
				gradient_extent.x, gradient_extent.y, gradient_extent.z, GL_RGB, GL_HALF_FLOAT,
				gradient.data() + gradient_first_index);
		}
		glPixelStorei(GL_UNPACK_ALIGNMENT, old_alignment);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, old_row_length);
		glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, old_image_height);
	}
}

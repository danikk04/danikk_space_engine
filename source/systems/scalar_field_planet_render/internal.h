#pragma once

#include <algorithm>
#include <cmath>
#include <mutex>

#include <glm/gtc/packing.hpp>

#include <danikk_space_engine/material.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/scalar_field_planet_render/system.h>

namespace danikk_space_engine::scalar_field_planet_render_internal
{
	inline constexpr int samples_per_block = 16;
	inline constexpr int blocks_per_axis = 3;
	inline constexpr int block_count = blocks_per_axis * blocks_per_axis * blocks_per_axis;
	inline constexpr uint32 all_lod_blocks = (uint32(1) << block_count) - 1;
	inline constexpr int samples_per_lod = samples_per_block * blocks_per_axis;
	inline constexpr int cells_per_lod = samples_per_lod - 1;
	inline constexpr double half_side = cells_per_lod * 0.5;
	inline constexpr int detail_side = 17;
	inline constexpr int detail_radius = detail_side / 2;
	inline constexpr int detail_count = detail_side * detail_side * detail_side;
	inline constexpr int detail_slot_side = samples_per_block + 1;
	inline constexpr int atlas_side = 256;
	inline constexpr int slots_per_axis = atlas_side / detail_slot_side;
	inline constexpr int detail_slot_layers = 8;
	inline constexpr int detail_slot_count = slots_per_axis * slots_per_axis * detail_slot_layers;
	inline constexpr int atlas_depth = samples_per_lod + detail_slot_layers * detail_slot_side;
	inline constexpr uint32 detail_pending = 0;
	inline constexpr uint32 detail_empty = 1;
	inline constexpr uint32 detail_solid = 2;
	inline constexpr uint32 detail_mixed = 3;
	inline constexpr uint32 detail_water = 4;
	inline constexpr uint32 detail_full_water = 8;
	// CPU-only flag. The status and slot remain valid until the replacement is uploaded.
	inline constexpr uint32 detail_dirty = uint32(1) << 30;
	inline constexpr uint32 detail_deferred = uint32(1) << 31;
	inline constexpr unsigned detail_slot_shift = 4;

	inline bool detailHasSlot(uint32 entry)
	{
		return (entry & 3u) == detail_mixed || (entry & detail_water) != 0;
	}

	inline int detailSlot(uint32 entry)
	{
		return int((entry & ~detail_dirty) >> detail_slot_shift);
	}

	inline bool detailIsDirty(uint32 entry)
	{
		return (entry & detail_dirty) != 0;
	}

	inline double detailDistance(const glm::dvec3& offset)
	{
		const glm::dvec3 distance = glm::abs(offset);
		return glm::max(distance.x, glm::max(distance.y, distance.z));
	}

	inline bool detailContains(const glm::dvec3& center, const glm::dvec3& block)
	{
		return glm::all(glm::lessThanEqual(glm::abs(block - center), glm::dvec3(detail_radius)));
	}

	inline glm::ivec3 detailTablePosition(const glm::dvec3& block)
	{
		return glm::ivec3(glm::mod(block, double(detail_side)));
	}

	inline size_t detailIndex(const glm::dvec3& block)
	{
		const glm::ivec3 p = detailTablePosition(block);
		return (p.z * detail_side + p.y) * detail_side + p.x;
	}

	inline constexpr int block_halo = 1;
	inline constexpr int block_sample_side = detail_slot_side + 2 * block_halo;
	inline constexpr size_t block_sample_count = block_sample_side * block_sample_side * block_sample_side;
	inline constexpr size_t lod_sample_count = samples_per_lod * samples_per_lod * samples_per_lod;
	inline constexpr int transition_cells = 1;
	inline constexpr double radial_density_step = 256.0;
	inline constexpr unsigned material_layer_count = default_materials::count;
	inline constexpr int empty_density = 1;
	inline constexpr int solid_density = 2;
	inline constexpr int mixed_density = empty_density | solid_density;

	// Serializes publication and upload of terrain windows, including their coordinates.
	inline std::mutex& lodPublicationMutex()
	{
		static std::mutex mutex;
		return mutex;
	}

	inline double lodStep(int lod_level)
	{
		return std::ldexp(1.0, lod_level);
	}

	inline double terrainReliefBound(const PlanetSettings& settings)
	{
		return settings.maximum_terrain_relief * settings.radius / settings.terrain_noise_reference_radius;
	}

	inline int planetLodLevel(const PlanetSettings& settings)
	{
		const double outer_radius = glm::max(settings.radius, settings.core_radius) + terrainReliefBound(settings);
		return static_cast<int>(std::ceil(std::log2(glm::max(1.0, outer_radius / half_side))));
	}

	inline glm::dmat3 makeTerrainBasis(const glm::dvec3& up_direction, const glm::dmat3& previous_basis)
	{
		const double up_length = glm::length(up_direction);
		const glm::dvec3 up = up_length > 1e-12 ? up_direction / up_length : glm::dvec3(0.0, 1.0, 0.0);
		glm::dvec3 right = previous_basis[0] - up * glm::dot(previous_basis[0], up);
		if(glm::length(right) < 1e-8)
		{
			const glm::dvec3 reference = std::abs(up.y) < 0.9
				? glm::dvec3(0.0, 1.0, 0.0) : glm::dvec3(1.0, 0.0, 0.0);
			right = reference - up * glm::dot(reference, up);
		}
		right = glm::normalize(right);
		const glm::dvec3 forward = glm::normalize(glm::cross(right, up));
		right = glm::normalize(glm::cross(up, forward));
		return glm::dmat3(right, up, forward);
	}

	inline bool sameTerrainBasis(const glm::dmat3& left, const glm::dmat3& right)
	{
		for(int column = 0; column < 3; ++column)
		{
			for(int row = 0; row < 3; ++row)
			{
				if(std::abs(left[column][row] - right[column][row]) > 1e-10)
				{
					return false;
				}
			}
		}
		return true;
	}

	inline size_t blockSampleIndex(int x, int y, int z)
	{
		return static_cast<size_t>((z * block_sample_side + y) * block_sample_side + x);
	}

	inline glm::ivec3 blockPosition(int index)
	{
		return glm::ivec3(index % blocks_per_axis, index / blocks_per_axis % blocks_per_axis, index / (blocks_per_axis * blocks_per_axis));
	}

	template<class T>
	void copyLodBlock(DynamicArray<T>& destination, int destination_side, const glm::ivec3& destination_first,
		const DynamicArray<T>& source, int source_side, const glm::ivec3& source_first, int components = 1)
	{
		for(int z = 0; z < samples_per_block; ++z)
		{
			for(int y = 0; y < samples_per_block; ++y)
			{
				const size_t from = ((source_first.z + z) * source_side + source_first.y + y) * source_side + source_first.x;
				const size_t to = ((destination_first.z + z) * destination_side + destination_first.y + y) * destination_side + destination_first.x;
				std::copy_n(source.data() + from * components, samples_per_block * components, destination.data() + to * components);
			}
		}
	}

	inline int densityState(uint16 sample)
	{
		if((sample & 0x7fff) == 0)
		{
			return mixed_density;
		}
		return (sample & 0x8000) != 0 ? empty_density : solid_density;
	}

	inline uint16 encodeDensity(double value, double step)
	{
		return glm::packHalf1x16(static_cast<float>(glm::clamp(value / step, -65504.0, 65504.0)));
	}

	void buildBlockDensityGradient(const DynamicArray<uint16>& density, DynamicArray<uint16>& gradient);
	bool markAffectedSamples(const PlanetTerrainDirtyRegion& region, const glm::dvec3& center,
		const glm::dmat3& basis, double step, DynamicArray<uint8>& affected);
	DynamicArray<uint8> classifyExcavatedSamples(const PlanetData& planet, const glm::dvec3& center,
		const glm::dmat3& basis, double step, const DynamicArray<uint16>& density);
	void markSurfaceSamples(const DynamicArray<uint16>& density, const DynamicArray<uint8>& affected,
		const DynamicArray<uint8>& excavated, DynamicArray<uint8>& sample_mask,
		DynamicArray<uint8>& exterior_mask, DynamicArray<uint8>& dirty_materials);
	void uploadLodSamples(uint32 density_texture, uint32 ocean_floor_depth_texture, uint32 material_texture,
		uint32 gradient_texture, const DynamicArray<uint16>& density, const DynamicArray<uint16>& ocean_floor_depth,
		const DynamicArray<uint8>& materials, const DynamicArray<uint16>& gradient);
}

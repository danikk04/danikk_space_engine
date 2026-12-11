#pragma once

#include <danikk_framework/assert.h>
#include <danikk_framework/danikk_framework.h>

namespace danikk_space_engine
{
	/// @brief Compact occupancy mask for a 4x4x4 voxel region.
	struct Bitmask3D_4x4x4
	{
		static constexpr danikk_framework::uint32 extent = 4;
		static constexpr danikk_framework::uint32 bit_count = extent * extent * extent;

		danikk_framework::uint64 bits = 0;

		/// @brief Convert local voxel coordinates to the corresponding bit index.
		static constexpr danikk_framework::uint32 getBitIndex(danikk_framework::uint32 x,
			danikk_framework::uint32 y, danikk_framework::uint32 z)
		{
			assert(x < extent && y < extent && z < extent);
			return (z * extent + y) * extent + x;
		}

		/// @brief Test whether the voxel at the local coordinates is set.
		bool get(danikk_framework::uint32 x, danikk_framework::uint32 y, danikk_framework::uint32 z) const
		{
			return (bits & (danikk_framework::uint64(1) << getBitIndex(x, y, z))) != 0;
		}

		/// @brief Test whether the bit at a flattened voxel index is set.
		bool getByIndex(danikk_framework::uint32 index) const
		{
			assert(index < bit_count);
			return (bits & (danikk_framework::uint64(1) << index)) != 0;
		}

		/// @brief Set or clear the voxel at the local coordinates.
		void set(danikk_framework::uint32 x, danikk_framework::uint32 y,
			danikk_framework::uint32 z, bool value = true)
		{
			const danikk_framework::uint64 bit = danikk_framework::uint64(1) << getBitIndex(x, y, z);
			bits = value ? bits | bit : bits & ~bit;
		}

		/// @brief Set or clear the bit at a flattened voxel index.
		void setByIndex(danikk_framework::uint32 index, bool value = true)
		{
			assert(index < bit_count);
			const danikk_framework::uint64 bit = danikk_framework::uint64(1) << index;
			bits = value ? bits | bit : bits & ~bit;
		}

		/// @brief Clear the entire mask.
		void reset()
		{
			bits = 0;
		}

		/// @brief Return whether every voxel bit is clear.
		bool isEmpty() const
		{
			return bits == 0;
		}
	};

	static_assert(Bitmask3D_4x4x4::bit_count == 64);
	static_assert(sizeof(Bitmask3D_4x4x4) == sizeof(danikk_framework::uint64));
}

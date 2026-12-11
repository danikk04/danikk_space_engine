#pragma once

#include <danikk_framework/array.h>
#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/id.h>
#include <memory>

namespace danikk_space_engine
{
	inline constexpr uint32 planet_voxel_octree_window_voxels_per_axis = 512;
	inline constexpr uint32 planet_voxel_octree_atlas_extent = 256;
	inline constexpr uint32 planet_voxel_octree_chunk_voxels_per_axis = 4;
	inline constexpr uint32 planet_voxel_octree_chunk_tree_levels = 4;
	inline constexpr uint32 planet_voxel_octree_chunks_per_atlas_axis =
	planet_voxel_octree_atlas_extent / planet_voxel_octree_chunk_voxels_per_axis;
	inline constexpr uint32 planet_voxel_octree_atlas_chunk_count =
	planet_voxel_octree_chunks_per_atlas_axis * planet_voxel_octree_chunks_per_atlas_axis
		* planet_voxel_octree_chunks_per_atlas_axis;
	inline constexpr uint32 planet_voxel_octree_chunks_per_window_axis =
	planet_voxel_octree_window_voxels_per_axis / planet_voxel_octree_chunk_voxels_per_axis;
	inline constexpr size_t planet_voxel_octree_chunk_voxel_count =
		static_cast<size_t>(planet_voxel_octree_chunk_voxels_per_axis)
		* planet_voxel_octree_chunk_voxels_per_axis * planet_voxel_octree_chunk_voxels_per_axis;
	inline constexpr uint32 planet_voxel_octree_max_cached_chunk_count = planet_voxel_octree_atlas_chunk_count;
	inline constexpr uint32 planet_voxel_octree_index_atlas_extent = planet_voxel_octree_atlas_extent;
	inline constexpr uint32 planet_voxel_octree_index_atlas_value_count =
	planet_voxel_octree_index_atlas_extent * planet_voxel_octree_index_atlas_extent
		* planet_voxel_octree_index_atlas_extent;
	inline constexpr uint32 planet_voxel_octree_max_node_count =
	planet_voxel_octree_index_atlas_value_count / 64;
	inline constexpr uint32 planet_voxel_octree_invalid_index = UINT32_MAX;
	inline constexpr uint32 planet_voxel_octree_leaf_index_bit = 0x80000000u;

	/// @brief One branch stores a 4x4x4 table of branch or leaf references.
	struct PlanetVoxelOctreeNode
	{
		uint32 child_indices[64];

		PlanetVoxelOctreeNode();
	};

	static_assert(sizeof(PlanetVoxelOctreeNode) == 256);

	/// @brief Stores linear RGB and an 8-bit material ID per voxel, plus CPU-only crawl states.
	struct PlanetVoxelOctreeChunkData
	{
		danikk_framework::Array<uint8, planet_voxel_octree_chunk_voxel_count * 4> voxel_data;
		danikk_framework::Array<uint8, planet_voxel_octree_chunk_voxel_count> voxel_states;
		danikk_framework::Array<uint8, planet_voxel_octree_chunk_voxel_count> density_states;
		glm::ivec3 chunk_coordinate = glm::ivec3(0); ///< Stable planet-local chunk coordinate.
		glm::dvec3 origin = glm::dvec3(0.0);
		PlanetId planet_id = 0;
		uint64 content_revision = 0;
		uint32 atlas_slot = planet_voxel_octree_invalid_index;

		PlanetVoxelOctreeChunkData();
	};

	/// @brief Immutable render snapshot for cached chunks inside the camera render radius.
	struct PlanetVoxelOctreeSnapshot
	{
		danikk_framework::DynamicArray<PlanetVoxelOctreeNode> nodes;
		danikk_framework::DynamicArray<std::shared_ptr<const PlanetVoxelOctreeChunkData>> chunks;
		glm::dvec3 origin = glm::dvec3(0.0);
		PlanetId planet_id = 0;
		uint64 revision = 0;
		uint64 branch_index_revision = 0;
		uint32 lod_level = 0;
		uint32 branch_index_atlas_depth = 0;
		danikk_framework::DynamicArray<uint32> branch_index_atlas_data;
	};
}

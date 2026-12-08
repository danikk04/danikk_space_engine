#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/id.h>
#include <memory>

namespace danikk_space_engine
{
	inline constexpr uint32 planet_voxel_octree_window_voxels_per_axis = 8192;
	inline constexpr uint32 planet_voxel_octree_atlas_extent = 256;
	inline constexpr uint32 planet_voxel_octree_chunk_voxels_per_axis = 16;
	inline constexpr uint32 planet_voxel_octree_chunks_per_atlas_axis =
	planet_voxel_octree_atlas_extent / planet_voxel_octree_chunk_voxels_per_axis;
	inline constexpr uint32 planet_voxel_octree_atlas_chunk_count =
	planet_voxel_octree_chunks_per_atlas_axis * planet_voxel_octree_chunks_per_atlas_axis
		* planet_voxel_octree_chunks_per_atlas_axis;
	inline constexpr uint32 planet_voxel_octree_chunks_per_window_axis = 512;
	inline constexpr uint32 planet_voxel_octree_max_cached_chunk_count = planet_voxel_octree_atlas_chunk_count;
	inline constexpr uint32 planet_voxel_octree_max_node_count =
	1 + planet_voxel_octree_max_cached_chunk_count * 9;
	inline constexpr uint32 planet_voxel_octree_invalid_index = UINT32_MAX;

	/// @brief One octree node; terminal nodes store the fixed atlas slot for a voxel chunk.
	struct PlanetVoxelOctreeNode
	{
		uint32 child_indices[8];
		int32 atlas_slot;

		PlanetVoxelOctreeNode();
	};

	static_assert(sizeof(PlanetVoxelOctreeNode) == 36);

	/// @brief Stores voxel materials and crawl states for one fixed-size planet-local chunk.
	struct PlanetVoxelOctreeChunkData
	{
		danikk_framework::DynamicArray<uint8> material_ids;
		danikk_framework::DynamicArray<uint8> voxel_states;
		glm::dvec3 origin = glm::dvec3(0.0);
		PlanetId planet_id = 0;
		uint64 content_revision = 0;
		uint32 atlas_slot = planet_voxel_octree_invalid_index;
	};

	/// @brief Immutable render snapshot for cached chunks inside the camera render radius.
	struct PlanetVoxelOctreeSnapshot
	{
		danikk_framework::DynamicArray<PlanetVoxelOctreeNode> nodes;
		danikk_framework::DynamicArray<std::shared_ptr<const PlanetVoxelOctreeChunkData>> chunks;
		glm::dvec3 origin = glm::dvec3(0.0);
		PlanetId planet_id = 0;
		uint64 revision = 0;
		uint32 lod_level = 0;
	};
}

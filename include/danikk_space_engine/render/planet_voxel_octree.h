#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	inline constexpr uint32 planet_voxel_octree_voxels_per_axis = 256;
	inline constexpr uint32 planet_voxel_octree_brick_size = 4;
	inline constexpr uint32 planet_voxel_octree_bricks_per_axis =
	planet_voxel_octree_voxels_per_axis / planet_voxel_octree_brick_size;
	inline constexpr uint32 planet_voxel_octree_leaf_nodes_per_axis =
	planet_voxel_octree_bricks_per_axis / 4;
	inline constexpr uint32 planet_voxel_octree_leaf_node_count =
	planet_voxel_octree_leaf_nodes_per_axis * planet_voxel_octree_leaf_nodes_per_axis
		* planet_voxel_octree_leaf_nodes_per_axis;
	inline constexpr uint32 planet_voxel_octree_level_1_node_count = 8;
	inline constexpr uint32 planet_voxel_octree_level_2_node_count = 64;
	inline constexpr uint32 planet_voxel_octree_level_3_node_count = 512;
	inline constexpr uint32 planet_voxel_octree_leaf_node_offset = 1
		+ planet_voxel_octree_level_1_node_count + planet_voxel_octree_level_2_node_count
		+ planet_voxel_octree_level_3_node_count;
	inline constexpr uint32 planet_voxel_octree_node_count = planet_voxel_octree_leaf_node_offset
		+ planet_voxel_octree_leaf_node_count;
	inline constexpr uint32 planet_voxel_octree_invalid_index = UINT32_MAX;

	/// @brief One octree node; leaf nodes map their 4x4x4 brick region to stable atlas slots.
	struct PlanetVoxelOctreeNode
	{
		uint32 child_indices[8];
		int32 atlas_slots[64];

		PlanetVoxelOctreeNode();
	};

	static_assert(sizeof(PlanetVoxelOctreeNode) == 288);

	/// @brief Immutable CPU snapshot of one LOD's brick octree and material-ID atlas.
	struct PlanetVoxelOctreeSnapshot
	{
		danikk_framework::DynamicArray<PlanetVoxelOctreeNode> nodes;
		danikk_framework::DynamicArray<uint8> atlas_materials;
		glm::dvec3 origin = glm::dvec3(0.0);
		PlanetId planet_id = 0;
		uint64 terrain_revision = 0;
		uint64 revision = 0;
		uint32 lod_level = 0;
	};
}

#pragma once

#include <cstddef>
#include <span>

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	/// @brief Cube emitted for one mixed terrain voxel, with a normal for back-face culling.
	struct PlanetBvhSurface
	{
		static constexpr double half_extent_in_voxels = 0.9;
		glm::vec3 center; ///< Page-local cube centre.
		float half_extent; ///< Cube half extent in metres.
		glm::vec3 normal; ///< Surface normal pointing out of the terrain.
		uint32 material_id;
		uint32 lod_level;
	};

	/// @brief Four-way BVH node whose bounds also define its geometry if it is a leaf.
	struct alignas(16) PlanetBvhNode
	{
		glm::vec3 bounds_minimum;
		uint32 escape_index; ///< Next node if this subtree is skipped during stackless traversal.
		glm::vec3 bounds_maximum;
		uint32 child_count;
		uint32 children[4]; ///< Consecutive indices in the packed GPU tree.
		glm::vec3 surface_normal;
		uint32 material_id;
		int32 window_lod = -1; ///< Absolute LOD of a window root, or -1 for other nodes.
		uint32 visible_octant_mask;
		uint32 surface_lod;
		uint32 check_finer_coverage;
	};

	static_assert(sizeof(PlanetBvhSurface) == 36);
	static_assert(offsetof(PlanetBvhNode, escape_index) == 12);
	static_assert(offsetof(PlanetBvhNode, bounds_maximum) == 16);
	static_assert(offsetof(PlanetBvhNode, child_count) == 28);
	static_assert(offsetof(PlanetBvhNode, children) == 32);
	static_assert(offsetof(PlanetBvhNode, surface_normal) == 48);
	static_assert(offsetof(PlanetBvhNode, material_id) == 60);
	static_assert(offsetof(PlanetBvhNode, window_lod) == 64);
	static_assert(offsetof(PlanetBvhNode, visible_octant_mask) == 68);
	static_assert(offsetof(PlanetBvhNode, surface_lod) == 72);
	static_assert(offsetof(PlanetBvhNode, check_finer_coverage) == 76);
	static_assert(sizeof(PlanetBvhNode) == 80);

	/// @brief Builds a flat four-way BVH over surfaces, storing each surface in its leaf node.
	class PlanetBvhBuilder
	{
		static uint32 joinRoots(danikk_framework::DynamicArray<PlanetBvhNode>& nodes, std::span<uint32> roots);
		static uint32 insertSurface(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
			uint32 node_index, uint32 surface_node_index);
		static void updateAggregate(danikk_framework::DynamicArray<PlanetBvhNode>& nodes, uint32 node_index);
		static float surfaceArea(const PlanetBvhNode& node);
		static uint32 frontFacingOctants(const glm::vec3& normal);
		static int32 copyVisibleBranch(const danikk_framework::DynamicArray<PlanetBvhNode>& source,
			uint32 node_index, danikk_framework::DynamicArray<PlanetBvhNode>& visible,
			std::span<const glm::vec4> coverage, int base_lod, std::span<const glm::vec4> finer_coverage);
		static void assignPackedChildIndices(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
			uint32 node_index, uint32 escape_index, const glm::vec3& camera_position,
			std::span<uint32> remap, uint32& next_index);
		static void packSiblingNodes(danikk_framework::DynamicArray<PlanetBvhNode>& nodes, const glm::vec3& camera_position);

	public:
		static uint32 appendWindow(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
			std::span<const PlanetBvhSurface> surfaces, const glm::dvec3& origin_offset,
			double block_size);
		static int32 attachWindow(danikk_framework::DynamicArray<PlanetBvhNode>& nodes, int32 tree_root,
			uint32 window_root, int lod_level);
		static int32 buildVisibleTree(const danikk_framework::DynamicArray<PlanetBvhNode>& source,
			int32 tree_root, danikk_framework::DynamicArray<PlanetBvhNode>& visible,
			std::span<const glm::vec4> coverage, int base_lod, const glm::vec3& camera_position);
	};
}

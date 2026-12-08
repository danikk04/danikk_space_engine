#pragma once

#include <span>

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	/// @brief Finite tangent-plane patch emitted for one mixed terrain or fluid voxel.
	struct alignas(16) PlanetBvhSurface
	{
		glm::vec4 point_radius; ///< Page-local point on the surface and patch support radius in metres.
		glm::vec4 normal; ///< Surface normal; w is unused.
		glm::uvec4 metadata; ///< Material ID, medium type, absolute LOD, and whether finer coverage must be checked.
	};

	/// @brief Four-way BVH node with an inline surface payload for leaf nodes.
	struct alignas(16) PlanetBvhNode
	{
		glm::vec4 bounds_minimum; ///< Minimum shared-origin AABB corner; w is unused.
		glm::vec4 bounds_maximum; ///< Maximum shared-origin AABB corner; w is unused.
		glm::uvec4 traversal; ///< Child node indices; only the first data.z entries are used.
		glm::uvec4 data; ///< Escape index, window root LOD plus one (or zero), child count, and medium mask.
		PlanetBvhSurface surface; ///< Inline surface for leaves; internal nodes leave it unused.
	};

	static_assert(sizeof(PlanetBvhSurface) == 48);
	static_assert(sizeof(PlanetBvhNode) == 112);

	/// @brief Builds a flat four-way BVH over surfaces, storing each surface in its leaf node.
	class PlanetBvhBuilder
	{
		static uint32 joinRoots(danikk_framework::DynamicArray<PlanetBvhNode>& nodes, std::span<uint32> roots);
		static uint32 insertSurface(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
			uint32 node_index, uint32 surface_node_index);
		static void updateAggregate(danikk_framework::DynamicArray<PlanetBvhNode>& nodes, uint32 node_index);
		static float surfaceArea(const PlanetBvhNode& node);
		static int32 copyVisibleBranch(const danikk_framework::DynamicArray<PlanetBvhNode>& source,
			uint32 node_index, danikk_framework::DynamicArray<PlanetBvhNode>& visible,
			std::span<const glm::vec4> coverage, int base_lod, std::span<const glm::vec4> finer_coverage);

	public:
		static uint32 appendWindow(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
			std::span<const PlanetBvhSurface> surfaces, const glm::dvec3& origin_offset,
			double block_size);
		static int32 attachWindow(danikk_framework::DynamicArray<PlanetBvhNode>& nodes, int32 tree_root,
			uint32 window_root, int lod_level);
		static int32 buildVisibleTree(const danikk_framework::DynamicArray<PlanetBvhNode>& source,
			int32 tree_root, danikk_framework::DynamicArray<PlanetBvhNode>& visible,
			std::span<const glm::vec4> coverage, int base_lod);
	};
}

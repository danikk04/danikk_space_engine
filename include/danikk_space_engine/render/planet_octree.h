#pragma once

#include <cstddef>
#include <memory>
#include <span>

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	/// @brief Sparse-octree node; its center and half extent describe its planet-local cell.
	struct alignas(16) PlanetOctreeNode
	{
		glm::vec3 center;
		float half_extent;
		uint32 child_indices[8] = {
			UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX,
			UINT32_MAX, UINT32_MAX, UINT32_MAX, UINT32_MAX};
		glm::vec3 surface_normal;
		uint32 child_count = 0;
		uint32 material_id = 0;
		uint32 lod_level = 0;
		uint32 flags = 0;
		uint32 padding = 0;
	};

	static_assert(offsetof(PlanetOctreeNode, half_extent) == 12);
	static_assert(offsetof(PlanetOctreeNode, child_indices) == 16);
	static_assert(offsetof(PlanetOctreeNode, surface_normal) == 48);
	static_assert(offsetof(PlanetOctreeNode, child_count) == 60);
	static_assert(offsetof(PlanetOctreeNode, material_id) == 64);
	static_assert(sizeof(PlanetOctreeNode) == 80);

	/// @brief Immutable generated octree snapshot consumed by the frame thread.
	struct PlanetOctreeSnapshot
	{
		danikk_framework::DynamicArray<PlanetOctreeNode> nodes;
		glm::dvec3 anchor = glm::dvec3(0.0);
		PlanetId planet_id = 0;
		uint64 terrain_revision = 0;
		uint64 revision = 0;
		uint32 root_index = UINT32_MAX;
	};
}

#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/tree/tree.h>

namespace danikk_space_engine
{
	/** @brief Target and depth bounds shared by terrain rendering and mesh generation. */
	struct TargetTerrainNodeDepths
	{
		uint8 base = 0;
		uint8 coarsest_render = 0;
		uint8 finest_render = 0;
		uint8 coarsest_generate = 0;
		uint8 finest_generate = 0;
	};

	/** @brief Cached terrain rendering and streaming state for one currently relevant planet. */
	struct PlanetRenderData
	{
	public:
		/** @brief Canonical planet whose terrain runtime this record owns. */
		PlanetId planet_id;
		/** @brief Runtime incarnation token used to reject jobs after this cache is unloaded. */
		uint64 runtime_generation_id;
		/** @brief Terrain revision most recently synchronized into the cached octree. */
		uint64 terrain_tree_revision;
		/** @brief Adaptive terrain octree and its CPU/GPU mesh cache. */
		PlanetTerrainTree terrain_tree;
		/** @brief Edited regions awaiting propagation into the cached octree. */
		DynamicArray<PlanetTerrainDirtyRegion> pending_terrain_dirty_regions;
		/** @brief Latest camera position in the planet's local frame. */
		glm::dvec3 planet_camera_position = glm::dvec3(0.0);
		/** @brief Radial projection of the camera onto the terrain in the planet's local frame. */
		glm::dvec3 camera_terrain_position = glm::dvec3(0.0);
		/** @brief Minimum corner of the latest local AABB used to find relevant terrain nodes. */
		glm::dvec3 render_window_minimum = glm::dvec3(0.0);
		/** @brief Maximum corner of the latest local AABB used to find relevant terrain nodes. */
		glm::dvec3 render_window_maximum = glm::dvec3(0.0);
		/** @brief Latest camera height above the surface, negative when underground. */
		double planet_camera_height = 0.0;
		/** @brief Target LOD depth bounds calculated during the planet render tick. */
		TargetTerrainNodeDepths target_depths;
		/** @brief Whether camera data has initialized streaming for this runtime. */
		bool terrain_streaming_active = false;

		/** @brief Creates a fresh terrain cache initialized to the planet's current terrain revision. */
		PlanetRenderData(const PlanetData& planet, const PlanetSettings& settings,
			uint64 runtime_generation_id);

	};
}

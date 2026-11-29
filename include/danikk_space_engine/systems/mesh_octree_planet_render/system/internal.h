#pragma once

namespace danikk_space_engine::mesh_octree_planet_render_internal
{
	/** @brief Enables one-second summaries of terrain selection and generation dispatch. */
	inline constexpr bool enable_terrain_streaming_diagnostics = true;
	/** @brief Limits terrain mesh generation and rendering to the camera's target octree depth. */
	inline constexpr bool target_terrain_depth_only = false;
	/** @brief Offset separating visible terrain jobs from successive prefetch priorities. */
	inline constexpr unsigned terrain_generation_prefetch_priority_offset = 1000000;
}

#pragma once

namespace danikk_space_engine::planet_render_internal
{
	/** @brief Enables one-second summaries of terrain selection and generation dispatch. */
	inline constexpr bool enable_terrain_streaming_diagnostics = true;
	/** @brief Limits terrain mesh generation and rendering to the camera's target octree depth. */
	inline constexpr bool target_terrain_depth_only = false;
}

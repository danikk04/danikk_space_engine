#pragma once

#include <span>

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	class PlanetRenderSelector;
	class PlanetLodWindowManager;

	struct PlanetRenderUniforms
	{
		glm::vec4 camera_right_tan_fov; ///< Camera-right vector and tangent of half vertical FOV.
		glm::vec4 camera_up_aspect; ///< Camera-up vector and framebuffer aspect ratio.
		glm::vec4 camera_front_max_distance; ///< Camera-forward vector and ray distance limit.
		glm::vec4 camera_position_radius; ///< Planet-local camera position and conservative terrain radius.
		glm::vec4 camera_radial_height; ///< Camera radial-up direction and height above the conservative terrain radius.
		glm::vec4 camera_altitude; ///< Camera altitude above the edited terrain surface.
		glm::vec4 lod_origin_step[8]; ///< Camera-relative origin and voxel step for each active LOD.
		int32 active_lod_mask; ///< Bit mask of ready, non-empty LOD windows.
		int32 minimum_active_lod; ///< First active LOD index, or -1 when none are available.
		int32 raycast_width; ///< Width of the reduced-resolution raycast target in pixels.
		int32 raycast_height; ///< Height of the reduced-resolution raycast target in pixels.
	};

	/// @brief Builds CPU-side camera uniforms and the LOD-to-cache-slot map for a raycast frame.
	class RaycastUniformLoader
	{
	public:
		static void load(const PlanetRenderSelector& planet_selector, const PlanetLodWindowManager& lod_window_manager,
			uint32 framebuffer_width, uint32 framebuffer_height,
			uint32 raycast_width, uint32 raycast_height, PlanetRenderUniforms& uniforms,
			std::span<int32> chunk_cache_slots);
	};
}

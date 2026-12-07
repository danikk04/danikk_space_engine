#pragma once

#include <cstddef>
#include <span>

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	class PlanetRenderSelector;
	class PlanetLodWindowManager;

	struct PlanetLodUniform
	{
		glm::vec3 origin; ///< Camera-relative origin of this LOD window.
		float voxel_step; ///< World-space distance between adjacent density samples.
	};

	struct PlanetRenderUniforms
	{
		glm::vec3 camera_right; ///< Camera-right direction in planet-local coordinates.
		float camera_tan_half_vertical_fov; ///< Tangent of half the vertical field of view.
		glm::vec3 camera_up; ///< Camera-up direction in planet-local coordinates.
		float camera_aspect_ratio; ///< Framebuffer width divided by framebuffer height.
		glm::vec3 camera_front; ///< Camera-forward direction in planet-local coordinates.
		float ray_max_distance; ///< Maximum distance searched by the raycaster.
		glm::vec3 planet_local_camera_position; ///< Camera position relative to the planet center.
		float planet_outer_radius; ///< Conservative radius including terrain relief and edits.
		glm::vec3 camera_radial_up; ///< Direction from the planet center to the camera.
		float camera_height_above_outer_radius; ///< Camera radius minus the conservative planet radius.
		glm::vec3 material_texture_origin; ///< Camera-local origin used to keep procedural texture coordinates small.
		float camera_height_above_surface; ///< Camera height above the edited terrain surface.
		PlanetLodUniform lod[8]; ///< Origin and sample spacing for each active LOD window.
		int32 active_lod_mask; ///< Bit mask of ready, non-empty LOD windows.
		int32 minimum_active_lod; ///< First active LOD index, or -1 when none are available.
		int32 raycast_width; ///< Width of the reduced-resolution raycast target in pixels.
		int32 raycast_height; ///< Height of the reduced-resolution raycast target in pixels.
	};

	static_assert(sizeof(PlanetLodUniform) == 16);
	static_assert(offsetof(PlanetRenderUniforms, camera_tan_half_vertical_fov) == 12);
	static_assert(offsetof(PlanetRenderUniforms, camera_aspect_ratio) == 28);
	static_assert(offsetof(PlanetRenderUniforms, ray_max_distance) == 44);
	static_assert(offsetof(PlanetRenderUniforms, planet_outer_radius) == 60);
	static_assert(offsetof(PlanetRenderUniforms, camera_height_above_outer_radius) == 76);
	static_assert(offsetof(PlanetRenderUniforms, camera_height_above_surface) == 92);
	static_assert(offsetof(PlanetRenderUniforms, lod) == 96);
	static_assert(offsetof(PlanetRenderUniforms, active_lod_mask) == 224);
	static_assert(sizeof(PlanetRenderUniforms) == 240);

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

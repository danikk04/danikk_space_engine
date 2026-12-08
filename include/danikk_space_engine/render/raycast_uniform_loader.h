#pragma once

#include <cstddef>
#include <span>

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	class PlanetRenderSelector;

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
		glm::vec3 bvh_camera_position; ///< Camera position relative to the shared BVH origin.
		int32 bvh_root_index; ///< Root index in the node buffer, or -1 when no tree is available.
		int32 raycast_width; ///< Width of the reduced-resolution raycast target in pixels.
		int32 raycast_height; ///< Height of the reduced-resolution raycast target in pixels.
		float base_voxel_step; ///< Spacing in metres between adjacent LOD 0 samples.
		int32 base_lod; ///< Absolute LOD of the first window coverage entry.
		alignas(16) glm::vec4 lod_window_coverage[8]; ///< Window centres and inner half extents in BVH coordinates.
	};

	static_assert(offsetof(PlanetRenderUniforms, camera_tan_half_vertical_fov) == 12);
	static_assert(offsetof(PlanetRenderUniforms, camera_aspect_ratio) == 28);
	static_assert(offsetof(PlanetRenderUniforms, ray_max_distance) == 44);
	static_assert(offsetof(PlanetRenderUniforms, planet_outer_radius) == 60);
	static_assert(offsetof(PlanetRenderUniforms, camera_height_above_outer_radius) == 76);
	static_assert(offsetof(PlanetRenderUniforms, camera_height_above_surface) == 92);
	static_assert(offsetof(PlanetRenderUniforms, bvh_camera_position) == 96);
	static_assert(offsetof(PlanetRenderUniforms, bvh_root_index) == 108);
	static_assert(offsetof(PlanetRenderUniforms, raycast_width) == 112);
	static_assert(offsetof(PlanetRenderUniforms, raycast_height) == 116);
	static_assert(offsetof(PlanetRenderUniforms, base_voxel_step) == 120);
	static_assert(offsetof(PlanetRenderUniforms, base_lod) == 124);
	static_assert(offsetof(PlanetRenderUniforms, lod_window_coverage) == 128);

	/// @brief Builds the camera and BVH uniforms for a raycast frame.
	class RaycastUniformLoader
	{
	public:
		static void load(const PlanetRenderSelector& planet_selector, uint32 framebuffer_width,
			uint32 framebuffer_height,
			uint32 raycast_width, uint32 raycast_height, int32 bvh_root_index,
			const glm::vec3& bvh_camera_position, PlanetRenderUniforms& uniforms);
	};
}

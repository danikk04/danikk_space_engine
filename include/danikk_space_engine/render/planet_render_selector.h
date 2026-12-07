#pragma once

#include <danikk_space_engine/id.h>
#include <danikk_space_engine/render/planet_lod_window_manager.h>

namespace danikk_space_engine
{
	/// @brief Selects the planet under the camera and coordinates its terrain LOD streaming.
	class PlanetRenderSelector
	{
		PlanetLodWindowManager lod_window_manager; ///< Owns active LOD windows, their generator, and chunk cache.
		PlanetId sampled_planet_id; ///< Planet currently selected for volume streaming.
		int sampled_base_lod; ///< Lowest-resolution index selected from camera altitude.
		glm::dvec3 sampled_camera_position; ///< Camera position in selected planet-local coordinates.
		double sampled_camera_height; ///< Camera height relative to the selected terrain surface.
		uint64 sampled_terrain_revision; ///< Terrain edit revision requested by the current windows.
		bool has_render_target; ///< True while the camera is associated with a planet.

		friend PlanetRenderSelector& getPlanetRenderSelector();
		friend class RaycastRenderer;
		friend class RaycastUniformLoader;
		PlanetRenderSelector();
		PlanetRenderSelector(const PlanetRenderSelector&) = delete;
		PlanetRenderSelector& operator=(const PlanetRenderSelector&) = delete;

		static int targetBaseLod(double height, int maximum_lod);

	public:
		void shutdown();
		void tick();
		PlanetLodWindowManager& getLodWindowManager();
		const PlanetLodWindowManager& getLodWindowManager() const;
	};

	PlanetRenderSelector& getPlanetRenderSelector();
}

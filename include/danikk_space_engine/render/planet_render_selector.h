#pragma once

#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	/// @brief Selects the planet under the camera and coordinates its terrain LOD streaming.
	class PlanetRenderSelector
	{
		PlanetId sampled_planet_id; ///< Planet currently selected for volume streaming.
		int sampled_base_lod; ///< Lowest-resolution index selected from camera altitude.
		glm::dvec3 sampled_camera_position; ///< Camera position in selected planet-local coordinates.
		double sampled_camera_height; ///< Camera height relative to the selected terrain surface.
		uint64 sampled_terrain_revision; ///< Terrain edit revision requested by the current windows.
		bool has_render_target; ///< True while the camera is associated with a planet.

		friend PlanetRenderSelector& getPlanetRenderSelector();
		PlanetRenderSelector();
		PlanetRenderSelector(const PlanetRenderSelector&) = delete;
		PlanetRenderSelector& operator=(const PlanetRenderSelector&) = delete;

		static int targetBaseLod(double height, int maximum_lod);

	public:
		void shutdown();
		void tick();
		PlanetId getSampledPlanetId() const;
		int getSampledBaseLod() const;
		const glm::dvec3& getSampledCameraPosition() const;
		double getSampledCameraHeight() const;
		bool hasRenderTarget() const;
	};

	PlanetRenderSelector& getPlanetRenderSelector();
}

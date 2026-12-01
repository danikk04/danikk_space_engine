#pragma once

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	class ControllerSystem;

	/** @brief Formats the active action and its current placement settings for the GUI. */
	String getWorldActionInfo(const ControllerSystem& controller);
	/** @brief Writes runtime, camera, and nearest-planet diagnostics into the debug overlay. */
	void writeWorldDebugInfo(const void* source, String& text);
	/** @brief Writes the selected allied-unit count and average health into its panel. */
	void writeSelectedUnits(const void* source, String& text);
	/** @brief Reports whether the selected-unit panel should be visible. */
	bool hasSelectedUnits(const void* source);
	/** @brief Reads camera orientation and projection settings for catalog previews. */
	void readPreviewCamera(const void* source, vec3& front, vec3& up, float& vertical_fov_degrees);
}

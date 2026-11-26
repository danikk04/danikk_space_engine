#pragma once

#include <danikk_space_engine/gui/gui.h>

namespace danikk_space_engine
{
	/** @brief Draws the miniature associated with one world-action catalog entry. */
	void drawWorldActionCatalogPreview(const vec3& camera_front, const vec3& camera_up,
		float vertical_fov_degrees, WorldActionId entry_id,
		const vec2& cell_position, const vec2& cell_size);
	void drawCubeCatalogEffect(const vec3&, const vec3&, float, const vec2&, const vec2&);
	void drawSlopeCatalogEffect(const vec3&, const vec3&, float, const vec2&, const vec2&);
}

#pragma once

#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/data.h>

namespace danikk_space_engine
{
	/** @brief GUI registry state, styling, and live bindings hidden behind GUIRegistry's implementation. */
	struct GUIRegistryImpl
	{
		gui_detail::MessageLog message_log;
		gui_detail::DebugOverlay debug_overlay;
		gui_detail::Hotbar hotbar;
		gui_detail::SelectedUnitsPanel selected_units;
		gui_detail::WorldActionCatalogWindow world_action_catalog;
		gui_detail::HelpOverlay help_overlay;
		gui_detail::SharedStyles shared_styles;
		GUIElementId world_action_info_panel = no_gui_element;
		GUIElementId world_action_info_label = no_gui_element;
	};

	/** @brief Draws the miniature associated with one world-action catalog entry. */
	void drawWorldActionCatalogPreview(const vec3& camera_front, const vec3& camera_up,
		float vertical_fov_degrees, WorldActionId entry_id,
		const vec2& cell_position, const vec2& cell_size);
	void drawCubeCatalogEffect(const vec3&, const vec3&, float, const vec2&, const vec2&);
	void drawSlopeCatalogEffect(const vec3&, const vec3&, float, const vec2&, const vec2&);
}

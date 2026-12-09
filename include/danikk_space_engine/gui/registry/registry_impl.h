#pragma once

#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/data.h>

namespace danikk_space_engine
{
	/// @brief GUI registry state, styling, and live bindings hidden behind GUIRegistry's implementation.
	struct GUIRegistryImpl
	{
		gui_detail::MessageLog message_log;
		gui_detail::DebugOverlay debug_overlay;
		gui_detail::Hotbar hotbar;
		gui_detail::SelectedUnitsPanel selected_units;
		gui_detail::WorldActionCatalogWindow world_action_catalog;
		gui_detail::HelpOverlay help_overlay;
		gui_detail::ProfilerWindow profiler_window;
		gui_detail::SharedStyles shared_styles;
		GUIElementId world_action_info_panel = no_gui_element;
		GUIElementId world_action_info_label = no_gui_element;
	};

}

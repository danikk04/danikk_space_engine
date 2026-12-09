#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/registry_impl.h>
#include <danikk_space_engine/gui/system/gui.h>

namespace danikk_space_engine
{
	void GUIRegistry::compose()
	{
		GUISystem& gui_system = getGUISystem();
		gui_system.addChild(gui_root_id, data->debug_overlay.label);
		gui_system.addChild(gui_root_id, data->selected_units.panel);
		gui_system.addChild(gui_root_id, data->world_action_info_panel);
		gui_system.addChild(data->world_action_info_panel, data->world_action_info_label);
		gui_system.addChild(gui_root_id, data->hotbar.grid);
		gui_system.addChild(gui_root_id, data->world_action_catalog.panel);
		gui_system.addChild(data->world_action_catalog.panel, data->world_action_catalog.category_grid);
		gui_system.addChild(data->world_action_catalog.panel, data->world_action_catalog.item_grid);
		gui_system.addChild(data->world_action_catalog.panel, data->world_action_catalog.close_button);
		gui_system.addChild(data->world_action_catalog.close_button, data->world_action_catalog.close_label);
		gui_system.addChild(gui_root_id, data->message_log.label);
		gui_system.addChild(gui_root_id, data->help_overlay.panel);
		gui_system.addChild(gui_root_id, data->profiler_window.panel);
		gui_system.addChild(data->profiler_window.panel, data->profiler_window.title);
		gui_system.addChild(data->profiler_window.panel, data->profiler_window.tabs);
		gui_system.addChild(data->profiler_window.panel, data->profiler_window.load_bar);
		gui_system.addChild(data->profiler_window.panel, data->profiler_window.function_list);
	}
}

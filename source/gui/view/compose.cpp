#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/gui/view/gui_internal.h>
#include <danikk_space_engine/gui/engine/gui.h>

namespace danikk_space_engine
{
	void GUI::compose()
	{
		GUISystem& gui_system = getGUISystem();
		gui_system.addChild(gui_root_id, data->debug_overlay.label);
		gui_system.addChild(gui_root_id, data->selected_units.panel);
		gui_system.addChild(gui_root_id, data->world_action_info_panel);
		gui_system.addChild(data->world_action_info_panel, data->world_action_info_label);
		for(GUIElementId slot_id : data->hotbar.slots)
		{
			gui_system.addChild(gui_root_id, slot_id);
		}
		for(uint32 index = 0; index < gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count; ++index)
		{
			gui_system.addChild(data->hotbar.slots[index], data->hotbar.slot_labels[index]);
			gui_system.addChild(data->hotbar.slots[index], data->hotbar.item_labels[index]);
		}
		gui_system.addChild(gui_root_id, data->world_action_catalog.panel);
		gui_system.addChild(data->world_action_catalog.panel, data->world_action_catalog.close_button);
		gui_system.addChild(data->world_action_catalog.close_button, data->world_action_catalog.close_label);
		for(uint32 index = 0; index < data->world_action_catalog.category_buttons.size(); ++index)
		{
			gui_system.addChild(data->world_action_catalog.panel, data->world_action_catalog.category_buttons[index]);
			gui_system.addChild(data->world_action_catalog.category_buttons[index], data->world_action_catalog.category_labels[index]);
		}
		for(uint32 index = 0; index < data->world_action_catalog.item_buttons.size(); ++index)
		{
			gui_system.addChild(data->world_action_catalog.panel, data->world_action_catalog.item_buttons[index]);
			gui_system.addChild(data->world_action_catalog.item_buttons[index], data->world_action_catalog.item_labels[index]);
		}
		gui_system.addChild(gui_root_id, data->message_log.label);
		gui_system.addChild(gui_root_id, data->help_overlay.panel);
	}
}

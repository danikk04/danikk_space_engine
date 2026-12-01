#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/gui/view/gui_internal.h>

namespace danikk_space_engine
{

	/** @copydoc GUI::compose */
	void GUI::compose()
	{
		gui_root.addChild(data->debug_overlay.label);
		gui_root.addChild(data->selected_units.panel);
		gui_root.addChild(data->world_action_info_panel);
		data->world_action_info_panel.addChild(data->world_action_info_label);
		for(GUIElement& slot : data->hotbar.slots)
		{
			gui_root.addChild(slot);
		}
		for(uint32 index = 0; index < gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count; ++index)
		{
			data->hotbar.slots[index].addChild(data->hotbar.slot_labels[index]);
			data->hotbar.slots[index].addChild(data->hotbar.item_labels[index]);
		}
		gui_root.addChild(data->world_action_catalog.panel);
		data->world_action_catalog.panel.addChild(data->world_action_catalog.close_button);
		data->world_action_catalog.close_button.addChild(data->world_action_catalog.close_label);
		for(uint32 index = 0; index < data->world_action_catalog.category_buttons.size(); ++index)
		{
			data->world_action_catalog.panel.addChild(data->world_action_catalog.category_buttons[index]);
			data->world_action_catalog.category_buttons[index].addChild(data->world_action_catalog.category_labels[index]);
		}
		for(uint32 index = 0; index < data->world_action_catalog.item_buttons.size(); ++index)
		{
			data->world_action_catalog.panel.addChild(data->world_action_catalog.item_buttons[index]);
			data->world_action_catalog.item_buttons[index].addChild(data->world_action_catalog.item_labels[index]);
		}
		gui_root.addChild(data->message_log.label);
		gui_root.addChild(data->help_overlay.panel);
	}
}

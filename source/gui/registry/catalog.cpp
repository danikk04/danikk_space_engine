#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/registry_impl.h>
#include <danikk_space_engine/gui/system/gui.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/world_action/system.h>
#include <danikk_space_engine/core/input.h>

namespace danikk_space_engine
{
	void GUIRegistry::refreshWorldActionCatalog()
	{
		GUIGridData& category_grid = getGUISystem().getGrid(data->world_action_catalog.category_grid);
		category_grid.selected_index = data->world_action_catalog.selected_category;
		GUIGridData& item_grid = getGUISystem().getGrid(data->world_action_catalog.item_grid);
		item_grid.item_count = WorldActionSystem::getActionCount(data->world_action_catalog.selected_category);
		const uint32 selected_slot = data->hotbar.selected_slot_source == nullptr ? 0 : *data->hotbar.selected_slot_source;
		const WorldActionId selected_entry_id = data->hotbar.entry_ids_source == nullptr
			|| selected_slot >= gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count
			? no_world_action : data->hotbar.entry_ids_source[selected_slot];
		item_grid.selected_index = UINT32_MAX;
		for(uint32 index = 0; index < item_grid.item_count; ++index)
		{
			const WorldActionId entry_id = WorldActionSystem::getActionId(data->world_action_catalog.selected_category, index);
			if(entry_id == selected_entry_id)
			{
				item_grid.selected_index = index;
				break;
			}
		}
	}

	void GUIRegistry::selectHotbarCell(uint32 index)
	{
		if(data->hotbar.catalog_open_source != nullptr && *data->hotbar.catalog_open_source)
		{
			getControllerSystem().selectHotbarSlot(index);
			refreshWorldActionCatalog();
		}
	}

	void GUIRegistry::selectWorldActionCategory(uint32 index)
	{
		if(index < WorldActionSystem::getCategoryCount())
		{
			data->world_action_catalog.selected_category = index;
			refreshWorldActionCatalog();
		}
	}

	void GUIRegistry::selectWorldActionItem(uint32 index)
	{
		if(index >= WorldActionSystem::getActionCount(data->world_action_catalog.selected_category))
		{
			return;
		}
		getControllerSystem().selectWorldAction(
			WorldActionSystem::getActionId(data->world_action_catalog.selected_category, index));
		closeWorldActionCatalog();
		refreshWorldActionCatalog();
	}

	void GUIRegistry::closeWorldActionCatalog()
	{
		if(data->hotbar.catalog_open_source != nullptr)
		{
			*data->hotbar.catalog_open_source = false;
		}
		getGUISystem().getElement(data->world_action_catalog.panel).flags.set(GUIElementFlags::visible, false);
		getInputController().setCursorCaptured(true);
	}
}

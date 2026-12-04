#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/registry_impl.h>
#include <danikk_space_engine/gui/system/gui.h>
#include <danikk_space_engine/systems/localization/system.h>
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

	void GUIRegistry::drawHotbarCell(uint32 index, vec2 position, vec2 size)
	{
		const uint32 selected_slot = data->hotbar.selected_slot_source == nullptr ? 0 : *data->hotbar.selected_slot_source;
		const GUIRectangleData background{
			&data->hotbar.slot_fill_style,
			index == selected_slot ? &data->hotbar.selected_slot_border_style : &data->hotbar.slot_border_style};
		getGUISystem().drawRectangle(background, position, size);
		String shortcut;
		const uint32 row = index / gui_detail::Hotbar::column_count;
		if(row == 1)
		{
			shortcut.append(getLocalizationSystem().getText(LocalizationTextId::hotbar_shift_modifier));
			shortcut << '\n';
		}
		else if(row == 2)
		{
			shortcut.append(getLocalizationSystem().getText(LocalizationTextId::hotbar_control_modifier));
			shortcut << '\n';
		}
		shortcut << "1234567890-+"[index % gui_detail::Hotbar::column_count];
		getGUISystem().drawText(shortcut, position + vec2(5.0f), size, data->hotbar.slot_text_style);
		if(data->hotbar.entry_ids_source != nullptr)
		{
			const WorldActionId action_id = data->hotbar.entry_ids_source[index];
			if(action_id != no_world_action)
			{
				String label;
				label.append(getLocalizationSystem().getText(WorldActionSystem::getAction(action_id).text_id));
				getGUISystem().drawText(label, position + vec2(0.0f, glm::max(0.0f, size.y - 28.0f)),
					vec2(size.x, glm::min(size.y, 25.0f)), data->hotbar.item_text_style);
			}
		}
	}

	void GUIRegistry::drawWorldActionCategoryCell(uint32 index, vec2 position, vec2 size)
	{
		const GUIGridData& grid = getGUISystem().getGrid(data->world_action_catalog.category_grid);
		const GUIRectangleData background{
			index == grid.selected_index ? &data->shared_styles.selected_button_fill : &data->shared_styles.button_fill,
			&data->shared_styles.border};
		getGUISystem().drawRectangle(background, position, size);
		String label;
		label.append(getLocalizationSystem().getText(WorldActionSystem::getCategory(index).text_id));
		getGUISystem().drawText(label, position, size, data->world_action_catalog.text_style);
	}

	void GUIRegistry::drawWorldActionItemCell(uint32 index, vec2 position, vec2 size)
	{
		if(index >= WorldActionSystem::getActionCount(data->world_action_catalog.selected_category))
		{
			return;
		}
		const GUIGridData& grid = getGUISystem().getGrid(data->world_action_catalog.item_grid);
		const GUIRectangleData background{
			index == grid.selected_index ? &data->shared_styles.selected_button_fill : &data->shared_styles.button_fill,
			&data->shared_styles.border};
		getGUISystem().drawRectangle(background, position, size);
		const WorldActionId action_id = WorldActionSystem::getActionId(data->world_action_catalog.selected_category, index);
		String label;
		label.append(getLocalizationSystem().getText(WorldActionSystem::getAction(action_id).text_id));
		getGUISystem().drawText(label, position + vec2(0.0f, glm::max(0.0f, size.y - 28.0f)),
			vec2(size.x, glm::min(size.y, 25.0f)), data->hotbar.item_text_style);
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

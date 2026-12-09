#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/registry_impl.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_framework/glm.h>
#include <functional>
#include <cmath>

namespace danikk_space_engine
{
	constexpr float hotbar_slot_height = 76.0f;
	constexpr float hotbar_slot_gap = 5.0f;
	constexpr float hotbar_bottom_margin = 27.0f;

	void GUIRegistry::define()
	{
		GUISystem& gui_system = getGUISystem();
		data->message_log.label = gui_system.createElement(GUIElementType::text);
		data->debug_overlay.label = gui_system.createElement(GUIElementType::text);
		data->selected_units.panel = gui_system.createElement(GUIElementType::rectangle);
		data->selected_units.label = gui_system.createElement(GUIElementType::text);
		data->world_action_info_panel = gui_system.createElement(GUIElementType::rectangle);
		data->world_action_info_label = gui_system.createElement(GUIElementType::text);
		data->help_overlay.panel = gui_system.createElement(GUIElementType::rectangle);
		data->profiler_window.panel = gui_system.createElement(GUIElementType::rectangle);
		data->profiler_window.title = gui_system.createElement(GUIElementType::text);
		data->profiler_window.tabs = gui_system.createElement(GUIElementType::grid);
		data->profiler_window.load_bar = gui_system.createElement(GUIElementType::grid);
		data->profiler_window.function_list = gui_system.createElement(GUIElementType::grid);
		const GUIElementId help_text_id = gui_system.createElement(GUIElementType::text);
		data->hotbar.grid = gui_system.createElement(GUIElementType::grid);
		data->world_action_catalog.panel = gui_system.createElement();
		data->world_action_catalog.category_grid = gui_system.createElement(GUIElementType::grid);
		data->world_action_catalog.item_grid = gui_system.createElement(GUIElementType::grid);
		data->world_action_catalog.close_button = gui_system.createElement(GUIElementType::rectangle);
		data->world_action_catalog.close_label = gui_system.createElement(GUIElementType::text);

		data->message_log.text_style.anchor = TextAnchor::multiline;
		data->message_log.text_style.char_height_px = 15.0f;
		data->message_log.text_style.char_width_px = 17.0f;
		data->message_log.text_style.color = vec4(0.92f, 0.93f, 0.94f, 1.0f);
		data->message_log.text_style.max_char_count = 512;
		gui_system.getElement(data->message_log.label).anchor = GUIAnchor::top_right;
		gui_system.getElement(data->message_log.label).offset_px = vec2(27.0f, 27.0f);
		gui_system.getText(data->message_log.label).style = &data->message_log.text_style;
		gui_system.getElement(data->message_log.label).name = "player_messages";
		gui_system.getElement(data->message_log.label).flags.set(GUIElementFlags::visible, false);

		data->debug_overlay.text_style.anchor = TextAnchor::multiline;
		data->debug_overlay.text_style.char_height_px = 15.0f;
		data->debug_overlay.text_style.char_width_px = 27.0f;

		gui_system.getElement(data->debug_overlay.label).anchor = GUIAnchor::top_left;
		gui_system.getText(data->debug_overlay.label).style = &data->debug_overlay.text_style;
		gui_system.getElement(data->debug_overlay.label).offset_px = vec2(0.0f);
		gui_system.getElement(data->debug_overlay.label).name = "debug_info_label";
		gui_system.getElement(data->debug_overlay.label).flags.set(GUIElementFlags::visible, false);

		data->hotbar.slot_fill_style.color = vec4(0.20f, 0.21f, 0.22f, 1.0f);

		data->hotbar.slot_border_style.color = vec4(0.48f, 0.49f, 0.50f, 1.0f);
		data->hotbar.slot_border_style.width_px = vec2(2.0f);

		data->hotbar.selected_slot_border_style.color = vec4(0.78f, 0.79f, 0.80f, 1.0f);
		data->hotbar.selected_slot_border_style.width_px = vec2(3.0f);

		data->hotbar.slot_text_style.anchor = TextAnchor::multiline;
		data->hotbar.slot_text_style.char_width_px = 10.0f;
		data->hotbar.slot_text_style.char_height_px = 11.0f;
		data->hotbar.slot_text_style.color = vec4(0.78f, 0.79f, 0.80f, 1.0f);

		data->hotbar.item_text_style.anchor = TextAnchor::center;
		data->hotbar.item_text_style.char_width_px = 8.0f;
		data->hotbar.item_text_style.char_height_px = 8.0f;
		data->hotbar.item_text_style.color = vec4(0.88f, 0.89f, 0.90f, 1.0f);

		data->selected_units.text_style.anchor = TextAnchor::multiline;
		data->selected_units.text_style.char_width_px = 15.0f;
		data->selected_units.text_style.char_height_px = 15.0f;
		data->selected_units.text_style.color = vec4(0.88f, 0.89f, 0.90f, 1.0f);

		data->shared_styles.panel_fill.color = vec4(0.12f, 0.13f, 0.14f, 0.97f);

		data->shared_styles.button_fill.color = vec4(0.20f, 0.21f, 0.22f, 1.0f);

		data->shared_styles.selected_button_fill.color = vec4(0.32f, 0.34f, 0.36f, 1.0f);

		data->shared_styles.border.color = vec4(0.46f, 0.48f, 0.50f, 1.0f);
		data->shared_styles.border.width_px = vec2(2.0f);

		data->profiler_window.panel_style.color = vec4(0.035f, 0.045f, 0.06f, 0.98f);
		data->profiler_window.tab_style.color = vec4(0.13f, 0.15f, 0.18f, 1.0f);
		data->profiler_window.selected_tab_style.color = vec4(0.22f, 0.29f, 0.36f, 1.0f);
		data->profiler_window.load_bar_background_style.color = vec4(0.08f, 0.09f, 0.11f, 1.0f);
		data->profiler_window.title_text_style.anchor = TextAnchor::multiline;
		data->profiler_window.title_text_style.char_width_px = 11.0f;
		data->profiler_window.title_text_style.char_height_px = 18.0f;
		data->profiler_window.title_text_style.color = vec4(0.94f, 0.95f, 0.97f, 1.0f);
		data->profiler_window.tab_text_style.anchor = TextAnchor::center;
		data->profiler_window.tab_text_style.char_width_px = 10.0f;
		data->profiler_window.tab_text_style.char_height_px = 16.0f;
		data->profiler_window.tab_text_style.color = vec4(0.90f, 0.92f, 0.95f, 1.0f);
		data->profiler_window.function_text_style.anchor = TextAnchor::multiline;
		data->profiler_window.function_text_style.char_width_px = 9.0f;
		data->profiler_window.function_text_style.char_height_px = 17.0f;
		data->profiler_window.function_text_style.color = vec4(0.84f, 0.87f, 0.90f, 1.0f);
		gui_system.getRectangle(data->profiler_window.panel).draw_style = &data->profiler_window.panel_style;
		gui_system.getRectangle(data->profiler_window.panel).border_draw_style = &data->shared_styles.border;
		gui_system.getElement(data->profiler_window.panel).name = "profiler_window";
		gui_system.getElement(data->profiler_window.panel).flags.set(GUIElementFlags::visible, false);
		gui_system.getText(data->profiler_window.title).text = "PROFILER  F3+P: CLOSE";
		gui_system.getText(data->profiler_window.title).style = &data->profiler_window.title_text_style;
		gui_system.getElement(data->profiler_window.title).name = "profiler_title";
		gui_system.getGrid(data->profiler_window.tabs).column_count = 4;
		gui_system.getGrid(data->profiler_window.tabs).draw_cell = std::bind(&GUIRegistry::drawProfilerTabCell, this,
			std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
		gui_system.getGrid(data->profiler_window.tabs).on_cell_click = std::bind(&GUIRegistry::selectProfilerTab, this,
			std::placeholders::_1);
		gui_system.getGrid(data->profiler_window.load_bar).column_count = 1;
		gui_system.getGrid(data->profiler_window.load_bar).item_count = 1;
		gui_system.getGrid(data->profiler_window.load_bar).draw_cell = std::bind(&GUIRegistry::drawProfilerLoadBar, this,
			std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
		gui_system.getGrid(data->profiler_window.function_list).column_count = 1;
		gui_system.getGrid(data->profiler_window.function_list).draw_cell = std::bind(&GUIRegistry::drawProfilerFunctionCell, this,
			std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);

		gui_system.getElement(data->world_action_info_panel).anchor = GUIAnchor::center;
		gui_system.getElement(data->world_action_info_panel).offset_px = vec2(0.0f, -97.0f);
		gui_system.getRectangle(data->world_action_info_panel).draw_style = &data->shared_styles.panel_fill;
		gui_system.getRectangle(data->world_action_info_panel).border_draw_style = &data->shared_styles.border;
		gui_system.getElement(data->world_action_info_panel).name = "world_action_info_panel";
		gui_system.getElement(data->world_action_info_panel).flags.set(GUIElementFlags::visible, false);
		gui_system.getElement(data->world_action_info_label).anchor = GUIAnchor::center;
		gui_system.getText(data->world_action_info_label).style = &data->selected_units.text_style;
		gui_system.getElement(data->world_action_info_label).name = "world_action_info_label";

		data->help_overlay.text_style.anchor = TextAnchor::multiline;
		data->help_overlay.text_style.char_width_px = 19.0f;
		data->help_overlay.text_style.char_height_px = 22.0f;
		data->help_overlay.text_style.color = vec4(0.92f, 0.93f, 0.94f, 1.0f);
		data->help_overlay.text_style.max_char_count = 2048;
		gui_system.getElement(data->help_overlay.panel).anchor = GUIAnchor::top_left;
		gui_system.getText(help_text_id).text = getLocalizationSystem().getText(LocalizationTextId::help_controls);
		gui_system.getText(help_text_id).style = &data->help_overlay.text_style;
		gui_system.getElement(help_text_id).name = "help_controls_text";
		gui_system.getRectangle(data->help_overlay.panel).draw_style = &data->shared_styles.panel_fill;
		gui_system.getRectangle(data->help_overlay.panel).border_draw_style = &data->shared_styles.border;
		gui_system.getElement(data->help_overlay.panel).name = "help_controls_overlay";
		gui_system.getElement(data->help_overlay.panel).flags.set(GUIElementFlags::visible, false);
		gui_system.addChild(data->help_overlay.panel, help_text_id);

		data->world_action_catalog.text_style.anchor = TextAnchor::center;
		data->world_action_catalog.text_style.char_width_px = 17.0f;
		data->world_action_catalog.text_style.char_height_px = 17.0f;
		data->world_action_catalog.text_style.color = vec4(0.84f, 0.85f, 0.86f, 1.0f);
		gui_system.getElement(data->world_action_catalog.panel).name = "world_action_catalog_panel";
		gui_system.getElement(data->world_action_catalog.panel).flags.set(GUIElementFlags::visible, false);

		GUIElementData& hotbar_element = gui_system.getElement(data->hotbar.grid);
		hotbar_element.anchor = GUIAnchor::down;
		hotbar_element.name = "hotbar_grid";
		GUIGridData& hotbar_grid = gui_system.getGrid(data->hotbar.grid);
		hotbar_grid.column_count = gui_detail::Hotbar::column_count;
		hotbar_grid.item_count = gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count;
		hotbar_grid.draw_cell = std::bind(&GUIRegistry::drawHotbarCell, this,
			std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
		hotbar_grid.on_cell_click = std::bind(&GUIRegistry::selectHotbarCell, this, std::placeholders::_1);

		gui_system.getRectangle(data->selected_units.panel).draw_style = &data->shared_styles.panel_fill;
		gui_system.getRectangle(data->selected_units.panel).border_draw_style = &data->shared_styles.border;
		gui_system.getElement(data->selected_units.panel).anchor = GUIAnchor::down_left;
		gui_system.getElement(data->selected_units.panel).name = "selected_units_panel";
		gui_system.getElement(data->selected_units.panel).flags.set(GUIElementFlags::visible, false);
		gui_system.getElement(data->selected_units.label).anchor = GUIAnchor::center;
		gui_system.getText(data->selected_units.label).style = &data->selected_units.text_style;
		gui_system.getElement(data->selected_units.label).name = "selected_units_summary";
		gui_system.addChild(data->selected_units.panel, data->selected_units.label);

		GUIElementData& category_element = gui_system.getElement(data->world_action_catalog.category_grid);
		category_element.anchor = GUIAnchor::down;
		category_element.name = "world_action_catalog_categories";
		GUIGridData& category_grid = gui_system.getGrid(data->world_action_catalog.category_grid);
		category_grid.column_count = WorldActionSystem::getCategoryCount();
		category_grid.item_count = WorldActionSystem::getCategoryCount();
		category_grid.draw_cell = std::bind(&GUIRegistry::drawWorldActionCategoryCell, this,
			std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
		category_grid.on_cell_click = std::bind(&GUIRegistry::selectWorldActionCategory, this, std::placeholders::_1);

		GUIElementData& item_element = gui_system.getElement(data->world_action_catalog.item_grid);
		item_element.anchor = GUIAnchor::down;
		item_element.name = "world_action_catalog_items";
		GUIGridData& item_grid = gui_system.getGrid(data->world_action_catalog.item_grid);
		item_grid.column_count = gui_detail::Hotbar::column_count;
		item_grid.item_count = WorldActionSystem::getActionCount(data->world_action_catalog.selected_category);
		item_grid.draw_cell = std::bind(&GUIRegistry::drawWorldActionItemCell, this,
			std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
		item_grid.on_cell_click = std::bind(&GUIRegistry::selectWorldActionItem, this, std::placeholders::_1);

		gui_system.getElement(data->world_action_catalog.close_button).anchor = GUIAnchor::down;
		gui_system.getRectangle(data->world_action_catalog.close_button).draw_style = &data->shared_styles.button_fill;
		gui_system.getRectangle(data->world_action_catalog.close_button).border_draw_style = &data->shared_styles.border;
		gui_system.getElement(data->world_action_catalog.close_button).name = "world_action_catalog_close";
		gui_system.getElement(data->world_action_catalog.close_button).on_click = std::bind(&GUIRegistry::closeWorldActionCatalog, this);
		gui_system.getElement(data->world_action_catalog.close_label).anchor = GUIAnchor::center;
		gui_system.getText(data->world_action_catalog.close_label).text = getLocalizationSystem().getText(LocalizationTextId::catalog_close_button);
		gui_system.getText(data->world_action_catalog.close_label).style = &data->world_action_catalog.text_style;
	}

	void GUIRegistry::layout()
	{
		GUISystem& gui_system = getGUISystem();
		const vec2 window_size(getWindow().getWindowSize());
		const vec2 profiler_size(glm::max(0.0f, glm::min(1040.0f, window_size.x - 24.0f)),
			glm::max(0.0f, glm::min(720.0f, window_size.y - 24.0f)));
		GUIElementData& profiler_panel = gui_system.getElement(data->profiler_window.panel);
		profiler_panel.size_px = profiler_size;
		GUIElementData& profiler_title = gui_system.getElement(data->profiler_window.title);
		profiler_title.offset_px = vec2(24.0f, 16.0f);
		profiler_title.size_px = vec2(glm::max(0.0f, profiler_size.x - 48.0f), 24.0f);
		GUIElementData& profiler_tabs = gui_system.getElement(data->profiler_window.tabs);
		profiler_tabs.offset_px = vec2(24.0f, 52.0f);
		profiler_tabs.size_px = vec2(glm::max(0.0f, profiler_size.x - 48.0f), 30.0f);
		gui_system.getGrid(data->profiler_window.tabs).cell_size_px = vec2(150.0f, 28.0f);
		gui_system.getGrid(data->profiler_window.tabs).cell_gap_px = vec2(8.0f, 0.0f);
		GUIElementData& profiler_bar = gui_system.getElement(data->profiler_window.load_bar);
		profiler_bar.offset_px = vec2(24.0f, 98.0f);
		profiler_bar.size_px = vec2(glm::max(0.0f, profiler_size.x - 48.0f), 28.0f);
		gui_system.getGrid(data->profiler_window.load_bar).cell_size_px = profiler_bar.size_px;
		GUIElementData& profiler_functions = gui_system.getElement(data->profiler_window.function_list);
		profiler_functions.offset_px = vec2(24.0f, 142.0f);
		profiler_functions.size_px = vec2(glm::max(0.0f, profiler_size.x - 48.0f),
			glm::max(0.0f, profiler_size.y - 166.0f));
		gui_system.getGrid(data->profiler_window.function_list).cell_size_px = vec2(profiler_functions.size_px.x, 22.0f);
		gui_system.getGrid(data->profiler_window.function_list).cell_gap_px = vec2(0.0f, 2.0f);
		data->profiler_window.visible_function_count = static_cast<uint32>(
			glm::max(1.0f, std::floor(profiler_functions.size_px.y / 24.0f)));
		GUIElementData& help_panel = gui_system.getElement(data->help_overlay.panel);
		if(help_panel.size_px == window_size)
		{
			return;
		}
		help_panel.size_px = window_size;
		gui_system.getElement(help_panel.child_ids[0]).size_px = window_size;
		gui_system.getElement(data->world_action_catalog.panel).size_px = window_size;
		gui_system.getElement(data->message_log.label).size_px = vec2(690.0f, 648.0f);
		gui_system.getElement(data->debug_overlay.label).size_px = vec2(768.0f, 324.0f);
		gui_system.getElement(data->world_action_info_panel).size_px.x = glm::min(690.0f, window_size.x);
		gui_system.getElement(data->world_action_info_label).size_px.x = glm::max(0.0f,
			gui_system.getElement(data->world_action_info_panel).size_px.x - 20.0f);

		constexpr uint32 columns = gui_detail::Hotbar::column_count;
		constexpr uint32 hotbar_rows = gui_detail::Hotbar::row_count;
		const uint32 catalog_rows = (WorldActionSystem::getActionCount() + columns - 1) / columns;
		const float slot_size = glm::max(0.0f, glm::min(hotbar_slot_height,
			(window_size.x - (columns - 1) * hotbar_slot_gap) / columns));
		const float step = slot_size + hotbar_slot_gap;
		const float hotbar_width = columns * step - hotbar_slot_gap;
		const float hotbar_height = hotbar_rows * step - hotbar_slot_gap;
		const float catalog_bottom = hotbar_bottom_margin + hotbar_rows * step;
		const float tabs_bottom = catalog_bottom + catalog_rows * step;
		const vec2 tab_size(slot_size * 2.0f + hotbar_slot_gap, slot_size * 0.5f);
		const float tabs_width = WorldActionSystem::getCategoryCount() * (tab_size.x + hotbar_slot_gap) - hotbar_slot_gap;

		GUIElementData& hotbar = gui_system.getElement(data->hotbar.grid);
		hotbar.offset_px = vec2(0.0f, hotbar_bottom_margin);
		hotbar.size_px = vec2(hotbar_width, hotbar_height);
		gui_system.getGrid(data->hotbar.grid).cell_size_px = vec2(slot_size);
		gui_system.getGrid(data->hotbar.grid).cell_gap_px = vec2(hotbar_slot_gap);

		GUIElementData& units = gui_system.getElement(data->selected_units.panel);
		units.offset_px = vec2(hotbar_bottom_margin);
		units.size_px = vec2(glm::max(0.0f, (window_size.x - hotbar_width) * 0.5f - hotbar_slot_gap - hotbar_bottom_margin), hotbar_height);
		gui_system.getElement(data->selected_units.label).size_px = glm::max(vec2(0.0f), units.size_px - vec2(20.0f));

		GUIElementData& tabs = gui_system.getElement(data->world_action_catalog.category_grid);
		tabs.offset_px = vec2((tabs_width - hotbar_width) * 0.5f, tabs_bottom);
		tabs.size_px = vec2(tabs_width, tab_size.y);
		gui_system.getGrid(data->world_action_catalog.category_grid).cell_size_px = tab_size;
		gui_system.getGrid(data->world_action_catalog.category_grid).cell_gap_px = vec2(hotbar_slot_gap, 0.0f);

		GUIElementData& items = gui_system.getElement(data->world_action_catalog.item_grid);
		items.offset_px = vec2(0.0f, catalog_bottom);
		items.size_px = vec2(hotbar_width, glm::max(0.0f, catalog_rows * step - hotbar_slot_gap));
		gui_system.getGrid(data->world_action_catalog.item_grid).cell_size_px = vec2(slot_size);
		gui_system.getGrid(data->world_action_catalog.item_grid).cell_gap_px = vec2(hotbar_slot_gap);

		GUIElementData& close = gui_system.getElement(data->world_action_catalog.close_button);
		close.offset_px = vec2((columns - 1) * 0.5f * step, tabs_bottom);
		close.size_px = vec2(slot_size, tab_size.y);
		gui_system.getElement(data->world_action_catalog.close_label).size_px = close.size_px;
	}
}

#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/registry_impl.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_framework/glm.h>
#include <functional>

namespace danikk_space_engine
{
	namespace
	{
		constexpr float hotbar_slot_height = 0.070f;
		constexpr float hotbar_slot_gap = 0.0045f;
		constexpr float hotbar_bottom_margin = 0.025f;
	}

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
		const GUIElementId help_text_id = gui_system.createElement(GUIElementType::text);
		data->hotbar.grid = gui_system.createElement(GUIElementType::grid);
		data->world_action_catalog.panel = gui_system.createElement();
		data->world_action_catalog.category_grid = gui_system.createElement(GUIElementType::grid);
		data->world_action_catalog.item_grid = gui_system.createElement(GUIElementType::grid);
		data->world_action_catalog.close_button = gui_system.createElement(GUIElementType::rectangle);
		data->world_action_catalog.close_label = gui_system.createElement(GUIElementType::text);

		data->message_log.text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->message_log.text_style.font = &getStaticAssetCollection().base_font;
		data->message_log.text_style.anchor = TextAnchor::multiline;
		data->message_log.text_style.absolute_char_height = 0.014f;
		data->message_log.text_style.absolute_char_width = 0.009f;
		data->message_log.text_style.color = vec4(0.92f, 0.93f, 0.94f, 1.0f);
		data->message_log.text_style.max_char_count = 512;
		gui_system.getElement(data->message_log.label).anchor = GUIAnchor::top_right;
		gui_system.getElement(data->message_log.label).pos = vec2(0.025f, 0.025f);
		gui_system.getElement(data->message_log.label).relative_size = vec2(0.36f, 0.60f);
		gui_system.getText(data->message_log.label).style = &data->message_log.text_style;
		gui_system.getElement(data->message_log.label).name = "player_messages";
		gui_system.getElement(data->message_log.label).flags.set(GUIElementFlags::visible, false);

		data->debug_overlay.text_style.anchor = TextAnchor::multiline;
		data->debug_overlay.text_style.absolute_char_height = 0.014f;
		data->debug_overlay.text_style.absolute_char_width = 0.014f;
		data->debug_overlay.text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->debug_overlay.text_style.font = &getStaticAssetCollection().base_font;
		gui_system.getElement(data->debug_overlay.label).anchor = GUIAnchor::top_left;
		gui_system.getText(data->debug_overlay.label).style = &data->debug_overlay.text_style;
		gui_system.getElement(data->debug_overlay.label).pos = vec2(0.0f);
		gui_system.getElement(data->debug_overlay.label).relative_size = vec2(0.4f, 0.3f);
		gui_system.getElement(data->debug_overlay.label).name = "debug_info_label";
		gui_system.getElement(data->debug_overlay.label).flags.set(GUIElementFlags::visible, false);

		data->hotbar.slot_fill_style.shader = &getStaticAssetCollection().base2d_shader;
		data->hotbar.slot_fill_style.color = vec4(0.20f, 0.21f, 0.22f, 1.0f);
		data->hotbar.slot_border_style.shader = &getStaticAssetCollection().base2d_shader;
		data->hotbar.slot_border_style.color = vec4(0.48f, 0.49f, 0.50f, 1.0f);
		data->hotbar.slot_border_style.width = getWindow().getPixelSize() * 2.0f;
		data->hotbar.selected_slot_border_style.shader = &getStaticAssetCollection().base2d_shader;
		data->hotbar.selected_slot_border_style.color = vec4(0.78f, 0.79f, 0.80f, 1.0f);
		data->hotbar.selected_slot_border_style.width = getWindow().getPixelSize() * 3.0f;
		data->hotbar.slot_text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->hotbar.slot_text_style.font = &getStaticAssetCollection().base_font;
		data->hotbar.slot_text_style.anchor = TextAnchor::multiline;
		data->hotbar.slot_text_style.absolute_char_width = 0.005f;
		data->hotbar.slot_text_style.absolute_char_height = 0.010f;
		data->hotbar.slot_text_style.color = vec4(0.78f, 0.79f, 0.80f, 1.0f);
		data->hotbar.item_text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->hotbar.item_text_style.font = &getStaticAssetCollection().base_font;
		data->hotbar.item_text_style.anchor = TextAnchor::center;
		data->hotbar.item_text_style.absolute_char_width = 0.004f;
		data->hotbar.item_text_style.absolute_char_height = 0.007f;
		data->hotbar.item_text_style.color = vec4(0.88f, 0.89f, 0.90f, 1.0f);
		data->selected_units.text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->selected_units.text_style.font = &getStaticAssetCollection().base_font;
		data->selected_units.text_style.anchor = TextAnchor::multiline;
		data->selected_units.text_style.absolute_char_width = 0.008f;
		data->selected_units.text_style.absolute_char_height = 0.014f;
		data->selected_units.text_style.color = vec4(0.88f, 0.89f, 0.90f, 1.0f);

		data->shared_styles.panel_fill.shader = &getStaticAssetCollection().base2d_shader;
		data->shared_styles.panel_fill.color = vec4(0.12f, 0.13f, 0.14f, 0.97f);
		data->shared_styles.button_fill.shader = &getStaticAssetCollection().base2d_shader;
		data->shared_styles.button_fill.color = vec4(0.20f, 0.21f, 0.22f, 1.0f);
		data->shared_styles.selected_button_fill.shader = &getStaticAssetCollection().base2d_shader;
		data->shared_styles.selected_button_fill.color = vec4(0.32f, 0.34f, 0.36f, 1.0f);
		data->shared_styles.border.shader = &getStaticAssetCollection().base2d_shader;
		data->shared_styles.border.color = vec4(0.46f, 0.48f, 0.50f, 1.0f);
		data->shared_styles.border.width = getWindow().getPixelSize() * 2.0f;

		gui_system.getElement(data->world_action_info_panel).anchor = GUIAnchor::center;
		gui_system.getElement(data->world_action_info_panel).pos = vec2(0.0f, 0.09f);
		gui_system.getElement(data->world_action_info_panel).relative_size = vec2(0.36f, 0.0f);
		gui_system.getRectangle(data->world_action_info_panel).draw_style = &data->shared_styles.panel_fill;
		gui_system.getRectangle(data->world_action_info_panel).border_draw_style = &data->shared_styles.border;
		gui_system.getElement(data->world_action_info_panel).name = "world_action_info_panel";
		gui_system.getElement(data->world_action_info_panel).flags.set(GUIElementFlags::visible, false);
		gui_system.getElement(data->world_action_info_label).anchor = GUIAnchor::center;
		gui_system.getText(data->world_action_info_label).style = &data->selected_units.text_style;
		gui_system.getElement(data->world_action_info_label).name = "world_action_info_label";

		data->help_overlay.text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->help_overlay.text_style.font = &getStaticAssetCollection().base_font;
		data->help_overlay.text_style.anchor = TextAnchor::multiline;
		data->help_overlay.text_style.absolute_char_width = 0.010f;
		data->help_overlay.text_style.absolute_char_height = 0.020f;
		data->help_overlay.text_style.color = vec4(0.92f, 0.93f, 0.94f, 1.0f);
		data->help_overlay.text_style.max_char_count = 2048;
		gui_system.getElement(data->help_overlay.panel).anchor = GUIAnchor::top_left;
		gui_system.getElement(data->help_overlay.panel).relative_size = vec2(1.0f);
		gui_system.getText(help_text_id).text = getLocalizationSystem().getText(LocalizationTextId::help_controls);
		gui_system.getText(help_text_id).style = &data->help_overlay.text_style;
		gui_system.getElement(help_text_id).relative_size = vec2(1.0f);
		gui_system.getElement(help_text_id).name = "help_controls_text";
		gui_system.getRectangle(data->help_overlay.panel).draw_style = &data->shared_styles.panel_fill;
		gui_system.getRectangle(data->help_overlay.panel).border_draw_style = &data->shared_styles.border;
		gui_system.getElement(data->help_overlay.panel).name = "help_controls_overlay";
		gui_system.getElement(data->help_overlay.panel).flags.set(GUIElementFlags::visible, false);
		gui_system.addChild(data->help_overlay.panel, help_text_id);

		data->world_action_catalog.text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->world_action_catalog.text_style.font = &getStaticAssetCollection().base_font;
		data->world_action_catalog.text_style.anchor = TextAnchor::center;
		data->world_action_catalog.text_style.absolute_char_width = 0.009f;
		data->world_action_catalog.text_style.absolute_char_height = 0.016f;
		data->world_action_catalog.text_style.color = vec4(0.84f, 0.85f, 0.86f, 1.0f);
		gui_system.getElement(data->world_action_catalog.panel).relative_size = vec2(1.0f);
		gui_system.getElement(data->world_action_catalog.panel).name = "world_action_catalog_panel";
		gui_system.getElement(data->world_action_catalog.panel).flags.set(GUIElementFlags::visible, false);

		const vec2 pixel_size = getWindow().getPixelSize();
		const float hotbar_slot_width = hotbar_slot_height * pixel_size.x / pixel_size.y;
		const float horizontal_step = hotbar_slot_width + hotbar_slot_gap;
		const float vertical_step = hotbar_slot_height + hotbar_slot_gap;
		const float hotbar_width = gui_detail::Hotbar::column_count * hotbar_slot_width
			+ (gui_detail::Hotbar::column_count - 1) * hotbar_slot_gap;
		const float hotbar_height = gui_detail::Hotbar::row_count * hotbar_slot_height
			+ (gui_detail::Hotbar::row_count - 1) * hotbar_slot_gap;
		GUIElementData& hotbar_element = gui_system.getElement(data->hotbar.grid);
		hotbar_element.anchor = GUIAnchor::down;
		hotbar_element.pos = vec2(0.0f, hotbar_bottom_margin);
		hotbar_element.relative_size = vec2(hotbar_width, hotbar_height);
		hotbar_element.name = "hotbar_grid";
		GUIGridData& hotbar_grid = gui_system.getGrid(data->hotbar.grid);
		hotbar_grid.column_count = gui_detail::Hotbar::column_count;
		hotbar_grid.item_count = gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count;
		hotbar_grid.cell_size = vec2(hotbar_slot_width, hotbar_slot_height);
		hotbar_grid.cell_gap = vec2(hotbar_slot_gap);
		hotbar_grid.draw_cell = std::bind(&GUIRegistry::drawHotbarCell, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
		hotbar_grid.on_cell_click = std::bind(&GUIRegistry::selectHotbarCell, this, std::placeholders::_1);

		gui_system.getElement(data->selected_units.panel).pos = vec2(hotbar_bottom_margin, hotbar_bottom_margin);
		gui_system.getElement(data->selected_units.panel).relative_size = vec2(
			(1.0f - hotbar_width) * 0.5f - hotbar_slot_gap - hotbar_bottom_margin, hotbar_height);
		gui_system.getRectangle(data->selected_units.panel).draw_style = &data->shared_styles.panel_fill;
		gui_system.getRectangle(data->selected_units.panel).border_draw_style = &data->shared_styles.border;
		gui_system.getElement(data->selected_units.panel).name = "selected_units_panel";
		gui_system.getElement(data->selected_units.panel).flags.set(GUIElementFlags::visible, false);
		gui_system.getElement(data->selected_units.label).anchor = GUIAnchor::center;
		gui_system.getElement(data->selected_units.label).relative_size = vec2(0.90f);
		gui_system.getText(data->selected_units.label).style = &data->selected_units.text_style;
		gui_system.getElement(data->selected_units.label).name = "selected_units_summary";
		gui_system.addChild(data->selected_units.panel, data->selected_units.label);

		const uint32 catalog_rows = (WorldActionSystem::getActionCount() + gui_detail::Hotbar::column_count - 1)
			/ gui_detail::Hotbar::column_count;
		const float catalog_bottom = hotbar_bottom_margin + hotbar_height + hotbar_slot_gap;
		const float tabs_bottom = catalog_bottom + catalog_rows * vertical_step;
		const vec2 category_size(hotbar_slot_width * 2.0f + hotbar_slot_gap, hotbar_slot_height * 0.5f);
		GUIElementData& category_element = gui_system.getElement(data->world_action_catalog.category_grid);
		category_element.anchor = GUIAnchor::down;
		const float category_grid_width = WorldActionSystem::getCategoryCount() * category_size.x
			+ (WorldActionSystem::getCategoryCount() - 1) * hotbar_slot_gap;
		category_element.pos = vec2(category_grid_width * 0.5f - 5.0f * horizontal_step - category_size.x * 0.5f, tabs_bottom);
		category_element.relative_size = vec2(category_grid_width, category_size.y);
		category_element.name = "world_action_catalog_categories";
		GUIGridData& category_grid = gui_system.getGrid(data->world_action_catalog.category_grid);
		category_grid.column_count = WorldActionSystem::getCategoryCount();
		category_grid.item_count = WorldActionSystem::getCategoryCount();
		category_grid.cell_size = category_size;
		category_grid.cell_gap = vec2(hotbar_slot_gap, 0.0f);
		category_grid.draw_cell = std::bind(&GUIRegistry::drawWorldActionCategoryCell, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
		category_grid.on_cell_click = std::bind(&GUIRegistry::selectWorldActionCategory, this, std::placeholders::_1);

		GUIElementData& item_element = gui_system.getElement(data->world_action_catalog.item_grid);
		item_element.anchor = GUIAnchor::down;
		item_element.pos = vec2(0.0f, catalog_bottom);
		item_element.relative_size = vec2(hotbar_width, catalog_rows * hotbar_slot_height + (catalog_rows - 1) * hotbar_slot_gap);
		item_element.name = "world_action_catalog_items";
		GUIGridData& item_grid = gui_system.getGrid(data->world_action_catalog.item_grid);
		item_grid.column_count = gui_detail::Hotbar::column_count;
		item_grid.item_count = WorldActionSystem::getActionCount(data->world_action_catalog.selected_category);
		item_grid.cell_size = vec2(hotbar_slot_width, hotbar_slot_height);
		item_grid.cell_gap = vec2(hotbar_slot_gap);
		item_grid.draw_cell = std::bind(&GUIRegistry::drawWorldActionItemCell, this, std::placeholders::_1, std::placeholders::_2, std::placeholders::_3);
		item_grid.on_cell_click = std::bind(&GUIRegistry::selectWorldActionItem, this, std::placeholders::_1);

		gui_system.getElement(data->world_action_catalog.close_button).anchor = GUIAnchor::down;
		gui_system.getElement(data->world_action_catalog.close_button).pos = vec2(5.5f * horizontal_step, tabs_bottom);
		gui_system.getElement(data->world_action_catalog.close_button).relative_size = vec2(hotbar_slot_width, hotbar_slot_height * 0.5f);
		gui_system.getRectangle(data->world_action_catalog.close_button).draw_style = &data->shared_styles.button_fill;
		gui_system.getRectangle(data->world_action_catalog.close_button).border_draw_style = &data->shared_styles.border;
		gui_system.getElement(data->world_action_catalog.close_button).name = "world_action_catalog_close";
		gui_system.getElement(data->world_action_catalog.close_button).on_click = std::bind(&GUIRegistry::closeWorldActionCatalog, this);
		gui_system.getElement(data->world_action_catalog.close_label).anchor = GUIAnchor::center;
		gui_system.getElement(data->world_action_catalog.close_label).relative_size = vec2(1.0f);
		gui_system.getText(data->world_action_catalog.close_label).text = getLocalizationSystem().getText(LocalizationTextId::catalog_close_button);
		gui_system.getText(data->world_action_catalog.close_label).style = &data->world_action_catalog.text_style;
	}
}

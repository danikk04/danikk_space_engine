#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/window.h>
#include <utility>

#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_framework/glm.h>
#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/gui/view/gui_internal.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr float hotbar_slot_height = 0.070f;
		constexpr float hotbar_slot_gap = 0.0045f;
		constexpr float hotbar_bottom_margin = 0.025f;

	}

	/** @copydoc GUI::define */
	void GUI::define(ControllerSystem& controller)
	{
		data->message_log.text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->message_log.text_style.font = &getStaticAssetCollection().base_font;
		data->message_log.text_style.anchor = TextAnchor::multiline;
		data->message_log.text_style.absolute_char_height = 0.014f;
		data->message_log.text_style.absolute_char_width = 0.009f;
		data->message_log.text_style.color = vec4(0.92f, 0.93f, 0.94f, 1.0f);
		data->message_log.text_style.max_char_count = 512;
		data->message_log.label.anchor = GUIAnchor::top_right;
		data->message_log.label.pos = vec2(0.025f, 0.025f);
		data->message_log.label.relative_size = vec2(0.36f, 0.60f);
		data->message_log.label.text_style = &data->message_log.text_style;
		data->message_log.label.name = "player_messages";
		data->message_log.label.flags.set(GUIElementFlags::visible, false);

		data->debug_overlay.text_style.anchor = TextAnchor::multiline;
		data->debug_overlay.text_style.absolute_char_height = 0.014f;
		data->debug_overlay.text_style.absolute_char_width = 0.014f;
		data->debug_overlay.text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->debug_overlay.text_style.font = &getStaticAssetCollection().base_font;

		data->debug_overlay.label.anchor = GUIAnchor::top_left;
		data->debug_overlay.label.text_style = &data->debug_overlay.text_style;
		data->debug_overlay.label.pos = vec2(0, 0);
		data->debug_overlay.label.relative_size = vec2(0.4f, 0.3f);
		data->debug_overlay.label.name = "debug_info_label";
		data->debug_overlay.label.flags.set(GUIElementFlags::visible, false);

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
		data->world_action_info_panel.anchor = GUIAnchor::center;
		data->world_action_info_panel.pos = vec2(0.0f, 0.09f);
		data->world_action_info_panel.relative_size = vec2(0.36f, 0.0f);
		data->world_action_info_panel.draw_style = &data->shared_styles.panel_fill;
		data->world_action_info_panel.border_draw_style = &data->shared_styles.border;
		data->world_action_info_panel.name = "data->world_action_info_panel";
		data->world_action_info_panel.flags.set(GUIElementFlags::visible, false);
		data->world_action_info_label.anchor = GUIAnchor::center;
		data->world_action_info_label.text_style = &data->selected_units.text_style;
		data->world_action_info_label.name = "data->world_action_info_label";
		data->help_overlay.text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->help_overlay.text_style.font = &getStaticAssetCollection().base_font;
		data->help_overlay.text_style.anchor = TextAnchor::multiline;
		data->help_overlay.text_style.absolute_char_width = 0.010f;
		data->help_overlay.text_style.absolute_char_height = 0.020f;
		data->help_overlay.text_style.color = vec4(0.92f, 0.93f, 0.94f, 1.0f);
		data->help_overlay.text_style.max_char_count = 2048;
		data->help_overlay.panel.anchor = GUIAnchor::top_left;
		data->help_overlay.panel.pos = vec2(0.0f);
		data->help_overlay.panel.relative_size = vec2(1.0f);
		data->help_overlay.panel.text = getLocalizationSystem().getText(LocalizationTextId::help_controls);
		data->help_overlay.panel.text_style = &data->help_overlay.text_style;
		data->help_overlay.panel.draw_style = &data->shared_styles.panel_fill;
		data->help_overlay.panel.border_draw_style = &data->shared_styles.border;
		data->help_overlay.panel.name = "help_controls_overlay";
		data->help_overlay.panel.flags.set(GUIElementFlags::visible, false);
		data->world_action_catalog.text_style.shader = &getStaticAssetCollection().base2d_shader;
		data->world_action_catalog.text_style.font = &getStaticAssetCollection().base_font;
		data->world_action_catalog.text_style.anchor = TextAnchor::center;
		data->world_action_catalog.text_style.absolute_char_width = 0.009f;
		data->world_action_catalog.text_style.absolute_char_height = 0.016f;
		data->world_action_catalog.text_style.color = vec4(0.84f, 0.85f, 0.86f, 1.0f);
		data->world_action_catalog.panel.anchor = GUIAnchor::down_left;
		data->world_action_catalog.panel.pos = vec2(0.0f);
		data->world_action_catalog.panel.relative_size = vec2(1.0f);
		data->world_action_catalog.panel.name = "world_action_catalog_panel";
		data->world_action_catalog.panel.flags.set(GUIElementFlags::visible, false);
		if(WorldActionSystem::getCategoryCount() > gui_detail::WorldActionCatalogWindow::category_capacity
			|| WorldActionSystem::getActionCount() > gui_detail::WorldActionCatalogWindow::item_capacity)
		{
			danikk_space_engine::formatFatalError("World-action catalog exceeds GUI widget capacity");
		}
		data->world_action_catalog.category_buttons.resize(WorldActionSystem::getCategoryCount());
		data->world_action_catalog.category_labels.resize(WorldActionSystem::getCategoryCount());
		data->world_action_catalog.item_buttons.resize(WorldActionSystem::getActionCount());
		data->world_action_catalog.item_labels.resize(WorldActionSystem::getActionCount());
		const vec2 pixel_size = getWindow().getPixelSize();
		const float hotbar_slot_width = hotbar_slot_height * pixel_size.x / pixel_size.y;
		const float horizontal_step = hotbar_slot_width + hotbar_slot_gap;
		constexpr float vertical_step = hotbar_slot_height + hotbar_slot_gap;
		const float leftmost_hotbar_cell_left = 0.5f
			- (gui_detail::Hotbar::column_count - 1) * 0.5f * horizontal_step - hotbar_slot_width * 0.5f;
		data->selected_units.panel.anchor = GUIAnchor::down_left;
		data->selected_units.panel.pos = vec2(hotbar_bottom_margin, hotbar_bottom_margin);
		data->selected_units.panel.relative_size = vec2(
			leftmost_hotbar_cell_left - hotbar_slot_gap - hotbar_bottom_margin,
			gui_detail::Hotbar::row_count * hotbar_slot_height + (gui_detail::Hotbar::row_count - 1) * hotbar_slot_gap);
		data->selected_units.panel.draw_style = &data->shared_styles.panel_fill;
		data->selected_units.panel.border_draw_style = &data->shared_styles.border;
		data->selected_units.panel.name = "selected_units_panel";
		data->selected_units.panel.flags.set(GUIElementFlags::visible, false);
		data->selected_units.label.anchor = GUIAnchor::center;
		data->selected_units.label.relative_size = vec2(0.90f, 0.90f);
		data->selected_units.label.text_style = &data->selected_units.text_style;
		data->selected_units.label.name = "selected_units_summary";
		data->selected_units.panel.addChild(data->selected_units.label);
		const uint32 catalog_rows = (WorldActionSystem::getActionCount() + gui_detail::Hotbar::column_count - 1)
			/ gui_detail::Hotbar::column_count;
		const float catalog_bottom = hotbar_bottom_margin + gui_detail::Hotbar::row_count * vertical_step;
		const float tabs_bottom = catalog_bottom + catalog_rows * vertical_step;

		data->world_action_catalog.close_button.anchor = GUIAnchor::down;
		data->world_action_catalog.close_button.pos = vec2((gui_detail::Hotbar::column_count - 1) * 0.5f * horizontal_step, tabs_bottom);
		data->world_action_catalog.close_button.relative_size = vec2(hotbar_slot_width, hotbar_slot_height * 0.5f);
		data->world_action_catalog.close_button.draw_style = &data->shared_styles.button_fill;
		data->world_action_catalog.close_button.border_draw_style = &data->shared_styles.border;
		data->world_action_catalog.close_button.name = "world_action_catalog_close";
		data->world_action_catalog.close_label.anchor = GUIAnchor::center;
		data->world_action_catalog.close_label.relative_size = vec2(1.0f);
		data->world_action_catalog.close_label.text = getLocalizationSystem().getText(LocalizationTextId::catalog_close_button);
		data->world_action_catalog.close_label.text_style = &data->world_action_catalog.text_style;
		data->world_action_catalog.close_button.on_click = [this]()
		{
			if(data->hotbar.catalog_open_source != nullptr)
			{
				*data->hotbar.catalog_open_source = false;
			}
			data->world_action_catalog.panel.flags.set(GUIElementFlags::visible, false);
			getInputController().setCursorCaptured(true);
		};

		for(uint32 index = 0; index < WorldActionSystem::getCategoryCount(); ++index)
		{
			GUIElement& button = data->world_action_catalog.category_buttons[index];
			GUIElement& label = data->world_action_catalog.category_labels[index];
			button.anchor = GUIAnchor::down;
			const float tab_width = hotbar_slot_width * 2.0f + hotbar_slot_gap;
			button.pos = vec2((static_cast<float>(index) * 2.0f
				- (gui_detail::Hotbar::column_count - 2) * 0.5f) * horizontal_step, tabs_bottom);
			button.relative_size = vec2(tab_width, hotbar_slot_height * 0.5f);
			button.draw_style = &data->shared_styles.button_fill;
			button.border_draw_style = &data->shared_styles.border;
			button.name = "world_action_catalog_category";
			label.anchor = GUIAnchor::center;
			label.relative_size = vec2(1.0f);
			label.text = getLocalizationSystem().getText(WorldActionSystem::getCategory(index).text_id);
			label.text_style = &data->world_action_catalog.text_style;
			label.name = "world_action_catalog_category_label";
			button.on_click = [this, index]()
			{
				data->world_action_catalog.selected_category = index;
				refreshWorldActionCatalog();
			};
		}

		for(uint32 index = 0; index < data->world_action_catalog.item_buttons.size(); ++index)
		{
			GUIElement& button = data->world_action_catalog.item_buttons[index];
			GUIElement& label = data->world_action_catalog.item_labels[index];
			button.anchor = GUIAnchor::down;
			button.pos = vec2(
				(static_cast<float>(index % gui_detail::Hotbar::column_count) - (gui_detail::Hotbar::column_count - 1) * 0.5f)
					* horizontal_step,
				catalog_bottom + (index / gui_detail::Hotbar::column_count) * vertical_step);
			button.relative_size = vec2(hotbar_slot_width, hotbar_slot_height);
			button.draw_style = &data->shared_styles.button_fill;
			button.border_draw_style = &data->shared_styles.border;
			button.name = "world_action_catalog_item";
			label.anchor = GUIAnchor::down;
			label.pos = vec2(0.0f, 0.04f);
			label.relative_size = vec2(1.0f, 0.36f);
			label.text_style = &data->hotbar.item_text_style;
			label.name = "world_action_catalog_item_label";
			button.on_click = [this, index, &controller]()
			{
				if(index >= WorldActionSystem::getActionCount(data->world_action_catalog.selected_category)) return;
				controller.selectWorldAction(
					WorldActionSystem::getActionId(data->world_action_catalog.selected_category, index));
				if(data->hotbar.catalog_open_source != nullptr)
				{
					*data->hotbar.catalog_open_source = false;
				}
				data->world_action_catalog.panel.flags.set(GUIElementFlags::visible, false);
				getInputController().setCursorCaptured(true);
				refreshWorldActionCatalog();
			};
			button.draw_callback = [this, index](vec2 position, vec2 size)
			{
				if(index >= WorldActionSystem::getActionCount(data->world_action_catalog.selected_category)) return;
				drawWorldActionCatalogPreview(
					data->world_action_catalog.preview_camera_front, data->world_action_catalog.preview_camera_up, data->world_action_catalog.preview_vertical_fov_degrees,
					WorldActionSystem::getActionId(data->world_action_catalog.selected_category, index), position, size);
			};
		}

		for(uint32 row = 0; row < gui_detail::Hotbar::row_count; ++row)
		{
			for(uint32 column = 0; column < gui_detail::Hotbar::column_count; ++column)
			{
				const uint32 index = row * gui_detail::Hotbar::column_count + column;
				GUIElement& slot = data->hotbar.slots[index];
				GUIElement& label = data->hotbar.slot_labels[index];
				slot.anchor = GUIAnchor::down;
				slot.pos = vec2(
					(static_cast<float>(column) - (gui_detail::Hotbar::column_count - 1) * 0.5f) * horizontal_step,
					hotbar_bottom_margin + row * vertical_step);
				slot.relative_size = vec2(hotbar_slot_width, hotbar_slot_height);
				slot.draw_style = &data->hotbar.slot_fill_style;
				slot.border_draw_style = &data->hotbar.slot_border_style;
				slot.name = "hotbar_slot";

				label.anchor = GUIAnchor::top_left;
				label.pos = vec2(0.08f, 0.08f);
				label.relative_size = vec2(1.0f);
				label.text_style = &data->hotbar.slot_text_style;
				label.name = "hotbar_slot_label";
				switch(row)
				{
					case 1:
						label.text << getLocalizationSystem().getText(LocalizationTextId::hotbar_shift_modifier) << '\n';
						break;
					case 2:
						label.text << getLocalizationSystem().getText(LocalizationTextId::hotbar_control_modifier) << '\n';
						break;
				}
				label.text << "1234567890-+"[column];

				GUIElement& item_label = data->hotbar.item_labels[index];
				item_label.anchor = GUIAnchor::down;
				item_label.pos = vec2(0.0f, 0.04f);
				item_label.relative_size = vec2(1.0f, 0.36f);
				item_label.text_style = &data->hotbar.item_text_style;
				item_label.name = "hotbar_item_label";

				slot.on_click = [this, index, &controller]()
				{
					if(data->hotbar.catalog_open_source != nullptr && *data->hotbar.catalog_open_source)
					{
						controller.selectHotbarSlot(index);
						refreshWorldActionCatalog();
					}
				};
			}
		}
		for(GUIElement& slot : data->hotbar.slots)
		{
			slot.border_draw_style = &data->hotbar.slot_border_style;
		}
	}

}

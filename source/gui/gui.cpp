#include <utility>

#include <danikk_space_engine/gui/gui.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_framework/glm.h>
#include <danikk_engine/input.h>

#include <danikk_space_engine/gui/gui_internal.h>

namespace danikk_space_engine
{
	GUI gui;

	namespace
	{
		constexpr float hotbar_slot_height = 0.070f;
		constexpr float hotbar_slot_gap = 0.0045f;
		constexpr float hotbar_bottom_margin = 0.025f;
		constexpr float world_action_info_padding = 0.010f;
		GUIElement world_action_info_panel;
		GUIElement world_action_info_label;

		void writeHotbarEntryName(const void* source, String& text)
		{
			if(source == nullptr) return;
			const WorldActionId entry_id = *static_cast<const WorldActionId*>(source);
			if(entry_id == no_world_action) return;
			const LocalizationTextId text_id = WorldActionSystem::getAction(entry_id).text_id;
			text.append(getLocalizationSystem().getText(text_id));
		}
	}

	/** @copydoc GUI::define */
	void GUI::define()
	{
		message_log.text_style.shader = static_asset_collection.base2d_shader;
		message_log.text_style.font = static_asset_collection.base_font;
		message_log.text_style.anchor = TextAnchor::multiline;
		message_log.text_style.absolute_char_height = 0.014f;
		message_log.text_style.absolute_char_width = 0.009f;
		message_log.text_style.color = vec4(0.92f, 0.93f, 0.94f, 1.0f);
		message_log.text_style.max_char_count = 512;
		message_log.label.anchor = GUIAnchor::top_right;
		message_log.label.pos = vec2(0.025f, 0.025f);
		message_log.label.relative_size = vec2(0.36f, 0.60f);
		message_log.label.text_style = &message_log.text_style;
		message_log.label.name = "player_messages";
		message_log.label.flags.set(GUIElementFlags::visible, false);

		debug_overlay.text_style.anchor = TextAnchor::multiline;
		debug_overlay.text_style.absolute_char_height = 0.014f;
		debug_overlay.text_style.absolute_char_width = 0.014f;
		debug_overlay.text_style.shader = static_asset_collection.base2d_shader;
		debug_overlay.text_style.font = static_asset_collection.base_font;

		debug_overlay.label.anchor = GUIAnchor::top_left;
		debug_overlay.label.text_style = &debug_overlay.text_style;
		debug_overlay.label.pos = vec2(0, 0);
		debug_overlay.label.relative_size = vec2(0.4f, 0.3f);
		debug_overlay.label.name = "debug_info_label";
		debug_overlay.label.flags.set(GUIElementFlags::visible, false);

		hotbar.slot_fill_style.shader = static_asset_collection.base2d_shader;
		hotbar.slot_fill_style.color = vec4(0.20f, 0.21f, 0.22f, 1.0f);
		hotbar.slot_border_style.shader = static_asset_collection.base2d_shader;
		hotbar.slot_border_style.color = vec4(0.48f, 0.49f, 0.50f, 1.0f);
		hotbar.slot_border_style.width = getPixelSize() * 2.0f;
		hotbar.selected_slot_border_style.shader = static_asset_collection.base2d_shader;
		hotbar.selected_slot_border_style.color = vec4(0.78f, 0.79f, 0.80f, 1.0f);
		hotbar.selected_slot_border_style.width = getPixelSize() * 3.0f;
		hotbar.slot_text_style.shader = static_asset_collection.base2d_shader;
		hotbar.slot_text_style.font = static_asset_collection.base_font;
		hotbar.slot_text_style.anchor = TextAnchor::multiline;
		hotbar.slot_text_style.absolute_char_width = 0.005f;
		hotbar.slot_text_style.absolute_char_height = 0.010f;
		hotbar.slot_text_style.color = vec4(0.78f, 0.79f, 0.80f, 1.0f);
		hotbar.item_text_style.shader = static_asset_collection.base2d_shader;
		hotbar.item_text_style.font = static_asset_collection.base_font;
		hotbar.item_text_style.anchor = TextAnchor::center;
		hotbar.item_text_style.absolute_char_width = 0.004f;
		hotbar.item_text_style.absolute_char_height = 0.007f;
		hotbar.item_text_style.color = vec4(0.88f, 0.89f, 0.90f, 1.0f);
		selected_units.text_style.shader = static_asset_collection.base2d_shader;
		selected_units.text_style.font = static_asset_collection.base_font;
		selected_units.text_style.anchor = TextAnchor::multiline;
		selected_units.text_style.absolute_char_width = 0.008f;
		selected_units.text_style.absolute_char_height = 0.014f;
		selected_units.text_style.color = vec4(0.88f, 0.89f, 0.90f, 1.0f);

		shared_styles.panel_fill.shader = static_asset_collection.base2d_shader;
		shared_styles.panel_fill.color = vec4(0.12f, 0.13f, 0.14f, 0.97f);
		shared_styles.button_fill.shader = static_asset_collection.base2d_shader;
		shared_styles.button_fill.color = vec4(0.20f, 0.21f, 0.22f, 1.0f);
		shared_styles.selected_button_fill.shader = static_asset_collection.base2d_shader;
		shared_styles.selected_button_fill.color = vec4(0.32f, 0.34f, 0.36f, 1.0f);
		shared_styles.border.shader = static_asset_collection.base2d_shader;
		shared_styles.border.color = vec4(0.46f, 0.48f, 0.50f, 1.0f);
		shared_styles.border.width = getPixelSize() * 2.0f;
		world_action_info_panel.anchor = GUIAnchor::center;
		world_action_info_panel.pos = vec2(0.0f, 0.09f);
		world_action_info_panel.relative_size = vec2(0.36f, 0.0f);
		world_action_info_panel.draw_style = &shared_styles.panel_fill;
		world_action_info_panel.border_draw_style = &shared_styles.border;
		world_action_info_panel.name = "world_action_info_panel";
		world_action_info_panel.flags.set(GUIElementFlags::visible, false);
		world_action_info_label.anchor = GUIAnchor::center;
		world_action_info_label.text_style = &selected_units.text_style;
		world_action_info_label.name = "world_action_info_label";
		help_overlay.text_style.shader = static_asset_collection.base2d_shader;
		help_overlay.text_style.font = static_asset_collection.base_font;
		help_overlay.text_style.anchor = TextAnchor::multiline;
		help_overlay.text_style.absolute_char_width = 0.010f;
		help_overlay.text_style.absolute_char_height = 0.020f;
		help_overlay.text_style.color = vec4(0.92f, 0.93f, 0.94f, 1.0f);
		help_overlay.text_style.max_char_count = 2048;
		help_overlay.panel.anchor = GUIAnchor::top_left;
		help_overlay.panel.pos = vec2(0.0f);
		help_overlay.panel.relative_size = vec2(1.0f);
		help_overlay.panel.text = getLocalizationSystem().getText(LocalizationTextId::help_controls);
		help_overlay.panel.text_style = &help_overlay.text_style;
		help_overlay.panel.draw_style = &shared_styles.panel_fill;
		help_overlay.panel.border_draw_style = &shared_styles.border;
		help_overlay.panel.name = "help_controls_overlay";
		help_overlay.panel.flags.set(GUIElementFlags::visible, false);
		world_action_catalog.text_style.shader = static_asset_collection.base2d_shader;
		world_action_catalog.text_style.font = static_asset_collection.base_font;
		world_action_catalog.text_style.anchor = TextAnchor::center;
		world_action_catalog.text_style.absolute_char_width = 0.009f;
		world_action_catalog.text_style.absolute_char_height = 0.016f;
		world_action_catalog.text_style.color = vec4(0.84f, 0.85f, 0.86f, 1.0f);
		world_action_catalog.panel.anchor = GUIAnchor::down_left;
		world_action_catalog.panel.pos = vec2(0.0f);
		world_action_catalog.panel.relative_size = vec2(1.0f);
		world_action_catalog.panel.name = "world_action_catalog_panel";
		world_action_catalog.panel.flags.set(GUIElementFlags::visible, false);
		if(WorldActionSystem::getCategoryCount() > gui_detail::WorldActionCatalogWindow::category_capacity
			|| WorldActionSystem::getActionCount() > gui_detail::WorldActionCatalogWindow::item_capacity)
		{
			danikk_engine::formatFatalError("World-action catalog exceeds GUI widget capacity");
		}
		world_action_catalog.category_buttons.resize(WorldActionSystem::getCategoryCount());
		world_action_catalog.category_labels.resize(WorldActionSystem::getCategoryCount());
		world_action_catalog.item_buttons.resize(WorldActionSystem::getActionCount());
		world_action_catalog.item_labels.resize(WorldActionSystem::getActionCount());
		const float hotbar_slot_width = hotbar_slot_height * getPixelSize().x / getPixelSize().y;
		const float horizontal_step = hotbar_slot_width + hotbar_slot_gap;
		constexpr float vertical_step = hotbar_slot_height + hotbar_slot_gap;
		const float leftmost_hotbar_cell_left = 0.5f
			- (gui_detail::Hotbar::column_count - 1) * 0.5f * horizontal_step - hotbar_slot_width * 0.5f;
		selected_units.panel.anchor = GUIAnchor::down_left;
		selected_units.panel.pos = vec2(hotbar_bottom_margin, hotbar_bottom_margin);
		selected_units.panel.relative_size = vec2(
			leftmost_hotbar_cell_left - hotbar_slot_gap - hotbar_bottom_margin,
			gui_detail::Hotbar::row_count * hotbar_slot_height + (gui_detail::Hotbar::row_count - 1) * hotbar_slot_gap);
		selected_units.panel.draw_style = &shared_styles.panel_fill;
		selected_units.panel.border_draw_style = &shared_styles.border;
		selected_units.panel.name = "selected_units_panel";
		selected_units.panel.flags.set(GUIElementFlags::visible, false);
		selected_units.label.anchor = GUIAnchor::center;
		selected_units.label.relative_size = vec2(0.90f, 0.90f);
		selected_units.label.text_style = &selected_units.text_style;
		selected_units.label.name = "selected_units_summary";
		selected_units.panel.addChild(selected_units.label);
		const uint32 catalog_rows = (WorldActionSystem::getActionCount() + gui_detail::Hotbar::column_count - 1)
			/ gui_detail::Hotbar::column_count;
		const float catalog_bottom = hotbar_bottom_margin + gui_detail::Hotbar::row_count * vertical_step;
		const float tabs_bottom = catalog_bottom + catalog_rows * vertical_step;

		world_action_catalog.close_button.anchor = GUIAnchor::down;
		world_action_catalog.close_button.pos = vec2((gui_detail::Hotbar::column_count - 1) * 0.5f * horizontal_step, tabs_bottom);
		world_action_catalog.close_button.relative_size = vec2(hotbar_slot_width, hotbar_slot_height * 0.5f);
		world_action_catalog.close_button.draw_style = &shared_styles.button_fill;
		world_action_catalog.close_button.border_draw_style = &shared_styles.border;
		world_action_catalog.close_button.name = "world_action_catalog_close";
		world_action_catalog.close_label.anchor = GUIAnchor::center;
		world_action_catalog.close_label.relative_size = vec2(1.0f);
		world_action_catalog.close_label.text = getLocalizationSystem().getText(LocalizationTextId::catalog_close_button);
		world_action_catalog.close_label.text_style = &world_action_catalog.text_style;
		world_action_catalog.close_button.on_click = [this]()
		{
			queueAction(GUIActionType::close_world_action_catalog);
			world_action_catalog.panel.flags.set(GUIElementFlags::visible, false);
			setCursorCaptured(true);
		};

		for(uint32 index = 0; index < WorldActionSystem::getCategoryCount(); ++index)
		{
			GUIElement& button = world_action_catalog.category_buttons[index];
			GUIElement& label = world_action_catalog.category_labels[index];
			button.anchor = GUIAnchor::down;
			const float tab_width = hotbar_slot_width * 2.0f + hotbar_slot_gap;
			button.pos = vec2((static_cast<float>(index) * 2.0f
				- (gui_detail::Hotbar::column_count - 2) * 0.5f) * horizontal_step, tabs_bottom);
			button.relative_size = vec2(tab_width, hotbar_slot_height * 0.5f);
			button.draw_style = &shared_styles.button_fill;
			button.border_draw_style = &shared_styles.border;
			button.name = "world_action_catalog_category";
			label.anchor = GUIAnchor::center;
			label.relative_size = vec2(1.0f);
			label.text = getLocalizationSystem().getText(WorldActionSystem::getCategory(index).text_id);
			label.text_style = &world_action_catalog.text_style;
			label.name = "world_action_catalog_category_label";
			button.on_click = [this, index]()
			{
				world_action_catalog.selected_category = index;
				refreshWorldActionCatalog();
			};
		}

		for(uint32 index = 0; index < world_action_catalog.item_buttons.size(); ++index)
		{
			GUIElement& button = world_action_catalog.item_buttons[index];
			GUIElement& label = world_action_catalog.item_labels[index];
			button.anchor = GUIAnchor::down;
			button.pos = vec2(
				(static_cast<float>(index % gui_detail::Hotbar::column_count) - (gui_detail::Hotbar::column_count - 1) * 0.5f)
					* horizontal_step,
				catalog_bottom + (index / gui_detail::Hotbar::column_count) * vertical_step);
			button.relative_size = vec2(hotbar_slot_width, hotbar_slot_height);
			button.draw_style = &shared_styles.button_fill;
			button.border_draw_style = &shared_styles.border;
			button.name = "world_action_catalog_item";
			label.anchor = GUIAnchor::down;
			label.pos = vec2(0.0f, 0.04f);
			label.relative_size = vec2(1.0f, 0.36f);
			label.text_style = &hotbar.item_text_style;
			label.name = "world_action_catalog_item_label";
			button.on_click = [this, index]()
			{
				if(index >= WorldActionSystem::getActionCount(world_action_catalog.selected_category)) return;
				queueAction(GUIActionType::select_world_action,
					WorldActionSystem::getActionId(world_action_catalog.selected_category, index));
				world_action_catalog.panel.flags.set(GUIElementFlags::visible, false);
				setCursorCaptured(true);
				refreshWorldActionCatalog();
			};
			button.draw_callback = [this, index](vec2 position, vec2 size)
			{
				if(index >= WorldActionSystem::getActionCount(world_action_catalog.selected_category)) return;
				drawWorldActionCatalogPreview(
					world_action_catalog.preview_camera_front, world_action_catalog.preview_camera_up, world_action_catalog.preview_vertical_fov_degrees,
					WorldActionSystem::getActionId(world_action_catalog.selected_category, index), position, size);
			};
		}

		for(uint32 row = 0; row < gui_detail::Hotbar::row_count; ++row)
		{
			for(uint32 column = 0; column < gui_detail::Hotbar::column_count; ++column)
			{
				const uint32 index = row * gui_detail::Hotbar::column_count + column;
				GUIElement& slot = hotbar.slots[index];
				GUIElement& label = hotbar.slot_labels[index];
				slot.anchor = GUIAnchor::down;
				slot.pos = vec2(
					(static_cast<float>(column) - (gui_detail::Hotbar::column_count - 1) * 0.5f) * horizontal_step,
					hotbar_bottom_margin + row * vertical_step);
				slot.relative_size = vec2(hotbar_slot_width, hotbar_slot_height);
				slot.draw_style = &hotbar.slot_fill_style;
				slot.border_draw_style = &hotbar.slot_border_style;
				slot.name = "hotbar_slot";

				label.anchor = GUIAnchor::top_left;
				label.pos = vec2(0.08f, 0.08f);
				label.relative_size = vec2(1.0f);
				label.text_style = &hotbar.slot_text_style;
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

				GUIElement& item_label = hotbar.item_labels[index];
				item_label.anchor = GUIAnchor::down;
				item_label.pos = vec2(0.0f, 0.04f);
				item_label.relative_size = vec2(1.0f, 0.36f);
				item_label.text_style = &hotbar.item_text_style;
				item_label.name = "hotbar_item_label";

				slot.on_click = [this, index]()
				{
					if(hotbar.catalog_open_source != nullptr && *hotbar.catalog_open_source)
					{
						queueAction(GUIActionType::select_hotbar_slot, no_world_action, index);
						refreshWorldActionCatalog();
					}
				};
			}
		}
		for(GUIElement& slot : hotbar.slots)
		{
			slot.border_draw_style = &hotbar.slot_border_style;
		}
	}

	void GUI::bindDebugInfo(const void* source, GUIElement::TextWriter writer)
	{
		debug_overlay.source = gui_detail::TextSource{source, writer};
	}

	void GUI::setWorldActionInfo(String text)
	{
		const bool in_modal = help_overlay.panel.flags.get(GUIElementFlags::visible)
			|| (hotbar.catalog_open_source != nullptr && *hotbar.catalog_open_source);
		const bool is_visible = !text.empty() && !in_modal;
		world_action_info_panel.flags.set(GUIElementFlags::visible, is_visible);
		if(!is_visible)
		{
			return;
		}

		unsigned line_count = 1;
		for(char character : text)
		{
			line_count += character == '\n';
		}
		const float text_height = line_count * world_action_info_label.text_style->absolute_char_height;
		const float panel_height = text_height + 2.0f * world_action_info_padding;
		if(world_action_info_panel.relative_size.y != panel_height)
		{
			world_action_info_panel.relative_size.y = panel_height;
			world_action_info_panel.flags.set(GUIElementFlags::absolute_recalc, true);
			const float panel_width = world_action_info_panel.relative_size.x;
			world_action_info_label.relative_size = vec2(1.0f - 2.0f * world_action_info_padding / panel_width, text_height / panel_height);
			world_action_info_label.flags.set(GUIElementFlags::absolute_recalc, true);
		}
		world_action_info_label.text = std::move(text);
	}

	void GUI::bindSelectedUnits(const void* source, GUIElement::TextWriter writer,
		const void* visibility_source, bool (*visibility_reader)(const void*))
	{
		selected_units.has_units = visibility_reader;
		selected_units.visibility_source = visibility_source;
		selected_units.label.bind(source, writer);
	}

	void GUI::bindHotbar(const WorldActionId* entries, const uint32* selected_slot,
		const bool* catalog_open)
	{
		hotbar.entry_ids_source = entries;
		hotbar.selected_slot_source = selected_slot;
		hotbar.catalog_open_source = catalog_open;
		for(uint32 index = 0; index < gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count; ++index)
			hotbar.item_labels[index].bind(entries == nullptr ? nullptr : entries + index,
				writeHotbarEntryName);
	}

	void GUI::bindPreviewCamera(const void* source,
		void (*reader)(const void*, vec3&, vec3&, float&))
	{
		world_action_catalog.preview_camera_source = source;
		world_action_catalog.read_preview_camera = reader;
		if(world_action_catalog.read_preview_camera != nullptr)
			world_action_catalog.read_preview_camera(world_action_catalog.preview_camera_source, world_action_catalog.preview_camera_front, world_action_catalog.preview_camera_up,
				world_action_catalog.preview_vertical_fov_degrees);
	}

	/** @copydoc GUI::queueAction */
	void GUI::queueAction(GUIActionType type, WorldActionId entry_id, uint32 hotbar_slot)
	{
		pending_actions.push(GUIAction{type, entry_id, hotbar_slot});
	}

	/** @copydoc GUI::compose */
	void GUI::compose()
	{
		gui_root.addChild(debug_overlay.label);
		gui_root.addChild(selected_units.panel);
		gui_root.addChild(world_action_info_panel);
		world_action_info_panel.addChild(world_action_info_label);
		for(GUIElement& slot : hotbar.slots)
		{
			gui_root.addChild(slot);
		}
		for(uint32 index = 0; index < gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count; ++index)
		{
			hotbar.slots[index].addChild(hotbar.slot_labels[index]);
			hotbar.slots[index].addChild(hotbar.item_labels[index]);
		}
		gui_root.addChild(world_action_catalog.panel);
		world_action_catalog.panel.addChild(world_action_catalog.close_button);
		world_action_catalog.close_button.addChild(world_action_catalog.close_label);
		for(uint32 index = 0; index < world_action_catalog.category_buttons.size(); ++index)
		{
			world_action_catalog.panel.addChild(world_action_catalog.category_buttons[index]);
			world_action_catalog.category_buttons[index].addChild(world_action_catalog.category_labels[index]);
		}
		for(uint32 index = 0; index < world_action_catalog.item_buttons.size(); ++index)
		{
			world_action_catalog.panel.addChild(world_action_catalog.item_buttons[index]);
			world_action_catalog.item_buttons[index].addChild(world_action_catalog.item_labels[index]);
		}
		gui_root.addChild(message_log.label);
		gui_root.addChild(help_overlay.panel);
	}
}

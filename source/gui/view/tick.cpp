#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/gui/view/gui_internal.h>

#include <danikk_framework/format.h>
#include <danikk_framework/memory.h>
#include <danikk_space_engine/core/input.h>

namespace danikk_space_engine
{

	/**
	 * @brief Refreshes the one-second memory sample and appends each debug value on its own line.
	 *
	 * A zero memory reading is formatted as unavailable. The camera coordinates
	 * are truncated to two decimal places before formatting. The completed
	 * framework String replaces the label text once after all fields are appended. Values are
	 * ordered as FPS/TPS and RAM, followed by the game-provided debug values.
	 */
	void GUI::tick()
	{
		PROFILER_WATCH();
		getGUISystem().processInput();
		const float dt = glm::max(getRuntime().getTargetFrameDelay(), 0.0f);
		updateMessages(dt);
		data->debug_overlay.memory_sample_timer += dt;
		if(data->debug_overlay.memory_sample_timer >= 1.0f)
		{
			data->debug_overlay.memory_sample_bytes = getProcessMemoryUsageBytes();
			data->debug_overlay.memory_sample_timer = 0.0f;
		}
		if(data->world_action_catalog.read_preview_camera != nullptr)
			data->world_action_catalog.read_preview_camera(data->world_action_catalog.preview_camera_source, data->world_action_catalog.preview_camera_front, data->world_action_catalog.preview_camera_up,
				data->world_action_catalog.preview_vertical_fov_degrees);

		const bool has_selection = data->selected_units.has_units != nullptr
			&& data->selected_units.has_units(data->selected_units.visibility_source);
		guiElement(data->selected_units.panel).flags.set(GUIElementFlags::visible, has_selection);
		bool catalog_open = data->hotbar.catalog_open_source != nullptr && *data->hotbar.catalog_open_source;
		bool help_open = guiElement(data->help_overlay.panel).flags.get(GUIElementFlags::visible);
		if(getInputController().wasKeyboardButtonPressed(keyboard_buttons::f3))
		{
			const bool debug_open = guiElement(data->debug_overlay.label).flags.get(GUIElementFlags::visible);
			guiElement(data->debug_overlay.label).flags.set(GUIElementFlags::visible, !debug_open);
			guiElement(data->debug_overlay.label).flags.set(GUIElementFlags::absolute_recalc, true);
		}
		if(getInputController().wasKeyboardButtonPressed(keyboard_buttons::f1))
		{
			help_open = !help_open;
			guiElement(data->help_overlay.panel).flags.set(GUIElementFlags::visible, help_open);
			if(help_open && catalog_open)
			{
				catalog_open = false;
				if(data->hotbar.catalog_open_source != nullptr)
				{
					*data->hotbar.catalog_open_source = false;
				}
			}
		}
		if(!help_open && getInputController().wasKeyboardButtonPressed(keyboard_buttons::g))
		{
			catalog_open = !catalog_open;
			if(data->hotbar.catalog_open_source != nullptr)
			{
				*data->hotbar.catalog_open_source = catalog_open;
			}
			guiElement(data->world_action_catalog.panel).flags.set(GUIElementFlags::visible, catalog_open);
			getInputController().setCursorCaptured(!catalog_open);
			refreshWorldActionCatalog();
		}
		else
		{
			getInputController().setCursorCaptured(!catalog_open);
			guiElement(data->world_action_catalog.panel).flags.set(GUIElementFlags::visible, catalog_open);
		}
		refreshWorldActionCatalog();
		const uint32 selected_slot = data->hotbar.selected_slot_source == nullptr
			? 0 : *data->hotbar.selected_slot_source;
		for(uint32 index = 0; index < gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count; ++index)
		{
			guiRectangle(data->hotbar.slots[index]).border_draw_style = index == selected_slot
				? &data->hotbar.selected_slot_border_style
				: &data->hotbar.slot_border_style;
		}
		String text;
		text.append(getLocalizationSystem().getText(LocalizationTextId::debug_fps_label));
		text << ':';
		formatAppend(text, "% ", getRuntime().getFPS());
		text.append(getLocalizationSystem().getText(LocalizationTextId::debug_tps_label));
		text << ':';
		formatAppend(text, "%\n", getRuntime().getTPS());
		String world_text;
		if(data->debug_overlay.source.writer != nullptr)
			data->debug_overlay.source.writer(data->debug_overlay.source.source, world_text);
		const size_t first_line_end = world_text.find('\n');
		if(first_line_end != String::npos)
			text.append(world_text.data(), first_line_end + 1);
		const size_t whole_mebibytes = data->debug_overlay.memory_sample_bytes / mib(1);
		const size_t hundredths_of_mebibyte = (data->debug_overlay.memory_sample_bytes % mib(1)) * 100 / mib(1);
		if(data->debug_overlay.memory_sample_bytes == 0)
		{
			text.append(getLocalizationSystem().getText(LocalizationTextId::debug_ram_label));
			text << ' ';
			text.append(getLocalizationSystem().getText(LocalizationTextId::debug_ram_unavailable));
			text << '\n';
		}
		else
		{
			text.append(getLocalizationSystem().getText(LocalizationTextId::debug_ram_label));
			text << ' ';
			formatAppend(text, "%.", whole_mebibytes);
			if(hundredths_of_mebibyte < 10) text << '0';
			formatAppend(text, "% ", hundredths_of_mebibyte);
			text.append(getLocalizationSystem().getText(LocalizationTextId::unit_mebibytes));
			text << '\n';
		}
		if(first_line_end != String::npos)
			text.append(world_text.data() + first_line_end + 1,
				world_text.size() - first_line_end - 1);
		else text.append(world_text);
		guiText(data->debug_overlay.label).text = static_cast<String&&>(text);
	}
}

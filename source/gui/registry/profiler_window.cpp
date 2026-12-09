#include <danikk_framework/format.h>

#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/registry_impl.h>
#include <danikk_space_engine/gui/system/gui.h>

namespace danikk_space_engine
{
	vec4 GUIRegistry::profilerFunctionColor(size_t index) const
	{
		switch(index % 8)
		{
			case 0: return vec4(0.95f, 0.36f, 0.28f, 1.0f);
			case 1: return vec4(0.26f, 0.70f, 0.90f, 1.0f);
			case 2: return vec4(0.43f, 0.78f, 0.38f, 1.0f);
			case 3: return vec4(0.73f, 0.46f, 0.88f, 1.0f);
			case 4: return vec4(0.95f, 0.74f, 0.28f, 1.0f);
			case 5: return vec4(0.31f, 0.83f, 0.70f, 1.0f);
			case 6: return vec4(0.94f, 0.48f, 0.69f, 1.0f);
			default: return vec4(0.55f, 0.66f, 0.95f, 1.0f);
		}
	}

	void GUIRegistry::drawProfilerTabCell(uint32 index, vec2 position, vec2 size)
	{
		if(index >= data->profiler_window.snapshots.size())
		{
			return;
		}
		DrawStyle& fill = index == data->profiler_window.selected_thread_index
			? data->profiler_window.selected_tab_style : data->profiler_window.tab_style;
		GUIRectangleData rectangle;
		rectangle.draw_style = &fill;
		rectangle.border_draw_style = &data->shared_styles.border;
		getGUISystem().drawRectangle(rectangle, position, size);
		const ThreadProfilerSnapshot& snapshot = data->profiler_window.snapshots[index];
		String text(snapshot.thread_name);
		getGUISystem().drawText(text, position, size, data->profiler_window.tab_text_style);
	}

	void GUIRegistry::drawProfilerLoadBar(uint32 index, vec2 position, vec2 size)
	{
		if(index != 0)
		{
			return;
		}
		GUIRectangleData background;
		background.draw_style = &data->profiler_window.load_bar_background_style;
		background.border_draw_style = &data->shared_styles.border;
		getGUISystem().drawRectangle(background, position, size);
		if(data->profiler_window.selected_thread_index >= data->profiler_window.snapshots.size())
		{
			return;
		}
		const ThreadProfilerSnapshot& snapshot = data->profiler_window.snapshots[data->profiler_window.selected_thread_index];
		float x_offset = 0.0f;
		for(size_t function_index = 0; function_index < snapshot.functions.size(); ++function_index)
		{
			const float segment_width = size.x * snapshot.functions[function_index].load_fraction;
			if(segment_width <= 0.0f)
			{
				continue;
			}
			DrawStyle segment_style;
			segment_style.color = profilerFunctionColor(function_index);
			GUIRectangleData segment;
			segment.draw_style = &segment_style;
			getGUISystem().drawRectangle(segment, position + vec2(x_offset, 0.0f), vec2(segment_width, size.y));
			x_offset += segment_width;
		}
		if(snapshot.unprofiled_milliseconds > 0.0 && snapshot.average_cycle_milliseconds > 0.0)
		{
			const float segment_width = size.x * static_cast<float>(snapshot.unprofiled_milliseconds
				/ snapshot.average_cycle_milliseconds);
			DrawStyle segment_style;
			segment_style.color = vec4(0.38f, 0.40f, 0.43f, 1.0f);
			GUIRectangleData segment;
			segment.draw_style = &segment_style;
			getGUISystem().drawRectangle(segment, position + vec2(x_offset, 0.0f), vec2(segment_width, size.y));
		}
	}

	void GUIRegistry::drawProfilerFunctionCell(uint32 index, vec2 position, vec2 size)
	{
		if(data->profiler_window.selected_thread_index >= data->profiler_window.snapshots.size())
		{
			return;
		}
		const ThreadProfilerSnapshot& snapshot = data->profiler_window.snapshots[data->profiler_window.selected_thread_index];
		const size_t function_index = data->profiler_window.first_function_index + index;
		if(function_index >= snapshot.functions.size())
		{
			if(function_index != snapshot.functions.size() || snapshot.unprofiled_milliseconds <= 0.0)
			{
				return;
			}
			DrawStyle color_style;
			color_style.color = vec4(0.38f, 0.40f, 0.43f, 1.0f);
			GUIRectangleData color_swatch;
			color_swatch.draw_style = &color_style;
			getGUISystem().drawRectangle(color_swatch, position + vec2(0.0f, 3.0f), vec2(16.0f, 16.0f));
			String label("UNPROFILED / WAIT  ");
			const uint64 whole_milliseconds = static_cast<uint64>(snapshot.unprofiled_milliseconds);
			const uint32 hundredths = static_cast<uint32>((snapshot.unprofiled_milliseconds - whole_milliseconds) * 100.0);
			formatAppend(label, "%.", whole_milliseconds);
			if(hundredths < 10)
			{
				label << '0';
			}
			formatAppend(label, "% ms/", hundredths);
			if(snapshot.thread_name != nullptr && String(snapshot.thread_name) == "FRAME")
			{
				label.append("frame");
			}
			else
			{
				label.append("tick");
			}
			getGUISystem().drawText(label, position + vec2(26.0f, 0.0f),
				vec2(glm::max(0.0f, size.x - 26.0f), size.y), data->profiler_window.function_text_style);
			return;
		}
		const ProfilerFunctionSnapshot& function = snapshot.functions[function_index];
		DrawStyle color_style;
		color_style.color = profilerFunctionColor(function_index);
		GUIRectangleData color_swatch;
		color_swatch.draw_style = &color_style;
		getGUISystem().drawRectangle(color_swatch, position + vec2(0.0f, 3.0f), vec2(16.0f, 16.0f));
		String label(function.name == nullptr ? "(unnamed)" : function.name);
		label.append("  ");
		const uint64 whole_milliseconds = static_cast<uint64>(function.average_milliseconds);
		const uint32 hundredths = static_cast<uint32>((function.average_milliseconds - whole_milliseconds) * 100.0);
		formatAppend(label, "%.", whole_milliseconds);
		if(hundredths < 10)
		{
			label << '0';
		}
		formatAppend(label, "% ms/", hundredths);
		if(snapshot.thread_name != nullptr && String(snapshot.thread_name) == "FRAME")
		{
			label.append("frame");
		}
		else
		{
			label.append("tick");
		}
		getGUISystem().drawText(label, position + vec2(26.0f, 0.0f),
			vec2(glm::max(0.0f, size.x - 26.0f), size.y), data->profiler_window.function_text_style);
	}

	void GUIRegistry::selectProfilerTab(uint32 index)
	{
		if(index >= data->profiler_window.snapshots.size())
		{
			return;
		}
		data->profiler_window.selected_thread_index = index;
		data->profiler_window.first_function_index = 0;
		data->profiler_window.scroll_accumulator = 0.0f;
	}

	void GUIRegistry::updateProfilerWindow()
	{
		getProfilerRegistry().copySnapshots(data->profiler_window.snapshots);
		GUIGridData& tabs = getGUISystem().getGrid(data->profiler_window.tabs);
		tabs.item_count = static_cast<uint32>(data->profiler_window.snapshots.size());
		GUIGridData& function_list = getGUISystem().getGrid(data->profiler_window.function_list);
		function_list.item_count = 0;
		if(data->profiler_window.snapshots.empty())
		{
			getGUISystem().getText(data->profiler_window.title).text = "PROFILER  waiting for thread samples";
			return;
		}
		if(data->profiler_window.selected_thread_index >= data->profiler_window.snapshots.size())
		{
			data->profiler_window.selected_thread_index = 0;
		}
		const ThreadProfilerSnapshot& snapshot = data->profiler_window.snapshots[data->profiler_window.selected_thread_index];
		String title("PROFILER  ");
		title.append(snapshot.thread_name == nullptr ? "THREAD" : snapshot.thread_name);
		title.append("  ");
		const uint64 whole_cycle_milliseconds = static_cast<uint64>(snapshot.average_cycle_milliseconds);
		const uint32 cycle_hundredths = static_cast<uint32>(
			(snapshot.average_cycle_milliseconds - whole_cycle_milliseconds) * 100.0);
		formatAppend(title, "%.", whole_cycle_milliseconds);
		if(cycle_hundredths < 10)
		{
			title << '0';
		}
		const size_t sample_count = snapshot.functions.size() + (snapshot.unprofiled_milliseconds > 0.0 ? 1 : 0);
		formatAppend(title, "% ms/cycle  % samples  (scroll to browse)", cycle_hundredths, sample_count);
		getGUISystem().getText(data->profiler_window.title).text = static_cast<String&&>(title);
		const size_t maximum_start = sample_count > data->profiler_window.visible_function_count
			? sample_count - data->profiler_window.visible_function_count : 0;
		data->profiler_window.first_function_index = glm::min(data->profiler_window.first_function_index, maximum_start);
		const size_t remaining = sample_count - data->profiler_window.first_function_index;
		function_list.item_count = static_cast<uint32>(glm::min(remaining,
			static_cast<size_t>(data->profiler_window.visible_function_count)));
		GUIElementData& list_element = getGUISystem().getElement(data->profiler_window.function_list);
		if(!getGUISystem().getElement(data->profiler_window.panel).flags.get(GUIElementFlags::visible))
		{
			return;
		}
		const vec2 cursor = getInputController().getCursorPosPx();
		if(cursor.x < list_element.screen_pos_px.x || cursor.y < list_element.screen_pos_px.y
			|| cursor.x >= list_element.screen_pos_px.x + list_element.size_px.x
			|| cursor.y >= list_element.screen_pos_px.y + list_element.size_px.y)
		{
			return;
		}
		data->profiler_window.scroll_accumulator += getInputController().consumeMouseScrollDelta();
		while(data->profiler_window.scroll_accumulator >= 1.0f)
		{
			data->profiler_window.first_function_index = data->profiler_window.first_function_index > data->profiler_window.visible_function_count
				? data->profiler_window.first_function_index - data->profiler_window.visible_function_count : 0;
			data->profiler_window.scroll_accumulator -= 1.0f;
		}
		while(data->profiler_window.scroll_accumulator <= -1.0f)
		{
			data->profiler_window.first_function_index = glm::min(maximum_start,
				data->profiler_window.first_function_index + data->profiler_window.visible_function_count);
			data->profiler_window.scroll_accumulator += 1.0f;
		}
		const size_t updated_remaining = sample_count - data->profiler_window.first_function_index;
		function_list.item_count = static_cast<uint32>(glm::min(updated_remaining,
			static_cast<size_t>(data->profiler_window.visible_function_count)));
	}
}

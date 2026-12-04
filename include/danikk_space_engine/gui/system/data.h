#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/gui/system/style.h>
#include <danikk_framework/bit_array.h>
#include <functional>

namespace danikk_space_engine
{
	using danikk_framework::BitArray32;
	using GUIElementId = uint32;
	constexpr GUIElementId no_gui_element = UINT32_MAX;
	constexpr GUIElementId gui_root_id = 0;

	enum GUIElementFlags
	{
		visible,
		draggable,
		absolute_recalc
	};

	enum class GUIElementType : uint8
	{
		container,
		text,
		rectangle,
		grid
	};

	struct GUITextData
	{
		String text;
		TextStyle* style = &default_text_style;
	};

	struct GUIRectangleData
	{
		DrawStyle* draw_style = nullptr;
		BorderDrawStyle* border_draw_style = nullptr;
	};

	struct GUIGridData
	{
		uint32 column_count = 1;
		uint32 item_count = 0;
		vec2 cell_size_px = vec2(0.0f);
		vec2 cell_gap_px = vec2(0.0f);
		uint32 selected_index = UINT32_MAX;
		std::function<void(uint32, vec2, vec2)> draw_cell;
		std::function<void(uint32)> on_cell_click;
	};

	union GUIElementPayload
	{
		GUITextData text;
		GUIRectangleData rectangle;
		GUIGridData grid;

		GUIElementPayload() {}
		~GUIElementPayload() {}
	};

	struct GUIElementData
	{
		using TextWriter = void (*)(const void*, String&);

		DynamicArray<GUIElementId> child_ids;
		GUIElementId parent_id = no_gui_element;
		GUIElementType type = GUIElementType::container;
		GUIElementPayload payload;
		BitArray32 flags = BitArray32(0b0101);
		int32 anchor = 0;
		vec2 offset_px = vec2(0.0f);
		vec2 screen_pos_px = vec2(0.0f);
		vec2 size_px = vec2(0.0f);
		const char* name = "NONE";
		const void* text_source = nullptr;
		TextWriter text_writer = nullptr;
		std::function<void()> on_click;
		std::function<void(vec2, vec2)> draw_callback;

		GUIElementData();
		explicit GUIElementData(GUIElementType type);
		GUIElementData(const GUIElementData&) = delete;
		GUIElementData& operator=(const GUIElementData&) = delete;
		GUIElementData(GUIElementData&& other) noexcept;
		GUIElementData& operator=(GUIElementData&&) = delete;
		~GUIElementData();

		void bind(const void* source, TextWriter writer);
		void unbind();
	};
}

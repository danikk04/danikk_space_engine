#pragma once

#include <danikk_framework/assert.h>

namespace danikk_space_engine
{
	struct GUIAnchor
	{
		static constexpr int none = 0;
		static constexpr int top = 1;
		static constexpr int top_right = 2;
		static constexpr int right = 3;
		static constexpr int down_right = 4;
		static constexpr int down = 5;
		static constexpr int down_left = 6;
		static constexpr int left = 7;
		static constexpr int top_left = 8;
		static constexpr int center = 9;
	};

	struct TextAnchor
	{
		static constexpr int none = 0;
		static constexpr int multiline = 1;
		static constexpr int center = 2;
	};

	inline vec2 applyAnchor(vec2 offset_px, vec2 size_px, vec2 parent_size_px, int anchor)
	{
		const vec2 available = parent_size_px - size_px;
		switch(anchor)
		{
			case GUIAnchor::top: return vec2(available.x * 0.5f + offset_px.x, offset_px.y);
			case GUIAnchor::top_right: return vec2(available.x - offset_px.x, offset_px.y);
			case GUIAnchor::right: return vec2(available.x - offset_px.x, available.y * 0.5f + offset_px.y);
			case GUIAnchor::down_right: return available - offset_px;
			case GUIAnchor::down: return vec2(available.x * 0.5f + offset_px.x, available.y - offset_px.y);
			case GUIAnchor::down_left: return vec2(offset_px.x, available.y - offset_px.y);
			case GUIAnchor::left: return vec2(offset_px.x, available.y * 0.5f + offset_px.y);
			case GUIAnchor::center: return available * 0.5f + offset_px;
			default: return offset_px;
		}
	}
}

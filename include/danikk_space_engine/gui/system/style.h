#pragma once
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/gui/system/anchor.h>

namespace danikk_space_engine
{
	class Font;

	struct DrawStyle
	{
		vec4 color = vec4(1);

	};

	struct BorderDrawStyle : DrawStyle
	{
		vec2 width_px = vec2(2.0f);

		BorderDrawStyle();

	};

	struct TextStyle : DrawStyle
	{
		Font* font = nullptr;
		float char_height_px = 24.0f;
		float char_width_px = 24.0f;
		float char_spacing_px = 0.00f;
		int16 anchor = TextAnchor::center;
		uint16 max_char_count = 300;
		TextStyle() = default;


	};

	extern BorderDrawStyle default_border_draw_style;
	extern DrawStyle default_draw_style;
	extern TextStyle default_text_style;


	void setDefaultFont(Font& font);

	void setDefaultCharSize(float height, float width);

	void setDefaultCharInterval(float value);
}

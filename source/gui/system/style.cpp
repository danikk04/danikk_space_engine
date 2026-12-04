#include <danikk_space_engine/gui/system/style.h>

namespace danikk_space_engine
{
	BorderDrawStyle default_border_draw_style;
	DrawStyle default_draw_style;
	TextStyle default_text_style;

	BorderDrawStyle::BorderDrawStyle()
	{
		color = vec4(0.0f, 0.0f, 0.0f, 1.0f);
	}

	void setDefaultFont(Font& font)
	{
		default_text_style.font = &font;
	}

	void setDefaultCharSize(float height, float width)
	{
		default_text_style.char_height_px = height;
		default_text_style.char_width_px = width;
	}

	void setDefaultCharInterval(float value)
	{
		default_text_style.char_spacing_px = value;
	}
}

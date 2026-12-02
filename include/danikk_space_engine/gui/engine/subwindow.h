#pragma once

#include <danikk_space_engine/gui/engine/gui.h>

namespace danikk_space_engine
{
	class SubWindow : public GUIElement
	{
	public:
		GUIElement header;
		GUIElement title;
		GUIElement close_button;

		GUIElement body;

		SubWindow();

		GUIElement& operator=(const GUIElement&) = delete;

		GUIElement& operator=(const GUIElement&&) = delete;

		~SubWindow() = default;
	};
}

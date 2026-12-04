#pragma once

#include <danikk_space_engine/gui/engine/gui.h>

namespace danikk_space_engine
{
	struct SubWindow
	{
		GUIElementId root = no_gui_element;
		GUIElementId header = no_gui_element;
		GUIElementId title = no_gui_element;
		GUIElementId close_button = no_gui_element;
		GUIElementId body = no_gui_element;

		SubWindow();
	};
}

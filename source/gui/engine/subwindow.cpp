#include <danikk_space_engine/gui/engine/subwindow/subwindow.h>

namespace danikk_space_engine
{
	SubWindow::SubWindow()
	{
		border_draw_style = &default_border_draw_style;
		flags.set(GUIElementFlags::draggable, true);
	}
}

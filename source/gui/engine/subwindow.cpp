#include <danikk_space_engine/gui/engine/subwindow.h>

namespace danikk_space_engine
{
	SubWindow::SubWindow()
	{
		GUISystem& gui_system = getGUISystem();
		root = gui_system.createElement(GUIElementType::rectangle);
		header = gui_system.createElement(GUIElementType::rectangle);
		title = gui_system.createElement(GUIElementType::text);
		close_button = gui_system.createElement(GUIElementType::rectangle);
		body = gui_system.createElement(GUIElementType::rectangle);
		gui_system.addChild(root, header);
		gui_system.addChild(header, title);
		gui_system.addChild(root, close_button);
		gui_system.addChild(root, body);
		gui_system.getElement(root).flags.set(GUIElementFlags::draggable, true);
	}
}

#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/gui/view/gui_internal.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/localization/system.h>

namespace danikk_space_engine
{
	void GUI::init()
	{
		getGUISystem().init();
		define(getControllerSystem());
		compose();
		bind();
		addMessage(getLocalizationSystem().getText(LocalizationTextId::notice_hello_world));
	}
}

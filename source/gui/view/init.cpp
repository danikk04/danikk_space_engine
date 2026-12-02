#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/gui/view/gui_internal.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	void GUI::init(World& world)
	{
		define(world.getControllerSystem());
		compose();
		bind(world);
		addMessage(getLocalizationSystem().getText(LocalizationTextId::notice_hello_world));
	}
}

#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/registry_impl.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/localization/system.h>

namespace danikk_space_engine
{
	void GUIRegistry::init()
	{
		getGUISystem().init();
		define();
		compose();
		layout();
		bind();
		addMessage(getLocalizationSystem().getText(LocalizationTextId::notice_hello_world));
	}
}

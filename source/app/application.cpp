#include <danikk_framework/memory.h>
#include <danikk_space_engine/app/input.h>
#include <danikk_space_engine/app/runtime.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/assets/human_skin.h>
#include <danikk_space_engine/assets/internal/data_manager.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/gui/engine/gui.h>
#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/gui/view/world_info.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/render/internal/gl_object_manager.h>
#include <danikk_space_engine/render/render_statistics.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/world.h>

#include "internal.h"

namespace danikk_space_engine
{
	void frame(World& world)
	{
		PROFILER_WATCH();
		beginRenderStatisticsFrame();
		gui.tick();
		if(getKeyboardState(keyboard_buttons::escape) == button_states::press)
		{
			exit();
		}
		world.tick();
		gui.setWorldActionInfo(getWorldActionInfo(world.getControllerSystem()));
		world.render();
		renderGUI();
	}

	void shutdownApplication(World& world)
	{
		config.save();
		danikk_framework::shutdownTaskPool();
		world.shutdown();
		getLocalizationSystem().shutdown();
	}
}

#include <danikk_framework/memory.h>
#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/assets/minecraft_skin.h>
#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/systems/controller/controller.h>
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
		gui.setWorldActionInfo(getWorldActionInfo(getControllerSystem()));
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

#include <danikk_framework/misc/main.h>
#include <danikk_framework/memory.h>
#include <danikk_framework/thread.h>
#include <functional>
#include <thread>

#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/assets/minecraft_skin.h>
#include <danikk_space_engine/assets/internal/data_manager.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/render/internal/gl_object_manager.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/world.h>
#include "internal.h"

using namespace danikk_space_engine;

DECLARE_MAIN
{
	World world;
	Window& window = getWindow();
	baseInit();
	initDataManager();
	launchCheckRSSDiff(window.init());
	launchCheckRSSDiff(window.initGraphicsApi());
	danikk_framework::initializeTaskPool(8);
	getLocalizationSystem().init();
	window.setTitle(getLocalizationSystem().getText(LocalizationTextId::window_title));
	config.load();
	profiler::setMinimumScopeTimeMilliseconds(settings.minimum_profile_time_ms);
	initGlObjectManager();
	launchCheckRSSDiff(getStaticAssetCollection().load());
	launchCheckRSSDiff(getMinecraftSkinCollection().load());
	launchCheckRSSDiff(loadMaterials());
	world.init();
	gui.init(world);
	getStaticAssetCollection().base2d_shader.use();
	std::thread tick_thread(tickMainLoop, std::ref(world));
	try
	{
		frameMainLoop(world);
	}
	catch(...)
	{
		danikk_space_engine::internal::stopTickMainLoop();
		tick_thread.join();
		window.makeContextCurrent();
		throw;
	}
	danikk_space_engine::internal::stopTickMainLoop();
	tick_thread.join();
	window.makeContextCurrent();
	shutdownApplication(world);
	window.shutdown();
	return 0;
}

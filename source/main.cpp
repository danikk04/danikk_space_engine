#include <cstdlib>
#include <danikk_space_engine/systems/world_body/system.h>
#include <cmath>
#include <cstdio>
#include <limits>

#include <danikk_engine/profiler.h>
#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/gui/engine/gui.h>
#include <danikk_space_engine/gui/view/world_info.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/assets/human_skin.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/human/damageable.h>
#include <danikk_space_engine/systems/human/human.h>
#include <danikk_space_engine/material.h>
#include <danikk_engine/danikk_engine.h>
#include <danikk_engine/dynamic_mesh.h>
#include <danikk_engine/input.h>
#include <danikk_engine/render_statistics.h>
#include <danikk_framework/memory.h>
#include <danikk_framework/thread.h>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/human/system.h>

namespace danikk_engine_game
{
	using namespace danikk_space_engine;

	namespace
	{
		World world;

	}

    /** @brief Keeps the engine lifecycle callback after removing the optional NPC diagnostics scenario. */
    void pre_begin()
    {
    }

	/**
	 * @brief Saves configuration and shuts down world-owned resources.
	 *
	 * Configuration is persisted before World::shutdown() releases meshes while the graphics context is still alive.
	 */
	void end()
	{
		config.save();
		danikk_framework::shutdownTaskPool();
		world.shutdown();
		getLocalizationSystem().shutdown();
	}

    /**
	 * @brief Attempts to load settings, initializes shared assets and UI, then creates the world.
	 * @details Graphics context creation is managed by the framework before this callback. The
	 * callback sets the window title, attempts to load `settings.cfg`, loads shared assets,
	 * item/human catalogs and human skins, then loads built-in materials. It next defines and composes the debug
	 * label, initializes World and its base scenario, and finally
	 * selects the base 2D shader for GUI rendering. A missing settings file leaves the defaults in
	 * use. The return value of `config.load()` is not checked here, so startup continues after a
	 * configuration read or parse error.
     */
    void begin()
    {
		danikk_framework::initializeTaskPool(8);
		getLocalizationSystem().init();
		setWindowTitle(getLocalizationSystem().getText(LocalizationTextId::window_title));
		config.load();
		danikk_engine::profiler::setMinimumScopeTimeMilliseconds(settings.minimum_profile_time_ms);
		launchCheckRSSDiff(static_asset_collection.load());
		launchCheckRSSDiff(loadHumanSkins());
		launchCheckRSSDiff(loadMaterials());
		world.init();
		gui.init(world);
		gui.addMessage(getLocalizationSystem().getText(LocalizationTextId::notice_hello_world));
    	static_asset_collection.base2d_shader.use();
    }

    /**
     * @brief Executes one application frame in GUI, input, simulation, and rendering order.
     */
    void frame()
    {
		PROFILER_WATCH();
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
}

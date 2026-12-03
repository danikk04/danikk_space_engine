#include <chrono>

#include <glad/glad.h>

#include <danikk_framework/argv.h>
#include <danikk_framework/datetime.h>
#include <danikk_framework/filesystem.h>
#include <danikk_framework/log.h>
#include <danikk_framework/memory.h>
#include <danikk_framework/thread.h>
#include <danikk_framework/trace.h>

#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/assets/minecraft_skin.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/gui/engine/gui.h>
#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/gui/view/world_info.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/render/internal/gl_object_manager.h>
#include <danikk_space_engine/render/render_statistics.h>
#include <danikk_space_engine/scenario/base.h>
#include <danikk_space_engine/systems/bullet/system.h>
#include <danikk_space_engine/systems/bullet_render/system.h>
#include <danikk_space_engine/systems/build_object/system.h>
#include <danikk_space_engine/systems/build_part/system.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/environment/environment.h>
#include <danikk_space_engine/systems/faction/faction.h>
#include <danikk_space_engine/systems/human/system.h>
#include <danikk_space_engine/systems/human_render/system.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/systems/physics/physics.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/raycast/raycast.h>
#include <danikk_space_engine/systems/save/system.h>
#include <danikk_space_engine/systems/scalar_field_planet_render/system.h>
#include <danikk_space_engine/systems/unit/unit.h>
#include <danikk_space_engine/systems/world_action/system.h>
#include <danikk_space_engine/systems/world_body/system.h>

using namespace danikk_framework;

namespace danikk_space_engine
{
	namespace
	{
		constexpr float target_loop_frequency_hz = 60.0f;

		void executeTickCycle(void* context)
		{
			Runtime& runtime = *static_cast<Runtime*>(context);
			Window& window = getWindow();
			window.makeContextCurrent();
			try
			{
				runtime.tick();
				runtime.advanceTick();
			}
			catch(...)
			{
				window.releaseContext();
				throw;
			}
			window.releaseContext();
		}

		void executeFrameCycle(void* context)
		{
			Runtime& runtime = *static_cast<Runtime*>(context);
			Window& window = getWindow();
			window.makeContextCurrent();
			try
			{
				const ivec2 framebuffer_size = window.getFramebufferSize();
				glViewport(0, 0, framebuffer_size.x, framebuffer_size.y);
				glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
				runtime.render();
				getInputController().endFrame();
				window.swapBuffers();
				runtime.updateFrameTimestamp();
			}
			catch(...)
			{
				window.releaseContext();
				throw;
			}
			window.releaseContext();
		}
	}

	Runtime::Runtime() : game_time(0.0f), tick_timestamp_seconds(0.0), frame_timestamp_ms(0), tick_timestamp_ms(0)
	{
		traceSegfault();
		log_config.log_to_dir = false;
		log_config.log_to_file = true;
		configureLog();
		argv::log();
		formatLogInfo("BIT : %", sizeof(size_t) * 8);
		danikk_framework::default_random.init();
		cwdToExd();
		formatLogInfo("CWD : %", getExecutableDirectory().c_string());

		Window& window = getWindow();
		launchCheckRSSDiff(window.init());
		launchCheckRSSDiff(window.initGraphicsApi());
		danikk_framework::initializeTaskPool(8);
		getLocalizationSystem().init();
		window.setTitle(getLocalizationSystem().getText(LocalizationTextId::window_title));
		config.load();
		initGlObjectManager();
		launchCheckRSSDiff(getStaticAssetCollection().load());
		launchCheckRSSDiff(getMinecraftSkinCollection().load());
		launchCheckRSSDiff(loadMaterials());

		getCameraSystem().init();
		getPlanetSystem().init();
		getBuildObjectSystem().init();
		getBuildPartSystem().init();
		getWorldBodySystem().init();
		getBulletSystem().init();
		getBulletRenderSystem().init();
		getWorldActionSystem().init();
		getUnitSystem().init();
		getHumanSystem().init();
		getHumanRenderSystem().init();
		getFactionSystem().init();
		getEnvironmentSystem().init();
		getPhysicsSystem().init();
		getControllerSystem().init();
		getRaycastSystem().init();
		getSaveSystem().init();
		startBaseScenario();
		getScalarFieldPlanetRenderSystem().init();
		gui.init();
		getStaticAssetCollection().base2d_shader.use();
	}

	Runtime::~Runtime()
	{
		frame_loop.requestStop();
		tick_loop.requestStop();
		frame_loop.join();
		tick_loop.join();
		getWindow().makeContextCurrent();
		config.save();
		danikk_framework::shutdownTaskPool();
		getCameraSystem().shutdown();
		getControllerSystem().shutdown();
		getPlanetSystem().shutdown();
		getScalarFieldPlanetRenderSystem().shutdown();
		getEnvironmentSystem().shutdown();
		getPhysicsSystem().shutdown();
		getRaycastSystem().shutdown();
		getSaveSystem().shutdown();
		getWorldBodySystem().shutdown();
		getBulletSystem().shutdown();
		getWorldActionSystem().shutdown();
		getBuildObjectSystem().shutdown();
		getBuildPartSystem().shutdown();
		getFactionSystem().shutdown();
		getUnitSystem().shutdown();
		getHumanSystem().shutdown();
		getHumanRenderSystem().shutdown();
		getBulletRenderSystem().shutdown();
		getLocalizationSystem().shutdown();
		getWindow().shutdown();
	}

	Runtime& getRuntime()
	{
		static Runtime runtime;
		return runtime;
	}

	void Runtime::start()
	{
		Window& window = getWindow();
		window.releaseContext();
		tick_loop.start("TICK", target_loop_frequency_hz, executeTickCycle, this);
		frame_loop.start("FRAME", target_loop_frequency_hz, executeFrameCycle, this);
		Profiler& profiler = getThreadProfiler();
		profiler.setCycleName("runtime controller");
		profiler.setMinimumScopeTimeMilliseconds(settings.minimum_profile_time_ms);
		while(!window.shouldClose())
		{
			profiler.beginCycle();
			getInputController().beginFrame();
			{
				const auto scope = Watcher::create("glfwPollEvents");
				window.pollEvents();
			}
			gui.tick();
			if(getInputController().wasKeyboardButtonPressed(keyboard_buttons::escape))
			{
				window.requestClose();
			}
			tick_loop.executeAndWait();
			frame_loop.executeAndWait();
			profiler.endCycle();
		}
	}

	void Runtime::tick()
	{
		getCameraSystem().validateBinding();
		PROFILER_WATCH();
		getBulletSystem().tick();
		getControllerSystem().tick();
		getHumanSystem().tick();
		getUnitSystem().tick();
		getPhysicsSystem().tick();
		getScalarFieldPlanetRenderSystem().tick();
		getBuildObjectSystem().tick();
	}

	void Runtime::render()
	{
		PROFILER_WATCH();
		beginRenderStatisticsFrame();
		gui.setWorldActionInfo(getWorldActionInfo(getControllerSystem()));
		getCameraSystem().validateBinding();
		getEnvironmentSystem().render();
		getBuildObjectSystem().render();
		getBulletRenderSystem().render();
		getHumanRenderSystem().render();
		getScalarFieldPlanetRenderSystem().render();
		getControllerSystem().render();
		getUnitSystem().render();
		glDepthRange(0.0, 1.0);
		renderGUI();
	}

	float Runtime::gameTime() const
	{
		return game_time.load();
	}

	uint32 Runtime::getTimeStampMsFrame() const
	{
		return frame_timestamp_ms.load();
	}

	uint32 Runtime::getTimeStampMsTick() const
	{
		return tick_timestamp_ms.load();
	}

	float Runtime::getTimeFactor() const
	{
		return glm::cos(game_time.load() * 2.0f * pi);
	}

	uint32 Runtime::getFPS() const
	{
		return static_cast<uint32>(frame_loop.getMeasuredFrequencyHz() + 0.5f);
	}

	uint32 Runtime::getTPS() const
	{
		return static_cast<uint32>(tick_loop.getMeasuredFrequencyHz() + 0.5f);
	}

	float Runtime::getTargetFPS() const
	{
		return frame_loop.getTargetFrequencyHz();
	}

	float Runtime::getTargetFrameDelay() const
	{
		return 1.0f / tick_loop.getTargetFrequencyHz();
	}

	uint64 Runtime::frameCount() const
	{
		return frame_loop.getExecutionCount();
	}

	void Runtime::updateFrameTimestamp()
	{
		using Clock = std::chrono::steady_clock;
		const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch());
		frame_timestamp_ms.store(static_cast<uint32>(elapsed.count()));
	}

	void Runtime::advanceTick()
	{
		game_time.store(game_time.load() + getTargetFrameDelay());
		tick_timestamp_seconds += static_cast<double>(getTargetFrameDelay());
		tick_timestamp_ms.store(static_cast<uint32>(static_cast<uint64>(tick_timestamp_seconds * 1000.0)));
	}
}

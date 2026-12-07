#include <danikk_framework/argv.h>
#include <danikk_framework/datetime.h>
#include <danikk_framework/filesystem.h>
#include <danikk_framework/log.h>
#include <danikk_framework/memory.h>
#include <danikk_framework/thread.h>
#include <danikk_framework/trace.h>

#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/assets/static_asset_collection.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/render/planet_upscale_renderer.h>
#include <danikk_space_engine/render/raycast_renderer.h>
#include <danikk_space_engine/gui/system/gui.h>
#include <danikk_space_engine/gui/system/renderer.h>
#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/world_info.h>
#include <danikk_space_engine/systems/material/system.h>
#include <danikk_space_engine/item/definition.h>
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
#include <danikk_space_engine/render/planet_lod_window_manager.h>
#include <danikk_space_engine/render/planet_render_selector.h>
#include <danikk_space_engine/systems/raycast/raycast.h>
#include <danikk_space_engine/systems/save/system.h>
#include <danikk_space_engine/systems/unit/unit.h>
#include <danikk_space_engine/systems/world_action/system.h>
#include <danikk_space_engine/systems/world_body/system.h>

using namespace danikk_framework;

namespace danikk_space_engine
{
	void Runtime::prepareFrameRenderers(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index)
	{
		getRaycastRenderer().prepareFrame(command_buffer, extent, frame_index);
	}

	void Runtime::recordFrameRenderers(VkCommandBuffer command_buffer, const VkExtent2D& extent)
	{
		getPlanetUpscaleRenderer().render(command_buffer, extent);
		getGUIRenderer().render(command_buffer, extent);
	}

	void Runtime::updateFramePipelines(bool is_rebuilding)
	{
		if(is_rebuilding)
		{
			getRaycastRenderer().rebuildPipeline();
			getPlanetUpscaleRenderer().rebuildPipeline();
			getGUIRenderer().rebuildPipeline();
		}
		else
		{
			getRaycastRenderer().releasePipeline();
			getPlanetUpscaleRenderer().releasePipeline();
			getGUIRenderer().releasePipeline();
		}
	}

	Runtime::Runtime()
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

		getConfig().load();
		Window& window = getWindow();
		window.init();
		getVulkanContext().init(window);
		getStaticAssetCollection().load();
		getGUIRenderer().init();
		getPlanetRenderSelector();
		getPlanetLodWindowManager();
		danikk_framework::initializeTaskPool(8);
		getLocalizationSystem().init();
		window.setTitle(getLocalizationSystem().getText(LocalizationTextId::window_title));
		loadItemCatalog();
		getMaterialSystem().load();

		getCameraSystem().init();
		getPlanetSystem().init();
		getRaycastRenderer().init();
		getPlanetUpscaleRenderer().init();
		getBuildObjectSystem().init();
		getBuildPartSystem().init();
		getWorldBodySystem().init();
		getBulletSystem().init();
		getWorldActionSystem().init();
		getUnitSystem().init();
		getHumanSystem().init();
		getFactionSystem().init();
		getEnvironmentSystem().init();
		getPhysicsSystem().init();
		getControllerSystem().init();
		getRaycastSystem().init();
		getSaveSystem().init();
		startBaseScenario();
		gui_registry.init();
	}

	Runtime::~Runtime()
	{
		frame_loop.requestStop();
		tick_loop.requestStop();
		frame_loop.join();
		tick_loop.join();
		getVulkanContext().waitIdle();
		getPlanetLodWindowManager().shutdown();
		getPlanetRenderSelector().shutdown();
		getPlanetUpscaleRenderer().shutdown();
		getRaycastRenderer().shutdown();
		getMaterialSystem().shutdown();
		getConfig().save();
		danikk_framework::shutdownTaskPool();
		getCameraSystem().shutdown();
		getControllerSystem().shutdown();
		getPlanetSystem().shutdown();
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
		getGUISystem().shutdown();
		getLocalizationSystem().shutdown();
		getGUIRenderer().shutdown();
		getStaticAssetCollection().shutdown();
		getVulkanContext().shutdown();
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
		tick_loop.start(*this);
		frame_loop.start(*this);
		Profiler& profiler = getThreadProfiler();
		profiler.setCycleName("runtime controller");
		profiler.setMinimumScopeTimeMilliseconds(getSettings().getMinimumProfileTimeMs());
		try
		{
			while(!window.shouldClose() && !tick_loop.hasFailed() && !frame_loop.hasFailed())
			{
				profiler.beginCycle();
				{
					const auto scope = Watcher::create("glfwWaitEventsTimeout");
					window.waitEventsTimeout(1.0f / 120.0f);
				}
				getInputController().applyPendingWindowChanges();
				profiler.endCycle();
			}
		}
		catch(...)
		{
			tick_loop.requestStop();
			frame_loop.requestStop();
			tick_loop.join();
			frame_loop.join();
			throw;
		}
		tick_loop.requestStop();
		frame_loop.requestStop();
		tick_loop.join();
		frame_loop.join();
		tick_loop.rethrowFailure();
		frame_loop.rethrowFailure();
	}

	void Runtime::tick()
	{
		getInputController().beginTick();
		gui_registry.tick();
		if(getInputController().wasKeyboardButtonPressed(keyboard_buttons::escape))
		{
			getWindow().requestClose();
		}
		getCameraSystem().validateBinding();
		PROFILER_WATCH();
		getBulletSystem().tick();
		getControllerSystem().tick();
		getHumanSystem().tick();
		getUnitSystem().tick();
		getPhysicsSystem().tick();
		getPlanetRenderSelector().tick();
	}

	void Runtime::render()
	{
		getVulkanContext().render(getWindow(), Runtime::prepareFrameRenderers,
			Runtime::recordFrameRenderers, Runtime::updateFramePipelines);
	}

	float Runtime::gameTime() const
	{
		return static_cast<float>(tick_loop.getSimulationTimeSeconds());
	}

	uint32 Runtime::getTimeStampMsFrame() const
	{
		return frame_loop.getTimestampMs();
	}

	uint32 Runtime::getTimeStampMsTick() const
	{
		return tick_loop.getTimestampMs();
	}

	float Runtime::getTimeFactor() const
	{
		return glm::cos(static_cast<float>(tick_loop.getSimulationTimeSeconds()) * 2.0f * pi);
	}

	uint32 Runtime::getFPS() const
	{
		return static_cast<uint32>(frame_loop.getMeasuredFrequencyHz() + 0.5f);
	}

	uint32 Runtime::getTPS() const
	{
		return static_cast<uint32>(tick_loop.getMeasuredFrequencyHz() + 0.5f);
	}

	uint32 Runtime::getTargetFPS() const
	{
		return getSettings().getMaxFPS();
	}

	float Runtime::getTargetFrameDelay() const
	{
		return tick_loop.getDeltaSeconds();
	}

	uint64 Runtime::frameCount() const
	{
		return frame_loop.getFrameCount();
	}
}

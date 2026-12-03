#include <chrono>

#include <glad/glad.h>

#include <danikk_framework/memory.h>
#include <danikk_framework/thread.h>

#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/gui/view/gui.h>
#include "internal.h"

namespace danikk_space_engine
{
	template<typename Function>
	static void profileFramePhase(const char* name, const Function& action)
	{
		const auto scope = Watcher::create(name);
		action();
	}

	static void clearFrameBuffers()
	{
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	}

	static void pollWindowEvents()
	{
		getWindow().pollEvents();
	}

	static void swapWindowBuffers()
	{
		getWindow().swapBuffers();
	}

	void frameMainLoop()
	{
		using Clock = std::chrono::steady_clock;
		danikk_framework::thread_label = "FRAME";
		Window& window = getWindow();
		Profiler& profiler = getThreadProfiler();
		profiler.setCycleName("frame");
		profiler.setMinimumScopeTimeMilliseconds(settings.minimum_profile_time_ms);
		auto sample_start = Clock::now();
		uint32 completed_frames = 0;
		while(!window.shouldClose())
		{
			profiler.beginCycle();
			getInputController().beginFrame();
			profileFramePhase("glfwPollEvents", pollWindowEvents);
			gui.tick();
			if(getInputController().wasKeyboardButtonPressed(keyboard_buttons::escape))
			{
				window.requestClose();
			}
			internal::requestTick();
			profileFramePhase("glClear", clearFrameBuffers);
			getRuntime().render();
			getInputController().endFrame();
			profileFramePhase("glfwSwapBuffers", swapWindowBuffers);

			++completed_frames;
			const auto now = Clock::now();
			const auto elapsed = now - sample_start;
			if(elapsed >= std::chrono::seconds(1))
			{
				const double seconds = std::chrono::duration<double>(elapsed).count();
				getRuntime().setMeasuredFPS(static_cast<uint32>(completed_frames / seconds + 0.5));
				completed_frames = 0;
				sample_start = now;
			}

			getRuntime().advanceFrame();
			profiler.endCycle();
		}
	}
}

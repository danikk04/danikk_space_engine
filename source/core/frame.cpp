#include <chrono>

#include <glad/glad.h>

#include <danikk_framework/memory.h>

#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/world.h>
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
		Window::getWindow().pollEvents();
	}

	static void swapWindowBuffers()
	{
		Window::getWindow().swapBuffers();
	}

	void frameMainLoop(World& world)
	{
		using Clock = std::chrono::steady_clock;
		Window& window = Window::getWindow();
		auto sample_start = Clock::now();
		uint32 completed_frames = 0;
		while(!window.shouldClose())
		{
			profiler::beginFrame();
			internal::beginInputFrame();
			profileFramePhase("glfwPollEvents", pollWindowEvents);
			gui.tick();
			if(getKeyboardState(keyboard_buttons::escape) == button_states::press)
			{
				window.requestClose();
			}
			internal::requestTick();
			profileFramePhase("glClear", clearFrameBuffers);
			frame(world);
			internal::endInputFrame();
			profileFramePhase("glfwSwapBuffers", swapWindowBuffers);

			++completed_frames;
			const auto now = Clock::now();
			const auto elapsed = now - sample_start;
			if(elapsed >= std::chrono::seconds(1))
			{
				const double seconds = std::chrono::duration<double>(elapsed).count();
				internal::setMeasuredFPS(static_cast<uint32>(completed_frames / seconds + 0.5));
				completed_frames = 0;
				sample_start = now;
			}

			internal::advanceRuntimeFrame();
			profiler::endFrame();
		}
	}
}

#pragma once

#include <danikk_space_engine/core/runtime.h>

namespace danikk_space_engine
{
	class World;

	void baseInit();
	void frame(World& world);
	void frameMainLoop(World& world);
	void tickMainLoop(World& world);
	void shutdownApplication(World& world);

	namespace internal
	{
		void setMeasuredFPS(uint32 fps);
		void advanceRuntimeFrame();
		void advanceRuntimeTick();
		void requestTick();
		void stopTickMainLoop();
	}
}

#pragma once

#include <danikk_space_engine/app/runtime.h>

struct GLFWwindow;

namespace danikk_space_engine
{
	class World;

	void baseInit();
	void initGLFW();
	void initGLAD();
	void frame(World& world);
	void frameMainLoop(World& world);
	void tickMainLoop(World& world);
	void shutdownApplication(World& world);
	void makeGraphicsContextCurrent();
	void releaseGraphicsContext();
	void destroyGraphicsWindow();

	namespace internal
	{
		GLFWwindow* getGraphicsWindow();
		void setMeasuredFPS(uint32 fps);
		void advanceRuntimeFrame();
		void advanceRuntimeTick();
		void requestTick();
		void stopTickMainLoop();
	}
}

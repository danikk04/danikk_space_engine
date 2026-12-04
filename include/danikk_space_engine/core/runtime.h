#pragma once

#include <danikk_space_engine/core/frame_loop.h>
#include <danikk_space_engine/core/tick_loop.h>
#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	static constexpr size_t gl_version_major = 4;
	static constexpr size_t gl_version_minor = 3;

	class Runtime
	{
	public:
		~Runtime();
		Runtime(const Runtime&) = delete;
		Runtime& operator=(const Runtime&) = delete;

		void start();
		void tick();
		void render();

		float gameTime() const;
		uint32 getTimeStampMsFrame() const;
		uint32 getTimeStampMsTick() const;
		float getTimeFactor() const;
		uint32 getFPS() const;
		uint32 getTPS() const;
		uint32 getTargetFPS() const;
		float getTargetFrameDelay() const;
		uint64 frameCount() const;

	private:
		friend Runtime& getRuntime();

		Runtime();

		uint32 max_fps = 0;	/** Configured frame-rate limit. Zero leaves rendering uncapped. */
		FrameLoop frame_loop;
		TickLoop tick_loop;
	};

	Runtime& getRuntime();
}

#pragma once

#include <atomic>
#include <thread>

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
		float getTargetFPS() const;
		float getTargetFrameDelay() const;
		uint64 frameCount() const;

		void setMeasuredFPS(uint32 fps);
		void advanceFrame();
		void advanceTick();

	private:
		friend Runtime& getRuntime();

		Runtime();

		float target_fps;
		float target_frame_delay;
		uint32 measured_fps;
		std::atomic<float> game_time;
		double tick_timestamp_seconds;
		std::atomic<uint32> frame_timestamp_ms;
		std::atomic<uint32> tick_timestamp_ms;
		std::atomic<uint64> frame_count;
		std::thread tick_thread;
	};

	Runtime& getRuntime();
}

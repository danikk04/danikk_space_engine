#include <atomic>
#include <chrono>

#include <danikk_framework/argv.h>
#include <danikk_framework/datetime.h>
#include <danikk_framework/filesystem.h>
#include <danikk_framework/log.h>
#include <danikk_framework/trace.h>

#include <danikk_space_engine/core/runtime.h>
#include "internal.h"

using namespace danikk_framework;

namespace danikk_space_engine
{
	float target_fps = 60.0f;
	float target_fd = 1.0f / target_fps;

	namespace
	{
		uint32 measured_fps = 0;
		std::atomic<float> game_time = 0.0f;
		double tick_timestamp_seconds = 0.0;
		std::atomic<uint32> frame_timestamp_ms = 0;
		std::atomic<uint32> tick_timestamp_ms = 0;
		std::atomic<uint64> frame_count = 0;
	}

	void baseInit()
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
	}

	float gameTime()
	{
		return game_time.load();
	}

	uint32 getTimeStampMsFrame()
	{
		return frame_timestamp_ms.load();
	}

	uint32 getTimeStampMsTick()
	{
		return tick_timestamp_ms.load();
	}

	float getTimeFactor()
	{
		return glm::cos(game_time.load() * 2.0f * pi);
	}

	uint32 getFPS()
	{
		return measured_fps;
	}

	float getTargetFPS()
	{
		return target_fps;
	}

	float getTargetFrameDelay()
	{
		return target_fd;
	}

	uint64 frameCount()
	{
		return frame_count.load();
	}

	namespace internal
	{
		void setMeasuredFPS(uint32 fps)
		{
			measured_fps = fps;
		}

		void advanceRuntimeFrame()
		{
			using Clock = std::chrono::steady_clock;
			const auto elapsed = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch());
			frame_timestamp_ms.store(static_cast<uint32>(elapsed.count()));
			frame_count.fetch_add(1);
		}

		void advanceRuntimeTick()
		{
			game_time.store(game_time.load() + target_fd);
			tick_timestamp_seconds += static_cast<double>(getTargetFrameDelay());
			tick_timestamp_ms.store(static_cast<uint32>(static_cast<uint64>(tick_timestamp_seconds * 1000.0)));
		}
	}
}

#include <danikk_framework/argv.h>
#include <danikk_framework/datetime.h>
#include <danikk_framework/filesystem.h>
#include <danikk_framework/log.h>
#include <danikk_framework/trace.h>

#include <danikk_space_engine/app/runtime.h>
#include "internal.h"

using namespace danikk_framework;

namespace danikk_space_engine
{
	float target_fps = 60.0f;
	float target_fd = 1.0f / target_fps;

	namespace
	{
		uint32 measured_fps = 0;
		float game_time = 0.0f;
		double ms_timestamp_seconds = 0.0;
		uint32 ms_timestamp = 1;
		uint32 frame_count = 0;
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
		return game_time;
	}

	uint32 getMsTimestamp()
	{
		return ms_timestamp;
	}

	float getTimeFactor()
	{
		return glm::cos(game_time * 2.0f * pi);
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
		return frame_count;
	}

	namespace internal
	{
		void setMeasuredFPS(uint32 fps)
		{
			measured_fps = fps;
		}

		void advanceRuntimeFrame()
		{
			game_time += target_fd;
			ms_timestamp_seconds += static_cast<double>(getTargetFrameDelay());
			ms_timestamp = static_cast<uint32>(static_cast<uint64>(ms_timestamp_seconds * 1000.0));
			frame_count++;
		}
	}
}

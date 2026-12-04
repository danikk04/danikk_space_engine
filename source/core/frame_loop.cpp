#include <chrono>

#include <glad/glad.h>

#include <danikk_framework/thread.h>

#include <danikk_space_engine/config.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/frame_loop.h>
#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/window.h>

namespace danikk_space_engine
{
	FrameLoop::FrameLoop() : stop_requested(false), frame_count(0),
		measured_frequency_hz(0.0f), worker_exception(nullptr), timestamp_ms(0)
	{
	}

	FrameLoop::~FrameLoop()
	{
		requestStop();
		join();
	}

	void FrameLoop::start(Runtime& runtime)
	{
		if(worker_thread.joinable())
		{
			formatFatalError("Cannot start an already running FrameLoop");
		}
		std::lock_guard lock(mutex);
		stop_requested = false;
		frame_count.store(0);
		measured_frequency_hz.store(0.0f);
		worker_exception = nullptr;
		timestamp_ms.store(0);
		worker_thread = std::thread(&FrameLoop::workerLoop, this, &runtime);
	}

	void FrameLoop::requestStop()
	{
		{
			std::lock_guard lock(mutex);
			stop_requested = true;
		}
		condition.notify_all();
	}

	void FrameLoop::join()
	{
		if(worker_thread.joinable())
		{
			worker_thread.join();
		}
	}

	bool FrameLoop::hasFailed()
	{
		std::lock_guard lock(mutex);
		return worker_exception != nullptr;
	}

	void FrameLoop::rethrowFailure()
	{
		std::exception_ptr failure;
		{
			std::lock_guard lock(mutex);
			failure = worker_exception;
		}
		if(failure != nullptr)
		{
			std::rethrow_exception(failure);
		}
	}

	float FrameLoop::getMeasuredFrequencyHz() const
	{
		return measured_frequency_hz.load();
	}

	uint64 FrameLoop::getFrameCount() const
	{
		return frame_count.load();
	}

	uint32 FrameLoop::getTimestampMs() const
	{
		return timestamp_ms.load();
	}

	void FrameLoop::workerLoop(Runtime* runtime)
	{
		using Clock = std::chrono::steady_clock;
		danikk_framework::thread_label = "FRAME";
		Profiler& profiler = getThreadProfiler();
		profiler.setCycleName("FRAME");
		profiler.setMinimumScopeTimeMilliseconds(settings.minimum_profile_time_ms);
		auto sample_start = Clock::now();
		uint64 sample_frame_count = 0;
		const uint32 max_fps = runtime->getTargetFPS();
		const auto cycle_duration = max_fps == 0 ? Clock::duration::zero()
			: std::chrono::ceil<Clock::duration>(std::chrono::duration<double>(1.0 / max_fps));
		bool swap_interval_configured = false;
		std::unique_lock lock(mutex);
		while(!stop_requested)
		{
			lock.unlock();
			const auto frame_start = Clock::now();
			std::exception_ptr failure;
			Window& window = getWindow();
			profiler.beginCycle();
			try
			{
				window.makeContextCurrent();
				if(!swap_interval_configured)
				{
					window.setVsync(settings.vsync);
					swap_interval_configured = true;
				}
				const ivec2 framebuffer_size = window.getFramebufferSize();
				glViewport(0, 0, framebuffer_size.x, framebuffer_size.y);
				glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
				runtime->render();
				getInputController().endFrame();
				window.swapBuffers();
				const auto elapsed_ms = std::chrono::duration_cast<std::chrono::milliseconds>(Clock::now().time_since_epoch());
				timestamp_ms.store(static_cast<uint32>(elapsed_ms.count()));
				window.releaseContext();
			}
			catch(...)
			{
				failure = std::current_exception();
				window.releaseContext();
			}
			profiler.endCycle();
			const auto now = Clock::now();
			const auto elapsed = now - sample_start;
			lock.lock();
			if(failure != nullptr)
			{
				worker_exception = failure;
				stop_requested = true;
				lock.unlock();
				condition.notify_all();
				return;
			}
			const uint64 completed_frame_count = frame_count.fetch_add(1) + 1;
			if(elapsed >= std::chrono::seconds(1))
			{
				const double seconds = std::chrono::duration<double>(elapsed).count();
				const uint64 measured_frames = completed_frame_count - sample_frame_count;
				measured_frequency_hz.store(static_cast<float>(measured_frames / seconds));
				sample_frame_count = completed_frame_count;
				sample_start = now;
			}
			const auto next_cycle = frame_start + cycle_duration;
			while(!stop_requested && max_fps != 0 && Clock::now() < next_cycle)
			{
				condition.wait_until(lock, next_cycle);
			}
		}
		lock.unlock();
		condition.notify_all();
	}
}

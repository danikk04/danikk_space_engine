#include <chrono>

#include <danikk_framework/thread.h>

#include <danikk_space_engine/config.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/tick_loop.h>

namespace danikk_space_engine
{
	TickLoop::TickLoop() : target_frequency_hz(60.0f), delta_seconds(1.0f / target_frequency_hz),
		stop_requested(false), tick_count(0), measured_frequency_hz(0.0f), worker_exception(nullptr),
		simulation_time_seconds(0.0), timestamp_ms(0)
	{
	}

	TickLoop::~TickLoop()
	{
		requestStop();
		join();
	}

	void TickLoop::start(Runtime& runtime)
	{
		if(worker_thread.joinable())
		{
			formatFatalError("Cannot start an already running TickLoop");
		}
		std::lock_guard lock(mutex);
		stop_requested = false;
		tick_count.store(0);
		measured_frequency_hz.store(0.0f);
		worker_exception = nullptr;
		simulation_time_seconds.store(0.0);
		timestamp_ms.store(0);
		worker_thread = std::thread(&TickLoop::workerLoop, this, &runtime);
	}

	void TickLoop::requestStop()
	{
		{
			std::lock_guard lock(mutex);
			stop_requested = true;
		}
		condition.notify_all();
	}

	void TickLoop::join()
	{
		if(worker_thread.joinable())
		{
			worker_thread.join();
		}
	}

	bool TickLoop::hasFailed()
	{
		std::lock_guard lock(mutex);
		return worker_exception != nullptr;
	}

	void TickLoop::rethrowFailure()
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

	float TickLoop::getTargetFrequencyHz() const
	{
		return target_frequency_hz;
	}

	float TickLoop::getDeltaSeconds() const
	{
		return delta_seconds;
	}

	float TickLoop::getMeasuredFrequencyHz() const
	{
		return measured_frequency_hz.load();
	}

	uint64 TickLoop::getTickCount() const
	{
		return tick_count.load();
	}

	uint32 TickLoop::getTimestampMs() const
	{
		return timestamp_ms.load();
	}

	double TickLoop::getSimulationTimeSeconds() const
	{
		return simulation_time_seconds.load();
	}

	void TickLoop::workerLoop(Runtime* runtime)
	{
		using Clock = std::chrono::steady_clock;
		danikk_framework::thread_label = "TICK";
		Profiler& profiler = getThreadProfiler();
		profiler.setCycleName("TICK");
		profiler.setMinimumScopeTimeMilliseconds(getSettings().getMinimumProfileTimeMs());
		auto sample_start = Clock::now();
		uint64 sample_tick_count = 0;
		const auto cycle_duration = std::chrono::duration_cast<Clock::duration>(
			std::chrono::duration<double>(1.0 / target_frequency_hz));
		auto next_cycle = sample_start;
		std::unique_lock lock(mutex);
		while(!stop_requested)
		{
			lock.unlock();
			std::exception_ptr failure;
			profiler.beginCycle();
			try
			{
				runtime->tick();
				const double simulation_time = simulation_time_seconds.load() + delta_seconds;
				simulation_time_seconds.store(simulation_time);
				timestamp_ms.store(static_cast<uint32>(static_cast<uint64>(simulation_time * 1000.0)));
			}
			catch(...)
			{
				failure = std::current_exception();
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
			const uint64 completed_tick_count = tick_count.fetch_add(1) + 1;
			if(elapsed >= std::chrono::seconds(1))
			{
				const double seconds = std::chrono::duration<double>(elapsed).count();
				const uint64 measured_ticks = completed_tick_count - sample_tick_count;
				measured_frequency_hz.store(static_cast<float>(measured_ticks / seconds));
				sample_tick_count = completed_tick_count;
				sample_start = now;
			}
			next_cycle += cycle_duration;
			if(next_cycle <= now)
			{
				next_cycle = now + cycle_duration;
			}
			while(!stop_requested && Clock::now() < next_cycle)
			{
				condition.wait_until(lock, next_cycle);
			}
		}
		lock.unlock();
		condition.notify_all();
	}
}

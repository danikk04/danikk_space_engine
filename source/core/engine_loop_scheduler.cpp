#include <chrono>

#include <danikk_framework/thread.h>

#include <danikk_space_engine/config.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/core/engine_loop_scheduler.h>

namespace danikk_space_engine
{
	EngineLoopScheduler::EngineLoopScheduler() : name(nullptr), callback(nullptr), callback_context(nullptr),
		target_frequency_hz(60.0f), stop_requested(false), requested_execution_count(0), execution_count(0),
		measured_frequency_hz(0.0f), callback_exception(nullptr)
	{
	}

	EngineLoopScheduler::~EngineLoopScheduler()
	{
		requestStop();
		join();
	}

	void EngineLoopScheduler::start(const char* loop_name, float loop_target_frequency_hz, Callback loop_callback,
		void* loop_context)
	{
		if(worker_thread.joinable() || loop_name == nullptr || loop_callback == nullptr || loop_target_frequency_hz <= 0.0f)
		{
			formatFatalError("Invalid EngineLoopScheduler start parameters");
		}
		name = loop_name;
		target_frequency_hz = loop_target_frequency_hz;
		callback = loop_callback;
		callback_context = loop_context;
		stop_requested = false;
		requested_execution_count = 0;
		execution_count.store(0);
		measured_frequency_hz.store(0.0f);
		callback_exception = nullptr;
		worker_thread = std::thread(&EngineLoopScheduler::workerLoop, this);
	}

	void EngineLoopScheduler::executeAndWait()
	{
		std::unique_lock lock(mutex);
		if(!worker_thread.joinable() || stop_requested)
		{
			lock.unlock();
			formatFatalError("Cannot execute a stopped EngineLoopScheduler");
		}
		const uint64 requested_count = ++requested_execution_count;
		condition.notify_one();
		while(execution_count.load() < requested_count && callback_exception == nullptr && !stop_requested)
		{
			condition.wait(lock);
		}
		std::exception_ptr failure = callback_exception;
		callback_exception = nullptr;
		const bool stopped_before_execution = stop_requested && execution_count.load() < requested_count && failure == nullptr;
		lock.unlock();
		if(failure != nullptr)
		{
			std::rethrow_exception(failure);
		}
		if(stopped_before_execution)
		{
			formatFatalError("EngineLoopScheduler stopped before execution completed");
		}
	}

	void EngineLoopScheduler::requestStop()
	{
		{
			std::lock_guard lock(mutex);
			stop_requested = true;
		}
		condition.notify_all();
	}

	void EngineLoopScheduler::join()
	{
		if(worker_thread.joinable())
		{
			worker_thread.join();
		}
	}

	const char* EngineLoopScheduler::getName() const
	{
		return name;
	}

	float EngineLoopScheduler::getTargetFrequencyHz() const
	{
		return target_frequency_hz;
	}

	float EngineLoopScheduler::getMeasuredFrequencyHz() const
	{
		return measured_frequency_hz.load();
	}

	uint64 EngineLoopScheduler::getExecutionCount() const
	{
		return execution_count.load();
	}

	void EngineLoopScheduler::workerLoop()
	{
		using Clock = std::chrono::steady_clock;
		danikk_framework::thread_label = name;
		Profiler& profiler = getThreadProfiler();
		profiler.setCycleName(name);
		profiler.setMinimumScopeTimeMilliseconds(settings.minimum_profile_time_ms);
		auto sample_start = Clock::now();
		uint64 sample_execution_count = 0;
		std::unique_lock lock(mutex);
		while(true)
		{
			while(!stop_requested && execution_count.load() >= requested_execution_count)
			{
				condition.wait(lock);
			}
			if(stop_requested)
			{
				lock.unlock();
				condition.notify_all();
				return;
			}
			lock.unlock();
			std::exception_ptr failure;
			profiler.beginCycle();
			try
			{
				callback(callback_context);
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
				callback_exception = failure;
				stop_requested = true;
				lock.unlock();
				condition.notify_all();
				return;
			}
			const uint64 completed_count = execution_count.fetch_add(1) + 1;
			if(elapsed >= std::chrono::seconds(1))
			{
				const double seconds = std::chrono::duration<double>(elapsed).count();
				const uint64 measured_executions = completed_count - sample_execution_count;
				measured_frequency_hz.store(static_cast<float>(measured_executions / seconds));
				sample_execution_count = completed_count;
				sample_start = now;
			}
			lock.unlock();
			condition.notify_all();
			lock.lock();
		}
	}
}

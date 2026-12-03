#pragma once

#include <atomic>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	class EngineLoopScheduler
	{
	public:
		using Callback = void (*)(void*);

		EngineLoopScheduler();
		~EngineLoopScheduler();
		EngineLoopScheduler(const EngineLoopScheduler&) = delete;
		EngineLoopScheduler& operator=(const EngineLoopScheduler&) = delete;

		void start(const char* name, float target_frequency_hz, Callback callback, void* context);
		void executeAndWait();
		void requestStop();
		void join();

		const char* getName() const;
		float getTargetFrequencyHz() const;
		float getMeasuredFrequencyHz() const;
		uint64 getExecutionCount() const;

	private:
		void workerLoop();

		const char* name;
		Callback callback;
		void* callback_context;
		float target_frequency_hz;
		std::thread worker_thread;
		std::mutex mutex;
		std::condition_variable condition;
		bool stop_requested;
		uint64 requested_execution_count;
		std::atomic<uint64> execution_count;
		std::atomic<float> measured_frequency_hz;
		std::exception_ptr callback_exception;
	};
}

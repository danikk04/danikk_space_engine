#pragma once

#include <atomic>
#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	class Runtime;

	/** @brief Owns tick execution, fixed-step simulation time, and tick-rate metrics. */
	class TickLoop
	{
	public:
		TickLoop();
		~TickLoop();
		TickLoop(const TickLoop&) = delete;
		TickLoop& operator=(const TickLoop&) = delete;

		void start(Runtime& runtime);
		void requestStop();
		void join();
		bool hasFailed();
		void rethrowFailure();

		float getTargetFrequencyHz() const;
		float getDeltaSeconds() const;
		float getMeasuredFrequencyHz() const;
		uint64 getTickCount() const;
		uint32 getTimestampMs() const;
		double getSimulationTimeSeconds() const;

	private:
		void workerLoop(Runtime* runtime);

		float target_frequency_hz;				/** Desired number of simulation steps per second. */
		float delta_seconds;					/** Fixed simulation time advanced after each completed tick. */
		std::thread worker_thread;			/** Worker that executes Runtime::tick(). */
		std::mutex mutex;					/** Protects shutdown state and worker exceptions. */
		std::condition_variable condition;		/** Wakes the worker when shutdown is requested. */
		bool stop_requested;				/** Requests the worker to stop after its current tick. */
		std::atomic<uint64> tick_count;			/** Number of successfully completed ticks. */
		std::atomic<float> measured_frequency_hz;	/** Measured completed ticks per second. */
		std::exception_ptr worker_exception;		/** Failure to rethrow on the coordinating thread. */
		std::atomic<double> simulation_time_seconds;	/** Fixed-step simulation clock owned by this loop. */
		std::atomic<uint32> timestamp_ms;		/** Simulation clock converted to milliseconds. */
	};
}

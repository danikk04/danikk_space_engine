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

	/** @brief Owns frame rendering, frame timestamps, and frame-rate metrics. */
	class FrameLoop
	{
	public:
		FrameLoop();
		~FrameLoop();
		FrameLoop(const FrameLoop&) = delete;
		FrameLoop& operator=(const FrameLoop&) = delete;

		void start(Runtime& runtime);
		void requestStop();
		void join();
		bool hasFailed();
		void rethrowFailure();

		float getTargetFrequencyHz() const;
		float getMeasuredFrequencyHz() const;
		uint64 getFrameCount() const;
		uint32 getTimestampMs() const;

	private:
		void workerLoop(Runtime* runtime);

		float target_frequency_hz;				/** Desired number of rendered frames per second. */
		std::thread worker_thread;			/** Worker that executes Runtime::render() with the OpenGL context current. */
		std::mutex mutex;					/** Protects shutdown state and worker exceptions. */
		std::condition_variable condition;		/** Wakes the worker when shutdown is requested. */
		bool stop_requested;				/** Requests the worker to stop after its current frame. */
		std::atomic<uint64> frame_count;			/** Number of successfully completed frames. */
		std::atomic<float> measured_frequency_hz;	/** Measured completed frames per second. */
		std::exception_ptr worker_exception;		/** Failure to rethrow on the coordinating thread. */
		std::atomic<uint32> timestamp_ms;		/** Monotonic wall-clock time at the last completed frame. */
	};
}

#include <condition_variable>
#include <exception>
#include <mutex>
#include <thread>

#include <danikk_space_engine/world.h>
#include "internal.h"

namespace danikk_space_engine
{
	namespace
	{
		std::mutex tick_worker_mutex;
		std::condition_variable tick_requested;
		std::condition_variable tick_completed;
		std::thread tick_thread;
		World* pending_world = nullptr;
		std::exception_ptr tick_exception;
		uint64 requested_tick = 0;
		uint64 completed_tick = 0;
		bool stop_requested = false;

		void tickWorkerLoop()
		{
			std::unique_lock lock(tick_worker_mutex);
			while(true)
			{
				while(!stop_requested && requested_tick == completed_tick)
				{
					tick_requested.wait(lock);
				}
				if(stop_requested)
				{
					return;
				}

				World* world = pending_world;
				const uint64 current_tick = requested_tick;
				lock.unlock();
				makeGraphicsContextCurrent();
				std::exception_ptr failure;
				try
				{
					world->tick();
					internal::advanceRuntimeTick();
				}
				catch(...)
				{
					failure = std::current_exception();
				}
				releaseGraphicsContext();
				lock.lock();
				tick_exception = failure;
				completed_tick = current_tick;
				if(failure != nullptr)
				{
					stop_requested = true;
				}
				tick_completed.notify_one();
			}
		}
	}

	void startTickWorker(World& world)
	{
		std::lock_guard lock(tick_worker_mutex);
		pending_world = &world;
		tick_exception = nullptr;
		requested_tick = 0;
		completed_tick = 0;
		stop_requested = false;
		tick_thread = std::thread(tickWorkerLoop);
	}

	void stopTickWorker()
	{
		{
			std::lock_guard lock(tick_worker_mutex);
			stop_requested = true;
		}
		tick_requested.notify_one();
		tick_completed.notify_one();
		if(tick_thread.joinable())
		{
			tick_thread.join();
		}
		pending_world = nullptr;
	}

	namespace internal
	{
		void runTickOnWorker(World& world)
		{
			releaseGraphicsContext();
			std::unique_lock lock(tick_worker_mutex);
			pending_world = &world;
			const uint64 current_tick = ++requested_tick;
			tick_requested.notify_one();
			while(completed_tick < current_tick)
			{
				tick_completed.wait(lock);
			}
			std::exception_ptr failure = tick_exception;
			tick_exception = nullptr;
			lock.unlock();
			makeGraphicsContextCurrent();
			if(failure != nullptr)
			{
				stopTickWorker();
				std::rethrow_exception(failure);
			}
		}
	}
}

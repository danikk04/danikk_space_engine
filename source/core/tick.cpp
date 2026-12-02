#include <condition_variable>
#include <exception>
#include <mutex>

#include <danikk_space_engine/world.h>
#include <danikk_space_engine/core/window.h>
#include "internal.h"

namespace danikk_space_engine
{
	namespace
	{
		std::mutex tick_worker_mutex;
		std::condition_variable tick_requested;
		std::condition_variable tick_completed;
		std::exception_ptr tick_exception;
		uint64 requested_tick = 0;
		uint64 completed_tick = 0;
		bool stop_requested = false;

	}

	void tickMainLoop(World& world)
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

			const uint64 current_tick = requested_tick;
			lock.unlock();
			Window::getWindow().makeContextCurrent();
			std::exception_ptr failure;
			try
			{
				world.tick();
				internal::advanceRuntimeTick();
			}
			catch(...)
			{
				failure = std::current_exception();
			}
			Window::getWindow().releaseContext();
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

	namespace internal
	{
		void requestTick()
		{
			Window::getWindow().releaseContext();
			std::unique_lock lock(tick_worker_mutex);
			const uint64 current_tick = ++requested_tick;
			tick_requested.notify_one();
			while(completed_tick < current_tick)
			{
				tick_completed.wait(lock);
			}
			std::exception_ptr failure = tick_exception;
			tick_exception = nullptr;
			lock.unlock();
			Window::getWindow().makeContextCurrent();
			if(failure != nullptr)
			{
				std::rethrow_exception(failure);
			}
		}

		void stopTickMainLoop()
		{
			{
				std::lock_guard lock(tick_worker_mutex);
				stop_requested = true;
			}
			tick_requested.notify_one();
			tick_completed.notify_one();
		}
	}
}

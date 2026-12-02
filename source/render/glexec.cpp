#include <atomic>
#include <condition_variable>
#include <future>
#include <mutex>
#include <utility>

#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/render/internal/glexec.h>

namespace danikk_space_engine
{
	namespace
	{
		thread_local bool is_graphics_thread = false;
		std::atomic<bool> graphics_work_active = false;
		std::mutex graphics_work_mutex;
		std::condition_variable graphics_slot_available;
		std::packaged_task<void()> pending_graphics_work;
	}

	void initGraphicsWork()
	{
		is_graphics_thread = true;
		graphics_work_active = true;
	}

	namespace internal
	{
	void executeGraphicsWork(std::function<void()> function)
	{
		if(!graphics_work_active)
		{
			return;
		}
		if(is_graphics_thread)
		{
			function();
			return;
		}

		std::packaged_task<void()> task(std::move(function));
		auto result = task.get_future();
		{
			std::unique_lock lock(graphics_work_mutex);
			while(graphics_work_active && pending_graphics_work.valid())
			{
				graphics_slot_available.wait(lock);
			}
			if(!graphics_work_active)
			{
				return;
			}
			pending_graphics_work = std::move(task);
		}
		try
		{
			result.get();
		}
		catch(const std::future_error& error)
		{
			if(error.code() != std::make_error_code(std::future_errc::broken_promise) || graphics_work_active)
			{
				throw;
			}
		}
	}

	void serviceGraphicsWork()
	{
		std::packaged_task<void()> task;
		{
			std::lock_guard lock(graphics_work_mutex);
			if(!pending_graphics_work.valid())
			{
				return;
			}
			task = std::move(pending_graphics_work);
		}
		graphics_slot_available.notify_one();
		const auto scope = Watcher::create("serviceGraphicsWork");
		task();
	}
	}

	void shutdownGraphicsWork()
	{
		{
			std::lock_guard lock(graphics_work_mutex);
			graphics_work_active = false;
			pending_graphics_work = {};
		}
		graphics_slot_available.notify_all();
		is_graphics_thread = false;
	}
}

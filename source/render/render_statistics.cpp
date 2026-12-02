#include <atomic>

#include <danikk_space_engine/render/render_statistics.h>
#include <danikk_space_engine/render/internal/render_statistics.h>

namespace danikk_space_engine
{
	namespace
	{
		std::atomic<uint64> active_mesh_count = 0;
		std::atomic<uint64> draw_calls_this_frame = 0;
		std::atomic<uint64> draw_calls_last_frame = 0;
	}

	void beginRenderStatisticsFrame()
	{
		draw_calls_last_frame.store(draw_calls_this_frame.exchange(0));
	}

	uint64 getActiveMeshCount()
	{
		return active_mesh_count.load();
	}

	uint64 getLastFrameDrawCallCount()
	{
		return draw_calls_last_frame.load();
	}

	namespace internal
	{
		void recordMeshResourcesAllocated()
		{
			active_mesh_count.fetch_add(1);
		}

		void recordMeshResourcesReleased()
		{
			active_mesh_count.fetch_sub(1);
		}

		void recordDrawCall()
		{
			draw_calls_this_frame.fetch_add(1);
		}
	}
}

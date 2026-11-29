#include <danikk_space_engine/point.h>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	void PointData::destroyPoint(PointId id)
	{
		DSE_WATCH();
		if(!isPointActive(id))
		{
			return;
		}
		const Point& point = points[id];
		if(world.getWorldBodySystem().isWorldBodyActive(point.world_body_id))
		{
			WorldBody& body = world.getWorldBodySystem().getWorldBody(point.world_body_id);
			body.spatial_tree.remove(id, point.body_local_position);
			const size_t index = point.world_body_point_index;
			if(index >= body.point_ids.size() || body.point_ids[index] != id)
			{
				danikk_engine::formatFatalError("Point % has an invalid WorldBody membership index", id);
			}
			for(size_t next = index + 1; next < body.point_ids.size(); ++next)
			{
				const PointId moved_id = body.point_ids[next];
				body.point_ids[next - 1] = moved_id;
				getPoint(moved_id).world_body_point_index = next - 1;
			}
			body.point_ids.pop();
		}
		points.free(id);
	}

	void PointData::clear()
	{
		const DynamicArray<PointId>& active_ids = points.usedIds();
		while(!active_ids.empty())
		{
			destroyPoint(active_ids[active_ids.size() - 1]);
		}
		points.clear();
	}

	void PointData::release()
	{
		clear();
		points.releaseMemory();
	}
}

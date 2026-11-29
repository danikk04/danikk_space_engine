#include <danikk_space_engine/point.h>

namespace danikk_space_engine
{
	PointId PointData::createPoint()
	{
		return points.create();
	}
}

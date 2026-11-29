#include <danikk_space_engine/point.h>

#include <utility>

namespace danikk_space_engine
{
	bool PointData::isPointActive(PointId id) const
	{
		return points.isActive(id);
	}

	const DynamicArray<PointId>& PointData::getUsedPointIds() const
	{
		return points.usedIds();
	}

	Point& PointData::getPoint(PointId id)
	{
		return const_cast<Point&>(std::as_const(*this).getPoint(id));
	}

	const Point& PointData::getPoint(PointId id) const
	{
		if(!points.isActive(id))
		{
			danikk_engine::formatFatalError("Invalid point ID %", id);
		}
		return points[id];
	}

	size_t PointData::getPointSlotCount() const
	{
		return points.size();
	}
}

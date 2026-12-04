#include <algorithm>
#include <cmath>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	bool PlanetTerrainEditReferenceOrderLess::operator()(
		const PlanetTerrainEditReference& left, const PlanetTerrainEditReference& right) const
	{
		return left.order < right.order;
	}

	PlanetTerrainEditPointRange PlanetTerrainEdits::iteratePoint(const glm::dvec3& position) const
	{
		PlanetTerrainEditPointRange range;
		range.owner = this;
		range.position = position;
		if(root_index == static_cast<uint32>(-1) || !nodes.isOccupied(root_index))
		{
			return range;
		}
		for(PlanetTerrainEdits::Iterator iterator = begin(); iterator != end()
			&& range.sources.size() < range.sources.capacity();)
		{
			const uint32 node_index = *iterator;
			const glm::dvec3 node_center = iterator.center();
			const PlanetTerrainEditNode& node = nodes[node_index];
			if(node.edits.size() > 0)
			{
				range.sources.push(&node.edits);
			}
			if(!node.hasChildren()) break;
			const uint8 child_index = static_cast<uint8>((position.x >= node_center.x ? 1 : 0)
				| (position.y >= node_center.y ? 2 : 0)
				| (position.z >= node_center.z ? 4 : 0));
			if(!iterator.descendToChild(child_index))
			{
				break;
			}
		}
		return range;
	}

	DynamicArray<PlanetTerrainEditReference> PlanetTerrainEdits::collectIntersectingEdits(const glm::dvec3& minimum, const glm::dvec3& maximum) const
	{
		DynamicArray<PlanetTerrainEditReference> result;
		for(Iterator iterator = begin(); iterator != end();)
		{
			const glm::dvec3 center = iterator.center();
			const glm::dvec3 half_extent(std::ldexp(root_half_extent, -static_cast<int>(iterator.depth())));
			if(glm::any(glm::lessThan(center + half_extent, minimum)) || glm::any(glm::greaterThan(center - half_extent, maximum)))
			{
				iterator.skipNode();
				continue;
			}
			for(const PlanetTerrainEditReference& reference : iterator.node().edits)
			{
				if(!records.isOccupied(reference.edit_id))
				{
					continue;
				}
				const PlanetTerrainEdit& edit = records[reference.edit_id];
				const glm::dvec3 delta = edit.getCenter() - glm::clamp(edit.getCenter(), minimum, maximum);
				if(glm::dot(delta, delta) <= edit.getRadius() * edit.getRadius())
				{
					result.push(reference);
				}
			}
			++iterator;
		}
		if(result.size() > 1)
		{
			std::sort(result.begin(), result.end(), PlanetTerrainEditReferenceOrderLess{});
		}
		return result;
	}

	PlanetTerrainEditRayRange PlanetTerrainEdits::iterateRay(const glm::dvec3& origin,
		const glm::dvec3& direction, double maximum_distance) const
	{
		PlanetTerrainEditRayRange range;
		range.owner = this;
		range.origin = origin;
		range.direction = direction;
		range.maximum_distance = maximum_distance;
		if(root_index == static_cast<uint32>(-1) || !nodes.isOccupied(root_index))
		{
			return range;
		}
		const double root_half_extent = this->root_half_extent;
		for(PlanetTerrainEdits::Iterator iterator = begin(); iterator != end();)
		{
			const PlanetTerrainEditNode& node = iterator.node();
			const double node_half_extent = std::ldexp(root_half_extent,
				-static_cast<int>(iterator.depth()));
			const glm::dvec3 node_center = iterator.center();
			const glm::dvec3 minimum = node_center - glm::dvec3(node_half_extent);
			const glm::dvec3 maximum = node_center + glm::dvec3(node_half_extent);
			double near_distance = 0.0;
			double far_distance = maximum_distance;
			bool intersects = true;
			for(uint8 axis = 0; axis < 3; ++axis)
			{
				if(std::abs(direction[axis]) <= 1e-15)
				{
					if(origin[axis] < minimum[axis] || origin[axis] > maximum[axis])
					{
						intersects = false;
					}
					continue;
				}
				double first = (minimum[axis] - origin[axis]) / direction[axis];
				double second = (maximum[axis] - origin[axis]) / direction[axis];
				if(first > second)
				{
					const double temporary = first;
					first = second;
					second = temporary;
				}
				near_distance = glm::max(near_distance, first);
				far_distance = glm::min(far_distance, second);
				if(near_distance > far_distance)
				{
					intersects = false;
				}
			}
			if(!intersects)
			{
				iterator.skipNode();
				continue;
			}
			for(const PlanetTerrainEditReference& reference : node.edits)
			{
				range.candidates.push(reference);
			}
			++iterator;
		}
		std::sort(range.candidates.begin(), range.candidates.end(), PlanetTerrainEditReferenceOrderLess{});
		return range;
	}
}

#include <limits>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	PlanetTerrainEditPointIterator::PlanetTerrainEditPointIterator(
		const PlanetTerrainEditPointRange* range, bool is_end)
		: range(range), is_end(is_end)
	{
		if(this->range != nullptr)
		{
			cursors = danikk_framework::Array<size_t, 128>(0, this->range->sources.size());
		}
		if(!this->is_end)
		{
			advance();
		}
	}

	PlanetTerrainEditId PlanetTerrainEditPointIterator::operator*() const
	{
		return current_edit_id;
	}

	PlanetTerrainEditPointIterator& PlanetTerrainEditPointIterator::operator++()
	{
		advance();
		return *this;
	}

	bool PlanetTerrainEditPointIterator::operator==(const PlanetTerrainEditPointIterator& other) const
	{
		return range == other.range && is_end == other.is_end
			&& (is_end || (current_edit_id == other.current_edit_id && cursors == other.cursors));
	}

	bool PlanetTerrainEditPointIterator::operator!=(const PlanetTerrainEditPointIterator& other) const
	{
		return !(*this == other);
	}

	void PlanetTerrainEditPointIterator::advance()
	{
		is_end = true;
		if(range == nullptr || range->owner == nullptr)
		{
			return;
		}
		while(true)
		{
			size_t best_source = range->sources.size();
			uint64 best_order = std::numeric_limits<uint64>::max();
			for(size_t source = 0; source < range->sources.size(); ++source)
			{
				const DynamicArray<PlanetTerrainEditReference>& edits = *range->sources[source];
				if(cursors[source] >= edits.size())
				{
					continue;
				}
				if(edits[cursors[source]].order < best_order)
				{
					best_order = edits[cursors[source]].order;
					best_source = source;
				}
			}
			if(best_source == range->sources.size())
			{
				return;
			}
			const PlanetTerrainEditId edit_id = range->sources[best_source]->operator[](cursors[best_source]++).edit_id;
			if(!range->owner->records.isOccupied(edit_id))
			{
				continue;
			}
			const PlanetTerrainEdit& edit = range->owner->records[edit_id];
			const glm::dvec3 delta = range->position - edit.getCenter();
			if(glm::dot(delta, delta) <= edit.getRadius() * edit.getRadius())
			{
				current_edit_id = edit_id;
				is_end = false;
				return;
			}
		}
	}

	PlanetTerrainEditPointIterator PlanetTerrainEditPointRange::begin() const
	{
		return PlanetTerrainEditPointIterator(this, false);
	}

	PlanetTerrainEditPointIterator PlanetTerrainEditPointRange::end() const
	{
		return PlanetTerrainEditPointIterator(this, true);
	}

	PlanetTerrainEditRayIterator::PlanetTerrainEditRayIterator(
		const PlanetTerrainEditRayRange* range, bool is_end)
		: range(range), is_end(is_end)
	{
		if(!this->is_end)
		{
			advance();
		}
	}

	PlanetTerrainEditId PlanetTerrainEditRayIterator::operator*() const
	{
		return current_edit_id;
	}

	PlanetTerrainEditRayIterator& PlanetTerrainEditRayIterator::operator++()
	{
		advance();
		return *this;
	}

	bool PlanetTerrainEditRayIterator::operator==(const PlanetTerrainEditRayIterator& other) const
	{
		return range == other.range && is_end == other.is_end
			&& (is_end || (current_edit_id == other.current_edit_id && candidate_index == other.candidate_index));
	}

	bool PlanetTerrainEditRayIterator::operator!=(const PlanetTerrainEditRayIterator& other) const
	{
		return !(*this == other);
	}

	void PlanetTerrainEditRayIterator::advance()
	{
		is_end = true;
		if(range == nullptr || range->owner == nullptr)
		{
			return;
		}
		while(candidate_index < range->candidates.size())
		{
			const PlanetTerrainEditReference& reference = range->candidates[candidate_index++];
			if(!range->owner->records.isOccupied(reference.edit_id))
			{
				continue;
			}
			const PlanetTerrainEdit& edit = range->owner->records[reference.edit_id];
			const glm::dvec3 offset = edit.getCenter() - range->origin;
			const double along = glm::dot(offset, range->direction);
			if(along + edit.getRadius() < 0.0 || along - edit.getRadius() > range->maximum_distance)
			{
				continue;
			}
			const glm::dvec3 closest = range->origin + range->direction
				* glm::clamp(along, 0.0, range->maximum_distance);
			const glm::dvec3 delta = edit.getCenter() - closest;
			if(glm::dot(delta, delta) > edit.getRadius() * edit.getRadius())
			{
				continue;
			}
			current_edit_id = reference.edit_id;
			is_end = false;
			return;
		}
	}

	PlanetTerrainEditRayIterator PlanetTerrainEditRayRange::begin() const
	{
		return PlanetTerrainEditRayIterator(this, false);
	}

	PlanetTerrainEditRayIterator PlanetTerrainEditRayRange::end() const
	{
		return PlanetTerrainEditRayIterator(this, true);
	}
}

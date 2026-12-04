#include <cmath>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint32 invalid_node_index = static_cast<uint32>(-1);
		constexpr size_t max_edits_per_leaf = PlanetTerrainEdits::split_edit_threshold;

		uint8 findContainingChild(const glm::dvec3& node_center, const PlanetTerrainEdit& edit)
		{
			const glm::dvec3 minimum = edit.getCenter() - glm::dvec3(edit.getRadius());
			const glm::dvec3 maximum = edit.getCenter() + glm::dvec3(edit.getRadius());
			uint8 child_index = 0;
			for(uint8 axis = 0; axis < 3; ++axis)
			{
				// Points on a split query the positive child, so keep a touching negative edit at the parent.
				if(maximum[axis] < node_center[axis])
				{
					continue;
				}
				if(minimum[axis] >= node_center[axis]) child_index |= static_cast<uint8>(1u << axis);
				else return static_cast<uint8>(-1);
			}
			return child_index;
		}

		void recordReferenceLocation(PlanetTerrainEdits& tree, uint32 node_index,
			const PlanetTerrainEditReference& reference)
		{
			if(tree.locations.size() <= reference.edit_id)
				tree.locations.resize(static_cast<size_t>(reference.edit_id) + 1);
			PlanetTerrainEditLocation& location = tree.locations[reference.edit_id];
			location.node_index = node_index;
			location.entry_index = tree.nodes[node_index].edits.size() - 1;
			location.order = reference.order;
		}

		bool rollbackRootExpansion(PlanetTerrainEdits& tree, uint32 original_root_index,
			const glm::dvec3& original_root_center,
			double original_root_half_extent)
		{
			while(tree.root_index != original_root_index && tree.root_index != invalid_node_index)
			{
				const uint32 expanded_root_index = tree.root_index;
				uint32 previous_root_index = invalid_node_index;
				for(uint8 child_index = 0; child_index < 8; ++child_index)
				{
					const uint32 child_node_index = tree.nodes[expanded_root_index].child_indices[child_index];
					if(child_node_index != invalid_node_index && tree.nodes.isOccupied(child_node_index))
					{
						previous_root_index = child_node_index;
						break;
					}
				}
				tree.nodes.erase(expanded_root_index);
				tree.root_index = previous_root_index;
			}
			tree.root_index = original_root_index;
			tree.root_center = original_root_center;
			tree.root_half_extent = original_root_half_extent;
			return false;
		}

		void insertReference(PlanetTerrainEdits& tree, PlanetTerrainEdits::Iterator iterator,
			const PlanetTerrainEditReference& reference, const PlanetTerrainEdit& edit,
			double root_half_extent)
		{
			if(iterator == tree.end()) return;
			const uint32 node_index = *iterator;
			PlanetTerrainEditNode& node = tree.nodes[node_index];
			const glm::dvec3 node_center = iterator.center();
			const double node_half_extent = std::ldexp(root_half_extent,
				-static_cast<int>(iterator.depth()));
			if(node.hasChildren())
			{
				const uint8 child_index = findContainingChild(node_center, edit);
				if(child_index != static_cast<uint8>(-1))
				{
					PlanetTerrainEdits::Iterator child_iterator = iterator;
					if(child_iterator.descendToChild(child_index))
					{
						insertReference(tree, child_iterator, reference, edit, root_half_extent);
						return;
					}
				}
				tree.nodes[node_index].edits.push(reference);
				recordReferenceLocation(tree, node_index, reference);
				return;
			}
			if(node.edits.size() >= max_edits_per_leaf
				&& node_half_extent > PlanetTerrainEdits::minimum_cell_size * 0.5)
			{
				if(!tree.splitNode(node_index))
				{
					tree.nodes[node_index].edits.push(reference);
					recordReferenceLocation(tree, node_index, reference);
					return;
				}
				DynamicArray<PlanetTerrainEditReference> previous_edits =
					static_cast<DynamicArray<PlanetTerrainEditReference>&&>(tree.nodes[node_index].edits);
				for(const PlanetTerrainEditReference& previous : previous_edits)
					insertReference(tree, iterator, previous, tree.records[previous.edit_id], root_half_extent);
				insertReference(tree, iterator, reference, edit, root_half_extent);
				return;
			}
			tree.nodes[node_index].edits.push(reference);
			recordReferenceLocation(tree, node_index, reference);
		}

		bool expandRootToContain(PlanetTerrainEdits& tree, const PlanetTerrainEdit& edit)
		{
			const uint32 original_root_index = tree.root_index;
			const glm::dvec3 original_root_center = tree.root_center;
			const double original_root_half_extent = tree.root_half_extent;
			const glm::dvec3 minimum = edit.getCenter() - glm::dvec3(edit.getRadius());
			const glm::dvec3 maximum = edit.getCenter() + glm::dvec3(edit.getRadius());
			if(!std::isfinite(minimum.x) || !std::isfinite(minimum.y) || !std::isfinite(minimum.z)
				|| !std::isfinite(maximum.x) || !std::isfinite(maximum.y) || !std::isfinite(maximum.z))
				return false;
			if(tree.root_index == invalid_node_index
				&& tree.createRoot(glm::dvec3(0.0), PlanetTerrainEdits::initial_root_half_extent) == invalid_node_index)
				return rollbackRootExpansion(tree, original_root_index,
					original_root_center, original_root_half_extent);
			constexpr uint32 maximum_root_expansions = 64;
			for(uint32 expansion = 0; expansion <= maximum_root_expansions; ++expansion)
			{
				const double old_half_extent = tree.root_half_extent;
				const glm::dvec3 root_minimum = tree.root_center - glm::dvec3(old_half_extent);
				const glm::dvec3 root_maximum = tree.root_center + glm::dvec3(old_half_extent);
				if(glm::all(glm::greaterThanEqual(minimum, root_minimum))
					&& glm::all(glm::lessThanEqual(maximum, root_maximum))) return true;
				if(expansion == maximum_root_expansions) break;
				const glm::dvec3 old_center = tree.root_center;
				const double new_half_extent = old_half_extent * 2.0;
				if(!std::isfinite(new_half_extent) || new_half_extent <= old_half_extent)
					return rollbackRootExpansion(tree, original_root_index,
						original_root_center, original_root_half_extent);
				glm::dvec3 shift(0.0);
				for(uint8 axis = 0; axis < 3; ++axis)
					shift[axis] = (edit.getCenter()[axis] >= old_center[axis] ? 1.0 : -1.0) * old_half_extent;
				const glm::dvec3 new_center = old_center + shift;
				if(!std::isfinite(new_center.x) || !std::isfinite(new_center.y)
					|| !std::isfinite(new_center.z))
					return rollbackRootExpansion(tree, original_root_index,
						original_root_center, original_root_half_extent);
				uint8 old_child_index = 0;
				for(uint8 axis = 0; axis < 3; ++axis)
					if(old_center[axis] >= new_center[axis])
						old_child_index |= static_cast<uint8>(1u << axis);
				if(tree.wrapRoot(new_center, new_half_extent, old_child_index) == invalid_node_index)
					return rollbackRootExpansion(tree, original_root_index,
						original_root_center, original_root_half_extent);
			}
			return rollbackRootExpansion(tree, original_root_index,
				original_root_center, original_root_half_extent);
		}
	}

	PlanetTerrainEditId PlanetTerrainEdits::append(const PlanetTerrainEdit& edit)
	{
		if(!expandRootToContain(*this, edit)) return static_cast<PlanetTerrainEditId>(-1);
		const PlanetTerrainEdit value = edit;
		const size_t index = records.emplace(value);
		if(index >= UINT32_MAX)
		{
			if(index != records.invalid_index)
			{
				records.erase(index);
			}
			return UINT32_MAX;
		}
		const PlanetTerrainEditId edit_id = static_cast<PlanetTerrainEditId>(index);
		ids.push(edit_id);
		const uint64 order = next_order++;
		insertReference(*this, begin(), PlanetTerrainEditReference{edit_id, order}, value,
			root_half_extent);
		return edit_id;
	}

	bool PlanetTerrainEdits::remove(PlanetTerrainEditId edit_id)
	{
		if(!records.isOccupied(edit_id) || edit_id >= locations.size()) return false;
		const PlanetTerrainEditLocation location = locations[edit_id];
		if(!nodes.isOccupied(location.node_index) || location.entry_index >= nodes[location.node_index].edits.size())
			return false;
		DynamicArray<PlanetTerrainEditReference>& entries = nodes[location.node_index].edits;
		for(size_t index = location.entry_index + 1; index < entries.size(); ++index)
		{
			entries[index - 1] = entries[index];
			locations[entries[index - 1].edit_id].entry_index = index - 1;
		}
		entries.resize(entries.size() - 1);
		locations[edit_id] = PlanetTerrainEditLocation{};
		for(size_t index = 0; index < ids.size(); ++index)
		{
			if(ids[index] != edit_id) continue;
			for(size_t shift = index + 1; shift < ids.size(); ++shift)
				ids[shift - 1] = ids[shift];
			ids.resize(ids.size() - 1);
			break;
		}
		return records.erase(edit_id);
	}
}

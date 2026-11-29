#include <algorithm>
#include <cmath>
#include <istream>
#include <ostream>

#include <danikk_space_engine/material.h>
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
				if(!pool->isActive(reference.edit_id))
				{
					continue;
				}
				const PlanetTerrainEdit& edit = (*pool)[reference.edit_id];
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
			if(!range->owner->pool->isActive(edit_id))
			{
				continue;
			}
			const PlanetTerrainEdit& edit = (*range->owner->pool)[edit_id];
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
			if(!range->owner->pool->isActive(reference.edit_id))
			{
				continue;
			}
			const PlanetTerrainEdit& edit = (*range->owner->pool)[reference.edit_id];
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
					insertReference(tree, iterator, previous, (*tree.pool)[previous.edit_id], root_half_extent);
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
		const PlanetTerrainEditId edit_id = pool->create();
		(*pool)[edit_id] = edit;
		ids.push(edit_id);
		const uint64 order = next_order++;
		insertReference(*this, begin(), PlanetTerrainEditReference{edit_id, order}, edit,
			root_half_extent);
		return edit_id;
	}

	bool PlanetTerrainEdits::remove(PlanetTerrainEditId edit_id)
	{
		if(!pool->isActive(edit_id) || edit_id >= locations.size()) return false;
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
		return pool->free(edit_id);
	}

	/** @copydoc PlanetTerrainEdit::PlanetTerrainEdit */
	PlanetTerrainEdit::PlanetTerrainEdit(
		const glm::dvec3& center, double radius, MaterialId material_id, double force)
		: center(center), radius(radius), force(force), material_id(material_id)
	{
	}

	/** @copydoc PlanetTerrainEdit::applyToScalarField */
	double PlanetTerrainEdit::applyToScalarField(const glm::dvec3& position, double density) const
	{
		const double distance = glm::length(position - center);
		const double edited_density = material_id == default_materials::void_material
			? std::min(density, distance - radius)
			: std::max(density, radius - distance);
		return glm::mix(density, edited_density, force);
	}

	/** @copydoc PlanetTerrainEdit::applyToSurfaceRadius */
	double PlanetTerrainEdit::applyToSurfaceRadius(const glm::dvec3& direction, double surface_radius) const
	{
		const double along_ray = glm::dot(center, direction);
		const double perpendicular_squared = glm::max(
			0.0, glm::dot(center, center) - along_ray * along_ray);
		if(perpendicular_squared >= radius * radius) return surface_radius;
		const double half_chord = std::sqrt(radius * radius - perpendicular_squared);
		const double outer_radius = along_ray + half_chord;
		const double inner_radius = glm::max(0.0, along_ray - half_chord);
		if(material_id != default_materials::void_material)
		{
			const double edited_surface_radius = glm::max(surface_radius, outer_radius);
			return glm::mix(surface_radius, edited_surface_radius, force);
		}
		if(surface_radius >= inner_radius && surface_radius <= outer_radius)
		{
			return glm::mix(surface_radius, inner_radius, force);
		}
		return surface_radius;
	}

	bool PlanetTerrainEdit::hasMaterialOverride() const
	{
		return force > 0.0 && material_id != default_materials::void_material;
	}

	/** @copydoc PlanetTerrainEdit::applyToMaterial */
	MaterialId PlanetTerrainEdit::applyToMaterial(
		const glm::dvec3& position, MaterialId current_material) const
	{
		if(!hasMaterialOverride())
		{
			return current_material;
		}
		return glm::length(position - center) <= radius ? material_id : current_material;
	}

	/** @copydoc PlanetTerrainEdit::getMaximumRadiusFromOrigin */
	double PlanetTerrainEdit::getMaximumRadiusFromOrigin(double margin) const
	{
		return material_id != default_materials::void_material
			? glm::length(center) + radius + margin : 0.0;
	}

	/** @copydoc PlanetTerrainEdit::read */
	bool PlanetTerrainEdit::read(std::istream& input, uint32 format_version)
	{
		glm::dvec3 loaded_center;
		double loaded_radius = 0.0;
		double loaded_force = 1.0;
		MaterialId loaded_material_id = default_materials::void_material;
		input.read(reinterpret_cast<char*>(&loaded_center.x), sizeof(double));
		input.read(reinterpret_cast<char*>(&loaded_center.y), sizeof(double));
		input.read(reinterpret_cast<char*>(&loaded_center.z), sizeof(double));
		input.read(reinterpret_cast<char*>(&loaded_radius), sizeof(double));
		if(format_version == 1)
		{
			uint8 loaded_adds_solid_terrain = 0;
			input.read(reinterpret_cast<char*>(&loaded_adds_solid_terrain), sizeof(loaded_adds_solid_terrain));
			if(loaded_adds_solid_terrain > 1) return false;
			loaded_material_id = loaded_adds_solid_terrain
				? default_materials::stone : default_materials::void_material;
		}
		else if(format_version == 2)
			input.read(reinterpret_cast<char*>(&loaded_material_id), sizeof(loaded_material_id));
		else if(format_version == 3)
		{
			input.read(reinterpret_cast<char*>(&loaded_force), sizeof(double));
			input.read(reinterpret_cast<char*>(&loaded_material_id), sizeof(loaded_material_id));
		}
		else return false;
		if(!input || !std::isfinite(loaded_radius) || loaded_radius <= 0.0
			|| !std::isfinite(loaded_force) || loaded_force < 0.0 || loaded_force > 1.0
			|| (loaded_material_id != default_materials::void_material
				&& loaded_material_id >= getMaterialCount())
			|| !std::isfinite(loaded_center.x) || !std::isfinite(loaded_center.y)
			|| !std::isfinite(loaded_center.z)) return false;
		center = loaded_center;
		radius = loaded_radius;
		force = loaded_force;
		material_id = loaded_material_id;
		return true;
	}

	/** @copydoc PlanetTerrainEdit::write */
	void PlanetTerrainEdit::write(std::ostream& output) const
	{
		output.write(reinterpret_cast<const char*>(&center.x), sizeof(double));
		output.write(reinterpret_cast<const char*>(&center.y), sizeof(double));
		output.write(reinterpret_cast<const char*>(&center.z), sizeof(double));
		output.write(reinterpret_cast<const char*>(&radius), sizeof(double));
		output.write(reinterpret_cast<const char*>(&force), sizeof(double));
		output.write(reinterpret_cast<const char*>(&material_id), sizeof(material_id));
	}
}

#include <limits>
#include <utility>

#include <danikk_space_engine/render/planet_bvh.h>
#include <danikk_space_engine/render/planet_lod_window_manager.h>

namespace danikk_space_engine
{
	uint32 PlanetBvhBuilder::appendWindow(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
		std::span<const PlanetBvhSurface> surfaces, const glm::dvec3& origin_offset,
		double block_size)
	{
		constexpr uint32 invalid_index = std::numeric_limits<uint32>::max();
		constexpr uint32 blocks_per_axis = PlanetLodWindowManager::blocks_per_axis;
		constexpr uint32 block_count = blocks_per_axis * blocks_per_axis * blocks_per_axis;
		uint32 block_roots[block_count];
		for(uint32& root : block_roots)
		{
			root = invalid_index;
		}
		for(const PlanetBvhSurface& surface : surfaces)
		{
			PlanetBvhNode leaf{};
			leaf.surface_normal = surface.normal;
			leaf.material_id = surface.material_id;
			leaf.surface_lod = surface.lod_level;
			const glm::vec3 center(origin_offset + glm::dvec3(surface.center));
			const glm::vec3 extent(surface.half_extent);
			leaf.bounds_minimum = center - extent;
			leaf.bounds_maximum = center + extent;
			leaf.visible_octant_mask = frontFacingOctants(surface.normal);
			const uint32 leaf_index = static_cast<uint32>(nodes.size());
			nodes.push(leaf);
			const glm::uvec3 block(glm::clamp(glm::dvec3(surface.center) / block_size, glm::dvec3(0.0),
				glm::dvec3(blocks_per_axis - 1)));
			const uint32 block_index = (block.z * blocks_per_axis + block.y) * blocks_per_axis + block.x;
			uint32& root = block_roots[block_index];
			root = root == invalid_index ? leaf_index : insertSurface(nodes, root, leaf_index);
		}
		size_t root_count = 0;
		for(uint32 root : block_roots)
		{
			if(root != invalid_index)
			{
				block_roots[root_count++] = root;
			}
		}
		return root_count == 0 ? invalid_index : joinRoots(nodes, std::span(block_roots, root_count));
	}

	uint32 PlanetBvhBuilder::frontFacingOctants(const glm::vec3& normal)
	{
		// In an octant where no component can contribute a negative dot product,
		// the leaf cannot face any ray from that octant.
		uint32 mask = 0u;
		for(uint32 octant = 0; octant < 8u; ++octant)
		{
			const glm::vec3 sign((octant & 1u) != 0u ? -1.0f : 1.0f,
				(octant & 2u) != 0u ? -1.0f : 1.0f, (octant & 4u) != 0u ? -1.0f : 1.0f);
			if(glm::any(glm::lessThan(normal * sign, glm::vec3(0.0f))))
			{
				mask |= 1u << octant;
			}
		}
		return mask;
	}

	uint32 PlanetBvhBuilder::joinRoots(danikk_framework::DynamicArray<PlanetBvhNode>& nodes, std::span<uint32> roots)
	{
		while(roots.size() > 1)
		{
			size_t parent_count = 0;
			for(size_t first = 0; first < roots.size(); first += 4)
			{
				const size_t count = glm::min(size_t(4), roots.size() - first);
				if(count == 1)
				{
					roots[parent_count++] = roots[first];
					continue;
				}
				PlanetBvhNode parent{};
				parent.child_count = static_cast<uint32>(count);
				for(uint32 child = 0; child < count; ++child)
				{
					parent.children[child] = roots[first + child];
				}
				const uint32 parent_index = static_cast<uint32>(nodes.size());
				nodes.push(parent);
				updateAggregate(nodes, parent_index);
				roots[parent_count++] = parent_index;
			}
			roots = roots.first(parent_count);
		}
		return roots.front();
	}

	int32 PlanetBvhBuilder::attachWindow(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
		int32 tree_root, uint32 window_root, int lod_level)
	{
		nodes[window_root].window_lod = lod_level;
		if(tree_root < 0)
		{
			return static_cast<int32>(window_root);
		}
		return static_cast<int32>(insertSurface(nodes, static_cast<uint32>(tree_root), window_root));
	}

	int32 PlanetBvhBuilder::buildVisibleTree(const danikk_framework::DynamicArray<PlanetBvhNode>& source,
		int32 tree_root, danikk_framework::DynamicArray<PlanetBvhNode>& visible,
		std::span<const glm::vec4> coverage, int base_lod, const glm::vec3& camera_position)
	{
		visible.resize(0);
		if(tree_root < 0)
		{
			return -1;
		}
		const int32 visible_root = copyVisibleBranch(source, tree_root, visible, coverage, base_lod, {});
		if(visible_root >= 0)
		{
			packSiblingNodes(visible, camera_position);
		}
		return visible_root;
	}

	void PlanetBvhBuilder::assignPackedChildIndices(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
		uint32 node_index, uint32 escape_index, const glm::vec3& camera_position,
		std::span<uint32> remap, uint32& next_index)
	{
		PlanetBvhNode& node = nodes[node_index];
		node.escape_index = escape_index;
		float distance_squared[4];
		float bounds_area[4];
		for(uint32 index = 0; index < node.child_count; ++index)
		{
			const uint32 child_index = node.children[index];
			const PlanetBvhNode& child = nodes[child_index];
			const glm::vec3 delta = camera_position - glm::clamp(camera_position, child.bounds_minimum, child.bounds_maximum);
			const float distance = glm::dot(delta, delta);
			const float area = surfaceArea(child);
			uint32 slot = index;
			while(slot > 0 && (distance < distance_squared[slot - 1]
				|| (distance == distance_squared[slot - 1] && area < bounds_area[slot - 1])))
			{
				node.children[slot] = node.children[slot - 1];
				distance_squared[slot] = distance_squared[slot - 1];
				bounds_area[slot] = bounds_area[slot - 1];
				--slot;
			}
			node.children[slot] = child_index;
			distance_squared[slot] = distance;
			bounds_area[slot] = area;
		}
		// Reserve the whole sibling group before descending into any of its subtrees.
		for(uint32 child = 0; child < node.child_count; ++child)
		{
			remap[node.children[child]] = next_index++;
		}
		for(uint32 child = 0; child < node.child_count; ++child)
		{
			const uint32 child_escape = child + 1u < node.child_count ? node.children[child + 1u] : escape_index;
			assignPackedChildIndices(nodes, node.children[child], child_escape, camera_position, remap, next_index);
		}
	}

	void PlanetBvhBuilder::packSiblingNodes(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
		const glm::vec3& camera_position)
	{
		const uint32 node_count = static_cast<uint32>(nodes.size());
		danikk_framework::DynamicArray<uint32> remap(nodes.size(), 0u);
		uint32 next_index = 1u;
		assignPackedChildIndices(nodes, 0u, node_count, camera_position,
			std::span<uint32>(remap.data(), remap.size()), next_index);
		for(PlanetBvhNode& node : nodes)
		{
			// node_count is the sentinel for the end of traversal, independent of node order.
			if(node.escape_index != node_count)
			{
				node.escape_index = remap[node.escape_index];
			}
			for(uint32 child = 0; child < node.child_count; ++child)
			{
				node.children[child] = remap[node.children[child]];
			}
		}
		// Apply the permutation in place. Each swap puts one node in its final slot.
		for(uint32 index = 0; index < node_count; ++index)
		{
			while(remap[index] != index)
			{
				const uint32 destination = remap[index];
				std::swap(nodes[index], nodes[destination]);
				std::swap(remap[index], remap[destination]);
			}
		}
	}

	int32 PlanetBvhBuilder::copyVisibleBranch(const danikk_framework::DynamicArray<PlanetBvhNode>& source,
		uint32 node_index, danikk_framework::DynamicArray<PlanetBvhNode>& visible,
		std::span<const glm::vec4> coverage, int base_lod, std::span<const glm::vec4> finer_coverage)
	{
		const PlanetBvhNode& original = source[node_index];
		if(original.visible_octant_mask == 0u)
		{
			return -1;
		}
		if(original.window_lod >= 0)
		{
			const int finer_count = glm::clamp(original.window_lod - base_lod, 0, static_cast<int>(coverage.size()));
			finer_coverage = coverage.first(finer_count);
		}
		bool overlaps_coverage = false;
		for(const glm::vec4& window : finer_coverage)
		{
			if(window.w <= 0.0f)
			{
				continue;
			}
			const glm::vec3 minimum = original.bounds_minimum - glm::vec3(window);
			const glm::vec3 maximum = original.bounds_maximum - glm::vec3(window);
			const glm::vec3 extent(window.w);
			if(glm::all(glm::greaterThan(minimum, -extent)) && glm::all(glm::lessThan(maximum, extent)))
			{
				return -1;
			}
			overlaps_coverage |= glm::all(glm::lessThanEqual(minimum, extent))
				&& glm::all(glm::greaterThanEqual(maximum, -extent));
		}
		const uint32 new_index = static_cast<uint32>(visible.size());
		visible.push(original);
		if(original.child_count == 0u)
		{
			visible[new_index].check_finer_coverage = overlaps_coverage ? 1u : 0u;
			return static_cast<int32>(new_index);
		}
		if(!overlaps_coverage)
		{
			finer_coverage = {};
		}
		uint32 child_count = 0;
		for(uint32 index = 0; index < original.child_count; ++index)
		{
			const int32 child = copyVisibleBranch(source, original.children[index], visible, coverage, base_lod, finer_coverage);
			if(child >= 0)
			{
				visible[new_index].children[child_count++] = static_cast<uint32>(child);
			}
		}
		if(child_count == 0)
		{
			visible.resize(new_index);
			return -1;
		}
		visible[new_index].child_count = child_count;
		updateAggregate(visible, new_index);
		return static_cast<int32>(new_index);
	}

	uint32 PlanetBvhBuilder::insertSurface(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
		uint32 node_index, uint32 surface_node_index)
	{
		if(nodes[node_index].child_count == 0u || nodes[node_index].window_lod >= 0)
		{
			PlanetBvhNode parent{};
			parent.children[0] = node_index;
			parent.children[1] = surface_node_index;
			parent.child_count = 2u;
			parent.visible_octant_mask = nodes[node_index].visible_octant_mask | nodes[surface_node_index].visible_octant_mask;
			parent.bounds_minimum = glm::min(nodes[node_index].bounds_minimum,
				nodes[surface_node_index].bounds_minimum);
			parent.bounds_maximum = glm::max(nodes[node_index].bounds_maximum,
				nodes[surface_node_index].bounds_maximum);
			const uint32 parent_index = static_cast<uint32>(nodes.size());
			nodes.push(parent);
			return parent_index;
		}

		const uint32 child_count = nodes[node_index].child_count;
		if(child_count < 4u)
		{
			nodes[node_index].children[child_count] = surface_node_index;
			++nodes[node_index].child_count;
			updateAggregate(nodes, node_index);
			return node_index;
		}

		uint32 best_child_index = 0;
		float best_area_increase = std::numeric_limits<float>::max();
		for(uint32 child_index = 0; child_index < child_count; ++child_index)
		{
			const PlanetBvhNode& child = nodes[nodes[node_index].children[child_index]];
			const glm::vec3 combined_minimum = glm::min(child.bounds_minimum,
				nodes[surface_node_index].bounds_minimum);
			const glm::vec3 combined_maximum = glm::max(child.bounds_maximum,
				nodes[surface_node_index].bounds_maximum);
			PlanetBvhNode combined_bounds{};
			combined_bounds.bounds_minimum = combined_minimum;
			combined_bounds.bounds_maximum = combined_maximum;
			const float area_increase = surfaceArea(combined_bounds) - surfaceArea(child);
			if(area_increase < best_area_increase)
			{
				best_area_increase = area_increase;
				best_child_index = child_index;
			}
		}
		const uint32 child_node_index = nodes[node_index].children[best_child_index];
		const uint32 updated_child_index = insertSurface(nodes, child_node_index, surface_node_index);
		nodes[node_index].children[best_child_index] = updated_child_index;
		updateAggregate(nodes, node_index);
		return node_index;
	}

	void PlanetBvhBuilder::updateAggregate(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
		uint32 node_index)
	{
		PlanetBvhNode& node = nodes[node_index];
		node.bounds_minimum = glm::vec3(std::numeric_limits<float>::max());
		node.bounds_maximum = glm::vec3(std::numeric_limits<float>::lowest());
		uint32 octant_mask = 0u;
		for(uint32 child_index = 0; child_index < node.child_count; ++child_index)
		{
			const PlanetBvhNode& child = nodes[node.children[child_index]];
			node.bounds_minimum = glm::min(node.bounds_minimum, child.bounds_minimum);
			node.bounds_maximum = glm::max(node.bounds_maximum, child.bounds_maximum);
			octant_mask |= child.visible_octant_mask;
		}
		node.visible_octant_mask = octant_mask;
	}

	float PlanetBvhBuilder::surfaceArea(const PlanetBvhNode& node)
	{
		const glm::vec3 extent = glm::max(glm::vec3(node.bounds_maximum - node.bounds_minimum), glm::vec3(0.0f));
		return 2.0f * (extent.x * extent.y + extent.y * extent.z + extent.z * extent.x);
	}

}

#include <limits>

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
		uint32 block_roots[2][block_count];
		for(auto& medium_roots : block_roots)
		{
			for(uint32& root : medium_roots)
			{
				root = invalid_index;
			}
		}
		for(const PlanetBvhSurface& surface : surfaces)
		{
			PlanetBvhNode leaf{};
			leaf.surface = surface;
			const glm::vec3 center(origin_offset + glm::dvec3(surface.point_radius));
			leaf.surface.point_radius = glm::vec4(center, surface.point_radius.w);
			const glm::vec3 normal(surface.normal);
			const glm::vec3 padding = (glm::abs(center) + surface.point_radius.w) * (4.0f * std::numeric_limits<float>::epsilon());
			// A disk projects to a shorter interval along the axes close to its normal.
			const glm::vec3 squared = normal * normal;
			const glm::vec3 projected_radius = glm::sqrt(glm::vec3(squared.y + squared.z,
				squared.x + squared.z, squared.x + squared.y)) * surface.point_radius.w;
			const glm::vec3 extent = projected_radius + padding;
			leaf.bounds_minimum = glm::vec4(center - extent, 0.0f);
			leaf.bounds_maximum = glm::vec4(center + extent, 0.0f);
			leaf.data = glm::uvec4(0u, 0u, 0u, 1u << surface.metadata.y);
			const uint32 leaf_index = static_cast<uint32>(nodes.size());
			nodes.push(leaf);
			const glm::uvec3 block(glm::clamp(glm::dvec3(surface.point_radius) / block_size, glm::dvec3(0.0),
				glm::dvec3(blocks_per_axis - 1)));
			const uint32 block_index = (block.z * blocks_per_axis + block.y) * blocks_per_axis + block.x;
			uint32& root = block_roots[surface.metadata.y - 1][block_index];
			root = root == invalid_index ? leaf_index : insertSurface(nodes, root, leaf_index);
		}
		uint32 window_roots[2];
		size_t window_root_count = 0;
		for(auto& medium_roots : block_roots)
		{
			size_t medium_root_count = 0;
			for(uint32 root : medium_roots)
			{
				if(root != invalid_index)
				{
					medium_roots[medium_root_count++] = root;
				}
			}
			if(medium_root_count != 0)
			{
				window_roots[window_root_count++] = joinRoots(nodes, std::span(medium_roots, medium_root_count));
			}
		}
		return window_root_count == 0 ? invalid_index : joinRoots(nodes, std::span(window_roots, window_root_count));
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
				parent.data.z = static_cast<uint32>(count);
				for(uint32 child = 0; child < count; ++child)
				{
					parent.traversal[child] = roots[first + child];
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
		nodes[window_root].data.y = static_cast<uint32>(lod_level + 1);
		if(tree_root < 0)
		{
			return static_cast<int32>(window_root);
		}
		return static_cast<int32>(insertSurface(nodes, static_cast<uint32>(tree_root), window_root));
	}

	int32 PlanetBvhBuilder::buildVisibleTree(const danikk_framework::DynamicArray<PlanetBvhNode>& source,
		int32 tree_root, danikk_framework::DynamicArray<PlanetBvhNode>& visible,
		std::span<const glm::vec4> coverage, int base_lod)
	{
		if(tree_root < 0)
		{
			return -1;
		}
		return copyVisibleBranch(source, tree_root, visible, coverage, base_lod, {});
	}

	int32 PlanetBvhBuilder::copyVisibleBranch(const danikk_framework::DynamicArray<PlanetBvhNode>& source,
		uint32 node_index, danikk_framework::DynamicArray<PlanetBvhNode>& visible,
		std::span<const glm::vec4> coverage, int base_lod, std::span<const glm::vec4> finer_coverage)
	{
		const PlanetBvhNode& original = source[node_index];
		if(original.data.w == 0u)
		{
			return -1;
		}
		if(original.data.y != 0u)
		{
			const int window_lod = static_cast<int>(original.data.y) - 1;
			const int finer_count = glm::clamp(window_lod - base_lod, 0, static_cast<int>(coverage.size()));
			finer_coverage = coverage.first(finer_count);
		}
		bool overlaps_coverage = false;
		for(const glm::vec4& window : finer_coverage)
		{
			if(window.w <= 0.0f)
			{
				continue;
			}
			const glm::vec3 minimum = glm::vec3(original.bounds_minimum) - glm::vec3(window);
			const glm::vec3 maximum = glm::vec3(original.bounds_maximum) - glm::vec3(window);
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
		if(original.data.z == 0u)
		{
			visible[new_index].data.x = new_index + 1u;
			visible[new_index].surface.metadata.w = overlaps_coverage ? 1u : 0u;
			return static_cast<int32>(new_index);
		}
		if(!overlaps_coverage)
		{
			finer_coverage = {};
		}
		uint32 child_count = 0;
		for(uint32 index = 0; index < original.data.z; ++index)
		{
			const int32 child = copyVisibleBranch(source, original.traversal[index], visible, coverage, base_lod, finer_coverage);
			if(child >= 0)
			{
				visible[new_index].traversal[child_count++] = static_cast<uint32>(child);
			}
		}
		if(child_count == 0)
		{
			visible.resize(new_index);
			return -1;
		}
		visible[new_index].data.z = child_count;
		visible[new_index].data.x = static_cast<uint32>(visible.size());
		updateAggregate(visible, new_index);
		return static_cast<int32>(new_index);
	}

	uint32 PlanetBvhBuilder::insertSurface(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
		uint32 node_index, uint32 surface_node_index)
	{
		if(nodes[node_index].data.z == 0u || nodes[node_index].data.y != 0u)
		{
			PlanetBvhNode parent{};
			parent.traversal = glm::uvec4(node_index, surface_node_index, 0u, 0u);
			parent.data = glm::uvec4(0u, 0u, 2u,
				nodes[node_index].data.w | nodes[surface_node_index].data.w);
			parent.bounds_minimum = glm::min(nodes[node_index].bounds_minimum,
				nodes[surface_node_index].bounds_minimum);
			parent.bounds_maximum = glm::max(nodes[node_index].bounds_maximum,
				nodes[surface_node_index].bounds_maximum);
			const uint32 parent_index = static_cast<uint32>(nodes.size());
			nodes.push(parent);
			return parent_index;
		}

		const uint32 child_count = nodes[node_index].data.z;
		if(child_count < 4u)
		{
			nodes[node_index].traversal[child_count] = surface_node_index;
			++nodes[node_index].data.z;
			updateAggregate(nodes, node_index);
			return node_index;
		}

		uint32 best_child_index = 0;
		float best_area_increase = std::numeric_limits<float>::max();
		for(uint32 child_index = 0; child_index < child_count; ++child_index)
		{
			const PlanetBvhNode& child = nodes[nodes[node_index].traversal[child_index]];
			const glm::vec4 combined_minimum = glm::min(child.bounds_minimum,
				nodes[surface_node_index].bounds_minimum);
			const glm::vec4 combined_maximum = glm::max(child.bounds_maximum,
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
		const uint32 child_node_index = nodes[node_index].traversal[best_child_index];
		const uint32 updated_child_index = insertSurface(nodes, child_node_index, surface_node_index);
		nodes[node_index].traversal[best_child_index] = updated_child_index;
		updateAggregate(nodes, node_index);
		return node_index;
	}

	void PlanetBvhBuilder::updateAggregate(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
		uint32 node_index)
	{
		PlanetBvhNode& node = nodes[node_index];
		node.bounds_minimum = glm::vec4(std::numeric_limits<float>::max());
		node.bounds_maximum = glm::vec4(std::numeric_limits<float>::lowest());
		uint32 medium_mask = 0u;
		for(uint32 child_index = 0; child_index < node.data.z; ++child_index)
		{
			const PlanetBvhNode& child = nodes[node.traversal[child_index]];
			node.bounds_minimum = glm::min(node.bounds_minimum, child.bounds_minimum);
			node.bounds_maximum = glm::max(node.bounds_maximum, child.bounds_maximum);
			medium_mask |= child.data.w;
		}
		node.data.w = medium_mask;
	}

	float PlanetBvhBuilder::surfaceArea(const PlanetBvhNode& node)
	{
		const glm::vec3 extent = glm::max(glm::vec3(node.bounds_maximum - node.bounds_minimum), glm::vec3(0.0f));
		return 2.0f * (extent.x * extent.y + extent.y * extent.z + extent.z * extent.x);
	}

}

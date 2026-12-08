#include <limits>

#include <danikk_space_engine/render/planet_bvh.h>

namespace danikk_space_engine
{
	int32 PlanetBvhBuilder::build(danikk_framework::DynamicArray<PlanetBvhSurface>& surfaces,
		danikk_framework::DynamicArray<PlanetBvhNode>& nodes)
	{
		nodes.resize(0);
		uint32 root_index = std::numeric_limits<uint32>::max();
		for(const PlanetBvhSurface& surface : surfaces)
		{
			PlanetBvhNode leaf{};
			const glm::vec3 radius(surface.point_radius.w);
			leaf.bounds_minimum = glm::vec4(glm::vec3(surface.point_radius) - radius, 0.0f);
			leaf.bounds_maximum = glm::vec4(glm::vec3(surface.point_radius) + radius, 0.0f);
			leaf.data = glm::uvec4(0u, 0u, 0u, 1u << surface.metadata.y);
			leaf.surface = surface;
			const uint32 leaf_index = static_cast<uint32>(nodes.size());
			nodes.push(leaf);
			root_index = root_index == std::numeric_limits<uint32>::max()
				? leaf_index : insertSurface(nodes, root_index, leaf_index);
		}
		if(root_index != std::numeric_limits<uint32>::max())
		{
			assignEscapeIndices(nodes, root_index, static_cast<uint32>(nodes.size()));
			return static_cast<int32>(root_index);
		}
		return -1;
	}

	uint32 PlanetBvhBuilder::insertSurface(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
		uint32 node_index, uint32 surface_node_index)
	{
		if(nodes[node_index].data.z == 0u)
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

	void PlanetBvhBuilder::assignEscapeIndices(danikk_framework::DynamicArray<PlanetBvhNode>& nodes,
		uint32 node_index, uint32 escape_index)
	{
		PlanetBvhNode& node = nodes[node_index];
		node.data.x = escape_index;
		const uint32 child_count = node.data.z;
		for(uint32 child_index = 0; child_index < child_count; ++child_index)
		{
			const uint32 child_node_index = node.traversal[child_index];
			const uint32 child_escape_index = child_index + 1u < child_count
				? node.traversal[child_index + 1u] : escape_index;
			assignEscapeIndices(nodes, child_node_index, child_escape_index);
		}
	}
}

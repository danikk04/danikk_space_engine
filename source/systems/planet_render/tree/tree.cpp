#include <cmath>

#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/tree/tree.h>

namespace danikk_space_engine
{
	PlanetTerrainTree::PlanetTerrainTree(const PlanetSettings& settings)
	{
		constexpr uint32 minimum_node_width_exponent = 5;
		constexpr double terrain_surface_margin = 15000.0;
		const double required_root_side = glm::max(
			std::ldexp(1.0, static_cast<int>(minimum_node_width_exponent)),
			2.0 * (settings.radius + terrain_surface_margin));
		root_side_exponent = static_cast<uint32>(std::ceil(std::log2(required_root_side)));
		root_side_exponent = glm::max(root_side_exponent, minimum_node_width_exponent);
		initial_root_half_extent = std::ldexp(1.0, static_cast<int>(root_side_exponent) - 1);
		minimum_node_width = std::ldexp(1.0, static_cast<int>(minimum_node_width_exponent));
		maximum_depth = static_cast<uint8>(root_side_exponent - minimum_node_width_exponent);
	}

	bool PlanetTerrainNode::intersectsBounds(const glm::dvec3& minimum,
		const glm::dvec3& maximum, double half_extent) const
	{
		const glm::dvec3 node_minimum = center - glm::dvec3(half_extent);
		const glm::dvec3 node_maximum = center + glm::dvec3(half_extent);
		for(uint8 axis = 0; axis < 3; ++axis)
		{
			if(node_maximum[axis] < minimum[axis] || node_minimum[axis] > maximum[axis])
			{
				return false;
			}
		}
		return true;
	}

	bool PlanetTerrainNode::intersectsSphere(const glm::dvec3& sphere_center,
		double sphere_radius, double half_extent) const
	{
		const glm::dvec3 node_minimum = center - glm::dvec3(half_extent);
		const glm::dvec3 node_maximum = center + glm::dvec3(half_extent);
		const glm::dvec3 closest_point = glm::clamp(sphere_center, node_minimum, node_maximum);
		const glm::dvec3 delta = sphere_center - closest_point;
		return glm::dot(delta, delta) <= sphere_radius * sphere_radius;
	}

	bool PlanetTerrainNode::hasCurrentMesh(uint64 terrain_revision,
		PlanetMeshGenerator expected_generator) const
	{
		return mesh_revision == terrain_revision && mesh_generator == expected_generator
			&& mesh_generated;
	}

	PlanetTerrainNodeId PlanetTerrainTree::createRoot()
	{
		if(root_id != invalid_node)
		{
			return root_id;
		}
		const PlanetTerrainNodeId root_id = danikk_framework::Octree<
			PlanetTerrainNode, PlanetTerrainNodeId>::createRoot(
				glm::dvec3(0.0));
		if(root_id == invalid_node)
		{
			return invalid_node;
		}
		nodes[root_id].depth = 0;
		nodes[root_id].generation_id = next_node_generation_id++;
		if(next_node_generation_id == 0)
		{
			next_node_generation_id++;
		}
		return root_id;
	}

	bool PlanetTerrainTree::ensureChildren(PlanetTerrainNodeId parent_id)
	{
		if(parent_id >= nodes.size())
		{
			return false;
		}
		if(nodes[parent_id].hasChildren())
		{
			return true;
		}
		const uint8 child_depth = static_cast<uint8>(nodes[parent_id].depth + 1);
		const double parent_half_extent = getNodeHalfExtent(nodes[parent_id].depth);
		if(nodes.size() + 8 > maximum_node_count || !splitNode(parent_id, parent_half_extent))
		{
			return false;
		}
		for(uint8 child_index = 0; child_index < 8; ++child_index)
		{
			const PlanetTerrainNodeId child_id = nodes[parent_id].children[child_index];
			nodes[child_id].depth = child_depth;
			nodes[child_id].generation_id = next_node_generation_id++;
			if(next_node_generation_id == 0)
			{
				next_node_generation_id++;
			}
		}
		return true;
	}

	double PlanetTerrainTree::getNodeHalfExtent(uint32 depth) const
	{
		return std::ldexp(initial_root_half_extent, -static_cast<int>(depth));
	}
}

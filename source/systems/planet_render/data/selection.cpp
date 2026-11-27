#include <cmath>

#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet_render/data/data.h>
#include <danikk_space_engine/systems/planet_render/system/internal.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint8 terrain_generation_diameter = 4;
		constexpr uint8 terrain_render_center_cutout_diameter = 2;
	}

	uint8 PlanetRenderData::getCurrentTerrainDepth() const
	{
		return getTerrainDepth(streaming_height);
	}

	uint8 PlanetRenderData::getTerrainDepth(double height) const
	{
		const double minimum_height = terrain_tree.minimum_node_width;
		const double maximum_height = std::ldexp(1.0,
			static_cast<int>(terrain_tree.root_side_exponent));
		const double clamped_height = glm::clamp(height, minimum_height, maximum_height);
		const uint32 height_exponent = static_cast<uint32>(std::ceil(std::log2(clamped_height)));
		const int32 depth = static_cast<int32>(terrain_tree.root_side_exponent)
			- static_cast<int32>(height_exponent);
		return static_cast<uint8>(glm::clamp(depth, 0,
			static_cast<int32>(terrain_tree.maximum_depth)));
	}

	glm::dvec3 PlanetRenderData::getTerrainCoverageAnchor() const
	{
		glm::dvec3 anchor = streaming_camera_position;
		if(streaming_height >= 0.0)
		{
			const double camera_radius = glm::length(streaming_camera_position);
			if(camera_radius > 1e-9)
			{
				anchor *= (camera_radius - streaming_height) / camera_radius;
			}
		}
		return anchor;
	}

	size_t PlanetRenderData::ensureTerrainCoverageNodes(const PlanetSettings& planet_settings)
	{
		DSE_WATCH();
		if(!terrain_tree.nodes.isOccupied(terrain_tree.root_index))
		{
			return 0;
		}

		const uint8 current_depth = getCurrentTerrainDepth();
		const glm::dvec3 anchor = getTerrainCoverageAnchor();
		size_t target_node_count = 0;
		for(PlanetTerrainTree::Iterator iterator = terrain_tree.begin(); iterator != terrain_tree.end();)
		{
			const PlanetTerrainNodeIndex node_index = *iterator;
			const uint8 depth = static_cast<uint8>(iterator.depth());
			PlanetTerrainNode& node = terrain_tree.nodes[node_index];
			const double node_half_extent = terrain_tree.getNodeHalfExtent(depth);
			const glm::dvec3 node_center = iterator.center();
			if(depth > current_depth || !node.isInTerrainRenderRegion(render_window_minimum,
				render_window_maximum, node_center, streaming_camera_position, streaming_height,
				planet_settings, node_half_extent))
			{
				iterator.skipNode();
				continue;
			}

			const bool generation_coverage = terrain_tree.isInRenderCoverage(node,
				node_center, node_half_extent, anchor, current_depth, terrain_generation_diameter, 0);
			if(generation_coverage)
			{
				target_node_count++;
			}
			if(depth < current_depth && terrain_tree.intersectsTerrainCoverage(node,
				node_center, node_half_extent, anchor, current_depth, terrain_generation_diameter))
			{
				if(terrain_tree.ensureChildren(iterator))
				{
					++iterator;
				}
				else
				{
					iterator.skipNode();
				}
				continue;
			}

			const bool may_refine_center = !planet_render_internal::target_terrain_depth_only
				&& depth == current_depth && depth < terrain_tree.maximum_depth;
			if(may_refine_center)
			{
				const double center_half_extent = terrain_render_center_cutout_diameter * node_half_extent;
				const glm::dvec3 center_minimum = anchor - glm::dvec3(center_half_extent);
				const glm::dvec3 center_maximum = anchor + glm::dvec3(center_half_extent);
				if(node.intersectsBounds(node_center, center_minimum, center_maximum, node_half_extent)
					&& terrain_tree.ensureChildren(iterator))
				{
					++iterator;
					continue;
				}
			}
			iterator.skipNode();
		}
		return target_node_count;
	}
}

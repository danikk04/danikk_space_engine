#include <cmath>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/data/data.h>
#include <danikk_space_engine/systems/planet_render/system/internal.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr bool log_terrain_render_selection = false;
		constexpr bool log_terrain_render_nodes = false;
		constexpr uint32 terrain_render_selection_log_interval = 30;
		constexpr uint8 terrain_generation_diameter = 4;
		constexpr uint8 terrain_render_diameter = 4;
		constexpr uint8 terrain_render_center_cutout_diameter = 2;

		uint32 terrain_render_selection_log_counter = 0;

		bool areTerrainChildrenReadyForRenderCutout(PlanetTerrainTree& terrain_tree,
			const PlanetTerrainTree::Iterator& parent_iterator, uint64 terrain_revision,
			PlanetMeshGenerator mesh_generator, const glm::dvec3& render_window_minimum,
			const glm::dvec3& render_window_maximum,
			const glm::dvec3& camera_position, double height,
			const PlanetSettings& planet_settings)
		{
			if(!terrain_tree.ensureChildren(*parent_iterator))
			{
				return false;
			}
			bool has_renderable_child = false;
			for(uint8 child_index = 0; child_index < 8; ++child_index)
			{
				PlanetTerrainTree::Iterator child_iterator = parent_iterator;
				if(!child_iterator.descendToChild(child_index))
				{
					return false;
				}
				const PlanetTerrainNodeId child_id = *child_iterator;
				const PlanetTerrainNode& child = terrain_tree.nodes[child_id];
				if(!child.isInTerrainRenderRegion(render_window_minimum, render_window_maximum,
					camera_position, height, planet_settings,
					terrain_tree.getNodeHalfExtent(child_iterator.depth())))
				{
					continue;
				}
				has_renderable_child = true;
				if(!child.hasCurrentMesh(terrain_revision, mesh_generator))
				{
					return false;
				}
			}
			return has_renderable_child;
		}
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

	void PlanetRenderData::updateTerrainGenerationSelection(const PlanetSettings& planet_settings)
	{
		DSE_WATCH();
		terrain_generation_selection.clear();
		if(terrain_tree.root_id >= terrain_tree.nodes.size())
		{
			return;
		}

		const uint8 current_depth = getCurrentTerrainDepth();
		glm::dvec3 anchor = streaming_camera_position;
		if(streaming_height >= 0.0)
		{
			const double camera_radius = glm::length(streaming_camera_position);
			if(camera_radius > 1e-9)
			{
				anchor *= (camera_radius - streaming_height) / camera_radius;
			}
		}
		for(PlanetTerrainTree::Iterator iterator = terrain_tree.begin(); iterator != terrain_tree.end();)
		{
			const PlanetTerrainNodeId node_id = *iterator;
			const uint8 depth = static_cast<uint8>(iterator.depth());
			PlanetTerrainNode& node = terrain_tree.nodes[node_id];
			const double node_half_extent = terrain_tree.getNodeHalfExtent(depth);
			if(depth > terrain_tree.maximum_depth)
			{
				iterator.skipNode();
				continue;
			}
			if(!node.isInTerrainRenderRegion(render_window_minimum, render_window_maximum,
				streaming_camera_position, streaming_height, planet_settings, node_half_extent))
			{
				iterator.skipNode();
				continue;
			}
			const bool generation_coverage = terrain_tree.isInRenderCoverage(node,
				node_half_extent, anchor, current_depth, terrain_generation_diameter, 0);
			const bool render_coverage = terrain_tree.isInRenderCoverage(node,
				node_half_extent, anchor, current_depth, terrain_render_diameter,
				terrain_render_center_cutout_diameter);
			if(generation_coverage || render_coverage)
			{
				terrain_generation_selection.push(node_id);
			}
			if(depth >= current_depth || depth >= terrain_tree.maximum_depth)
			{
				iterator.skipNode();
				continue;
			}
			const bool intersects_generation_coverage = terrain_tree.intersectsTerrainCoverage(
				node, node_half_extent, anchor, current_depth, terrain_generation_diameter);
			const bool intersects_render_coverage = terrain_tree.intersectsTerrainCoverage(
				node, node_half_extent, anchor, current_depth, terrain_render_diameter);
			if(!intersects_generation_coverage && !intersects_render_coverage)
			{
				iterator.skipNode();
				continue;
			}
			if(!terrain_tree.ensureChildren(node_id))
			{
				iterator.skipNode();
				continue;
			}
			++iterator;
		}
	}

	void PlanetRenderData::updateTerrainRenderSelection(const PlanetSettings& planet_settings)
	{
		DSE_WATCH();
		for(const PlanetTerrainNodeId node_id : terrain_render_selection)
		{
			if(node_id < terrain_tree.nodes.size())
			{
				terrain_tree.nodes[node_id].render_active = false;
			}
		}
		terrain_render_selection.clear();
		if(terrain_tree.root_id >= terrain_tree.nodes.size())
		{
			return;
		}

		const uint8 current_depth = getCurrentTerrainDepth();
		const uint8 coarsest_depth = planet_render_internal::target_terrain_depth_only
			? current_depth
			: (current_depth > 5 ? static_cast<uint8>(current_depth - 5) : 0);
		const uint8 finest_render_depth = planet_render_internal::target_terrain_depth_only
			? current_depth
			: glm::min(static_cast<uint8>(current_depth + 1), terrain_tree.maximum_depth);
		glm::dvec3 anchor = streaming_camera_position;
		if(streaming_height >= 0.0)
		{
			const double camera_radius = glm::length(streaming_camera_position);
			if(camera_radius > 1e-9)
			{
				anchor *= (camera_radius - streaming_height) / camera_radius;
			}
		}
		for(PlanetTerrainTree::Iterator iterator = terrain_tree.begin(); iterator != terrain_tree.end();)
		{
			const PlanetTerrainNodeId node_id = *iterator;
			const uint8 depth = static_cast<uint8>(iterator.depth());
			PlanetTerrainNode& node = terrain_tree.nodes[node_id];
			const double node_half_extent = terrain_tree.getNodeHalfExtent(depth);
			if(depth > finest_render_depth)
			{
				iterator.skipNode();
				continue;
			}
			if(!node.isInTerrainRenderRegion(render_window_minimum, render_window_maximum,
				streaming_camera_position, streaming_height, planet_settings, node_half_extent))
			{
				iterator.skipNode();
				continue;
			}
			if(depth < coarsest_depth)
			{
				const double coarsest_node_width = std::ldexp(
					terrain_tree.initial_root_half_extent * 2.0, -static_cast<int>(coarsest_depth));
				const double coarsest_coverage_half_extent =
					static_cast<double>(terrain_render_diameter) * coarsest_node_width * 0.5;
				const glm::dvec3 coverage_minimum = anchor - glm::dvec3(coarsest_coverage_half_extent);
				const glm::dvec3 coverage_maximum = anchor + glm::dvec3(coarsest_coverage_half_extent);
				if(!node.intersectsBounds(coverage_minimum, coverage_maximum, node_half_extent)
					|| !terrain_tree.ensureChildren(node_id))
				{
					iterator.skipNode();
					continue;
				}
				++iterator;
				continue;
			}
			if(depth == coarsest_depth)
			{
				const double outer_half_extent = static_cast<double>(terrain_render_diameter) * node_half_extent;
				bool inside_outer_coverage = true;
				for(uint8 axis = 0; axis < 3; ++axis)
				{
					if(std::abs(node.center[axis] - anchor[axis]) > outer_half_extent)
					{
						inside_outer_coverage = false;
						break;
					}
				}
				if(!inside_outer_coverage)
				{
					iterator.skipNode();
					continue;
				}
			}
			bool refine_render_coverage = false;
			if(depth < finest_render_depth)
			{
				const double finer_coverage_half_extent = static_cast<double>(terrain_render_center_cutout_diameter)
					* node_half_extent;
				const glm::dvec3 finer_coverage_minimum = anchor
					- glm::dvec3(finer_coverage_half_extent);
				const glm::dvec3 finer_coverage_maximum = anchor
					+ glm::dvec3(finer_coverage_half_extent);
				refine_render_coverage = node.intersectsBounds(finer_coverage_minimum,
					finer_coverage_maximum, node_half_extent)
					&& areTerrainChildrenReadyForRenderCutout(terrain_tree, iterator,
						terrain_tree_revision, settings.planet_mesh_generator, render_window_minimum,
						render_window_maximum, streaming_camera_position, streaming_height, planet_settings);
			}
			if(refine_render_coverage)
			{
				++iterator;
				continue;
			}
			bool generation_node_found = false;
			for(const PlanetTerrainNodeId generation_node_id : terrain_generation_selection)
			{
				if(generation_node_id == node_id)
				{
					generation_node_found = true;
					break;
				}
			}
			if(!generation_node_found)
			{
				terrain_generation_selection.push(node_id);
			}
			node.render_active = true;
			terrain_render_selection.push(node_id);
			iterator.skipNode();
		}

		if constexpr(log_terrain_render_selection || log_terrain_render_nodes)
		{
			terrain_render_selection_log_counter++;
			if(terrain_render_selection_log_counter % terrain_render_selection_log_interval == 0)
			{
				if constexpr(log_terrain_render_selection)
				{
					danikk_framework::formatLogInfo("Planet render selection: planet=% target_depth=% nodes=%",
						planet_id, current_depth, terrain_render_selection.size());
				}
				if constexpr(log_terrain_render_nodes)
				{
					uint8 logged_coarse_nodes = 0;
					for(const PlanetTerrainNodeId node_id : terrain_render_selection)
					{
						if(node_id >= terrain_tree.nodes.size())
						{
							continue;
						}
						const PlanetTerrainNode& node = terrain_tree.nodes[node_id];
						if(node.depth + 5 < current_depth || node.depth > current_depth || logged_coarse_nodes >= 12)
						{
							continue;
						}
						danikk_framework::formatLogInfo("Planet render node: planet=% depth=% offset=% center=(%,%,%) half_extent=% mesh=%",
							planet_id, node.depth, current_depth - node.depth, node.center.x, node.center.y,
							node.center.z, terrain_tree.getNodeHalfExtent(node.depth), node.mesh.mesh != nullptr);
						logged_coarse_nodes++;
					}
				}
			}
		}
	}

}

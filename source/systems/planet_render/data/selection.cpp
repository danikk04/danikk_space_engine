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
			PlanetTerrainNodeId parent_id, uint64 terrain_revision,
			PlanetMeshGenerator mesh_generator, const glm::dvec3& render_window_minimum,
			const glm::dvec3& render_window_maximum,
			const glm::dvec3& camera_position, double height,
			const PlanetSettings& planet_settings)
		{
			if(!terrain_tree.ensureChildren(parent_id))
			{
				return false;
			}
			const PlanetTerrainNode& parent = terrain_tree.nodes[parent_id];
			bool has_renderable_child = false;
			for(uint8 child_index = 0; child_index < 8; ++child_index)
			{
				const PlanetTerrainNodeId child_id = parent.children[child_index];
				if(child_id >= terrain_tree.nodes.size())
				{
					return false;
				}
				const PlanetTerrainNode& child = terrain_tree.nodes[child_id];
				if(!child.isInTerrainRenderRegion(render_window_minimum, render_window_maximum,
					camera_position, height, planet_settings))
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
		collectTerrainGenerationSelectionNode(terrain_tree.root_id, 0,
			planet_settings, anchor, current_depth, terrain_generation_diameter);
	}

	void PlanetRenderData::collectTerrainGenerationSelectionNode(
		PlanetTerrainNodeId node_id, uint8 depth, const PlanetSettings& planet_settings,
		const glm::dvec3& anchor, uint8 current_depth, uint8 generation_diameter)
	{
		if(node_id >= terrain_tree.nodes.size() || depth > terrain_tree.maximum_depth)
		{
			return;
		}
		PlanetTerrainNode& node = terrain_tree.nodes[node_id];
		if(!node.isInTerrainRenderRegion(render_window_minimum, render_window_maximum,
			streaming_camera_position, streaming_height, planet_settings))
		{
			return;
		}
		const bool generation_coverage = terrain_tree.isInRenderCoverage(node,
			anchor, current_depth, terrain_generation_diameter, 0);
		const bool render_coverage = terrain_tree.isInRenderCoverage(node,
			anchor, current_depth, terrain_render_diameter, terrain_render_center_cutout_diameter);
		if(generation_coverage || render_coverage)
		{
			terrain_generation_selection.push(node_id);
		}
		if(depth >= current_depth || depth >= terrain_tree.maximum_depth)
		{
			return;
		}
		const bool intersects_generation_coverage = terrain_tree.intersectsTerrainCoverage(
			node, anchor, current_depth, terrain_generation_diameter);
		const bool intersects_render_coverage = terrain_tree.intersectsTerrainCoverage(
			node, anchor, current_depth, terrain_render_diameter);
		if(!intersects_generation_coverage && !intersects_render_coverage)
		{
			return;
		}
		if(!terrain_tree.ensureChildren(node_id))
		{
			return;
		}

		PlanetTerrainNodeId child_ids[8];
		for(uint8 child_index = 0; child_index < 8; ++child_index)
		{
			child_ids[child_index] = terrain_tree.nodes[node_id].children[child_index];
		}
		for(uint8 child_index = 0; child_index < 8; ++child_index)
		{
			collectTerrainGenerationSelectionNode(child_ids[child_index],
				static_cast<uint8>(depth + 1), planet_settings, anchor,
				current_depth, generation_diameter);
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
		collectTerrainRenderSelectionNode(terrain_tree.root_id, 0,
			planet_settings, anchor, finest_render_depth, coarsest_depth, terrain_render_diameter,
			terrain_render_center_cutout_diameter);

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
							node.center.z, node.half_extent, node.mesh.mesh != nullptr);
						logged_coarse_nodes++;
					}
				}
			}
		}
	}

	void PlanetRenderData::collectTerrainRenderSelectionNode(PlanetTerrainNodeId node_id,
		uint8 depth, const PlanetSettings& planet_settings, const glm::dvec3& anchor,
		uint8 finest_render_depth, uint8 coarsest_depth, uint8 render_diameter,
		uint8 center_cutout_diameter)
	{
		if(node_id >= terrain_tree.nodes.size() || depth > finest_render_depth)
		{
			return;
		}
		PlanetTerrainNode& node = terrain_tree.nodes[node_id];
		if(!node.isInTerrainRenderRegion(render_window_minimum, render_window_maximum,
			streaming_camera_position, streaming_height, planet_settings))
		{
			return;
		}

		if(depth < coarsest_depth)
		{
			const double coarsest_node_width = std::ldexp(
				terrain_tree.initial_root_half_extent * 2.0, -static_cast<int>(coarsest_depth));
			const double coarsest_coverage_half_extent =
				static_cast<double>(render_diameter) * coarsest_node_width * 0.5;
			const glm::dvec3 coverage_minimum = anchor - glm::dvec3(coarsest_coverage_half_extent);
			const glm::dvec3 coverage_maximum = anchor + glm::dvec3(coarsest_coverage_half_extent);
			if(!node.intersectsBounds(coverage_minimum, coverage_maximum))
			{
				return;
			}
			if(!terrain_tree.ensureChildren(node_id))
			{
				return;
			}
			PlanetTerrainNodeId child_ids[8];
			for(uint8 child_index = 0; child_index < 8; ++child_index)
			{
				child_ids[child_index] = terrain_tree.nodes[node_id].children[child_index];
			}
			for(uint8 child_index = 0; child_index < 8; ++child_index)
			{
				collectTerrainRenderSelectionNode(child_ids[child_index],
					static_cast<uint8>(depth + 1), planet_settings, anchor,
					finest_render_depth, coarsest_depth, render_diameter,
					center_cutout_diameter);
			}
			return;
		}

		if(depth == coarsest_depth)
		{
			const double outer_half_extent = static_cast<double>(render_diameter) * node.half_extent;
			for(uint8 axis = 0; axis < 3; ++axis)
			{
				if(std::abs(node.center[axis] - anchor[axis]) > outer_half_extent)
				{
					return;
				}
			}
		}

		if(depth < finest_render_depth)
		{
			const double finer_coverage_half_extent = static_cast<double>(center_cutout_diameter)
				* node.half_extent;
			const glm::dvec3 finer_coverage_minimum = anchor
				- glm::dvec3(finer_coverage_half_extent);
			const glm::dvec3 finer_coverage_maximum = anchor
				+ glm::dvec3(finer_coverage_half_extent);
			if(node.intersectsBounds(finer_coverage_minimum, finer_coverage_maximum))
			{
				if(areTerrainChildrenReadyForRenderCutout(terrain_tree, node_id,
					terrain_tree_revision,
					settings.planet_mesh_generator, render_window_minimum, render_window_maximum,
					streaming_camera_position, streaming_height, planet_settings))
				{
					PlanetTerrainNodeId child_ids[8];
					for(uint8 child_index = 0; child_index < 8; ++child_index)
					{
						child_ids[child_index] = terrain_tree.nodes[node_id].children[child_index];
					}
					for(uint8 child_index = 0; child_index < 8; ++child_index)
					{
						collectTerrainRenderSelectionNode(child_ids[child_index],
							static_cast<uint8>(depth + 1), planet_settings, anchor,
							finest_render_depth, coarsest_depth, render_diameter,
							center_cutout_diameter);
					}
					return;
				}
			}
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
		PlanetTerrainNode& selected_node = terrain_tree.nodes[node_id];
		selected_node.render_active = true;
		terrain_render_selection.push(node_id);
	}

}

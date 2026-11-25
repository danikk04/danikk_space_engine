#include <cmath>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/data.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr bool log_terrain_render_selection = false;
		constexpr bool log_terrain_render_nodes = false;
		constexpr bool log_terrain_coverage_barrier = false;
		constexpr uint32 terrain_render_selection_log_interval = 30;
		constexpr uint32 terrain_coverage_barrier_log_interval = 120;

		uint32 terrain_render_selection_log_counter = 0;
		uint32 terrain_coverage_barrier_log_counter = 0;

		uint8 getTerrainCoverageGenerationDiameter(uint8 stage)
		{
			if(stage == 0)
			{
				return 4;
			}
			if(stage == 1)
			{
				return 8;
			}
			if(stage == 2)
			{
				return 12;
			}
			return 12;
		}

		uint8 getTerrainCoverageRenderDiameter(uint8 stage)
		{
			if(stage < 2)
			{
				return 4;
			}
			return 8;
		}

		uint8 getTerrainCoverageCenterCutoutDiameter(uint8 stage)
		{
			if(stage < 2)
			{
				return 2;
			}
			return 4;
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
		const uint8 generation_diameter = getTerrainCoverageGenerationDiameter(terrain_coverage_stage);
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
			planet_settings, anchor, current_depth, generation_diameter);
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
		const uint8 render_diameter = getTerrainCoverageRenderDiameter(terrain_coverage_stage);
		const uint8 center_cutout_diameter =
			getTerrainCoverageCenterCutoutDiameter(terrain_coverage_stage);
		const bool generation_coverage = terrain_tree.isInRenderCoverage(node,
			anchor, current_depth, generation_diameter, 0);
		const bool render_coverage = terrain_tree.isInRenderCoverage(node,
			anchor, current_depth, render_diameter, center_cutout_diameter);
		if(generation_coverage || render_coverage)
		{
			terrain_generation_selection.push(node_id);
		}
		if(depth >= current_depth || depth >= terrain_tree.maximum_depth)
		{
			return;
		}
		const bool intersects_generation_coverage = terrain_tree.intersectsTerrainCoverage(
			node, anchor, current_depth, generation_diameter);
		const bool intersects_render_coverage = terrain_tree.intersectsTerrainCoverage(
			node, anchor, current_depth, render_diameter);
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
		const uint8 coarsest_depth = current_depth > 5
			? static_cast<uint8>(current_depth - 5) : 0;
		const uint8 finest_render_depth = glm::min(
			static_cast<uint8>(current_depth + 1), terrain_tree.maximum_depth);
		glm::dvec3 anchor = streaming_camera_position;
		if(streaming_height >= 0.0)
		{
			const double camera_radius = glm::length(streaming_camera_position);
			if(camera_radius > 1e-9)
			{
				anchor *= (camera_radius - streaming_height) / camera_radius;
			}
		}
		const uint8 render_diameter = getTerrainCoverageRenderDiameter(terrain_coverage_stage);
		const uint8 center_cutout_diameter =
			getTerrainCoverageCenterCutoutDiameter(terrain_coverage_stage);
		collectTerrainRenderSelectionNode(terrain_tree.root_id, 0,
			planet_settings, anchor, finest_render_depth, coarsest_depth, render_diameter,
			center_cutout_diameter);

		if constexpr(log_terrain_render_selection || log_terrain_render_nodes)
		{
			terrain_render_selection_log_counter++;
			if(terrain_render_selection_log_counter % terrain_render_selection_log_interval == 0)
			{
				if constexpr(log_terrain_render_selection)
				{
					danikk_framework::formatLogInfo("Planet render selection: planet=% stage=% target_depth=% nodes=%",
						planet_id, terrain_coverage_stage, current_depth, terrain_render_selection.size());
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
						danikk_framework::formatLogInfo("Planet render node: planet=% depth=% offset=% center=(%,%,%) half_extent=% mesh=% surface_only=%",
							planet_id, node.depth, current_depth - node.depth, node.center.x, node.center.y,
							node.center.z, node.half_extent, node.mesh.mesh != nullptr, node.mesh_surface_only);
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
		const bool expected_surface_only = terrain_tree.isSurfaceOnly(selected_node, planet_settings.radius);
		if(selected_node.mesh_surface_only != expected_surface_only)
		{
			selected_node.mesh_generated = false;
		}
		selected_node.render_active = true;
		terrain_render_selection.push(node_id);
	}

	bool PlanetRenderData::advanceTerrainCoverageStage(const PlanetSettings& planet_settings)
	{
		if(terrain_coverage_stage >= 3 || terrain_generation_selection.size() == 0)
		{
			return false;
		}
		for(const PlanetTerrainNodeId node_id : terrain_generation_selection)
		{
			if(node_id >= terrain_tree.nodes.size())
			{
				return false;
			}
			const PlanetTerrainNode& node = terrain_tree.nodes[node_id];
			const bool expected_surface_only = terrain_tree.isSurfaceOnly(node, planet_settings.radius);
			const bool current_mesh = node.hasCurrentMesh(terrain_tree_revision,
				danikk_space_engine::settings.planet_mesh_generator, expected_surface_only);
			if(!current_mesh)
			{
				if constexpr(log_terrain_coverage_barrier)
				{
					terrain_coverage_barrier_log_counter++;
					if(terrain_coverage_barrier_log_counter % terrain_coverage_barrier_log_interval == 0)
					{
						danikk_framework::formatLogInfo("Planet coverage waiting: planet=% stage=% depth=% node=% selected=% mesh_generated=% mesh_revision=% terrain_revision=% pending=% expected_surface_only=% mesh_surface_only=%",
							planet_id, terrain_coverage_stage, node.depth, node_id,
							terrain_generation_selection.size(), node.mesh_generated, node.mesh_revision,
							terrain_tree_revision, node.generation_pending, expected_surface_only,
							node.mesh_surface_only);
					}
				}
				return false;
			}
		}
		terrain_coverage_stage++;
		return true;
	}
}

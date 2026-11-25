#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/data.h>

namespace danikk_space_engine
{
	namespace
	{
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
		return getTerrainDepth(streaming_camera_position, streaming_height,
			streaming_detail_scale);
	}

	uint8 PlanetRenderData::getTerrainDepth(const glm::dvec3& camera_position,
		double height, double detail_scale) const
	{
		glm::dvec3 anchor = camera_position;
		if(height >= 0.0)
		{
			const double camera_radius = glm::length(camera_position);
			if(camera_radius > 1e-9)
				anchor *= (camera_radius - height) / camera_radius;
		}

		const double target_half_extent = terrain_tree.getTargetHalfExtent(
			camera_position, detail_scale, anchor);
		uint8 depth = 0;
		double level_half_extent = terrain_tree.initial_root_half_extent;
		while(depth < terrain_tree.maximum_depth && level_half_extent > target_half_extent)
		{
			level_half_extent *= 0.5;
			depth++;
		}
		return depth;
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
			node, anchor, current_depth, generation_diameter, 0);
		const bool intersects_render_coverage = terrain_tree.intersectsTerrainCoverage(
			node, anchor, current_depth, render_diameter, center_cutout_diameter);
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
		const uint8 render_diameter = getTerrainCoverageRenderDiameter(terrain_coverage_stage);
		const uint8 center_cutout_diameter =
			getTerrainCoverageCenterCutoutDiameter(terrain_coverage_stage);
		glm::dvec3 anchor = streaming_camera_position;
		if(streaming_height >= 0.0)
		{
			const double camera_radius = glm::length(streaming_camera_position);
			if(camera_radius > 1e-9)
			{
				anchor *= (camera_radius - streaming_height) / camera_radius;
			}
		}

		for(const PlanetTerrainNodeId node_id : terrain_generation_selection)
		{
			if(node_id >= terrain_tree.nodes.size())
			{
				continue;
			}
			PlanetTerrainNode& node = terrain_tree.nodes[node_id];
			if(!terrain_tree.isInRenderCoverage(node, anchor, current_depth,
				render_diameter, center_cutout_diameter))
			{
				continue;
			}
			const bool expected_surface_only = terrain_tree.isSurfaceOnly(node, planet_settings.radius);
			if(node.mesh_surface_only != expected_surface_only)
			{
				node.mesh_generated = false;
			}
			node.render_active = true;
			terrain_render_selection.push(node_id);
		}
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
				return false;
			}
		}
		terrain_coverage_stage++;
		return true;
	}
}

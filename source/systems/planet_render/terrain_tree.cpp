#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/data.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

#include <cmath>

namespace danikk_space_engine
{
	namespace
	{
		void snapTerrainRenderWindow(const PlanetTerrainTree& tree, double grid_step,
			glm::dvec3& minimum, glm::dvec3& maximum)
		{
			if(grid_step <= 0.0)
			{
				return;
			}
			for(uint8 axis = 0; axis < 3; ++axis)
			{
				const double grid_origin = -tree.initial_root_half_extent;
				const double minimum_grid = std::floor((minimum[axis] - grid_origin) / grid_step);
				const double maximum_grid = std::ceil((maximum[axis] - grid_origin) / grid_step);
				minimum[axis] = glm::max(grid_origin, grid_origin + minimum_grid * grid_step);
				maximum[axis] = glm::min(tree.initial_root_half_extent,
					grid_origin + maximum_grid * grid_step);
			}
		}

		bool areTerrainRenderWindowsEqual(const glm::dvec3& minimum_a,
			const glm::dvec3& maximum_a, const glm::dvec3& minimum_b,
			const glm::dvec3& maximum_b)
		{
			for(uint8 axis = 0; axis < 3; ++axis)
			{
				if(minimum_a[axis] != minimum_b[axis]
					|| maximum_a[axis] != maximum_b[axis])
				{
					return false;
				}
			}
			return true;
		}
	}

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
		const glm::dvec3& maximum) const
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
		double sphere_radius) const
	{
		const glm::dvec3 node_minimum = center - glm::dvec3(half_extent);
		const glm::dvec3 node_maximum = center + glm::dvec3(half_extent);
		const glm::dvec3 closest_point = glm::clamp(sphere_center, node_minimum, node_maximum);
		const glm::dvec3 delta = sphere_center - closest_point;
		return glm::dot(delta, delta) <= sphere_radius * sphere_radius;
	}

	bool PlanetTerrainNode::intersectsSurfaceBand(double planet_radius,
		double below_surface, double above_surface) const
	{
		const double radial_extent = half_extent * 1.7320508075688772;
		const double center_radius = glm::length(center);
		return center_radius + radial_extent >= planet_radius - below_surface
			&& glm::max(0.0, center_radius - radial_extent) <= planet_radius + above_surface;
	}

	bool PlanetTerrainNode::hasCurrentMesh(uint64 terrain_revision,
		PlanetMeshGenerator expected_generator, bool expected_surface_only) const
	{
		return mesh_revision == terrain_revision && mesh_generator == expected_generator
			&& mesh_surface_only == expected_surface_only && mesh_generated;
	}

	PlanetTerrainNodeId PlanetTerrainTree::createRoot()
	{
		if(root_id != invalid_node)
		{
			return root_id;
		}
		const PlanetTerrainNodeId root_id = danikk_framework::Octree<
			PlanetTerrainNode, PlanetTerrainNodeId>::createRoot(
				glm::dvec3(0.0), initial_root_half_extent);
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
		if(nodes.size() + 8 > maximum_node_count || !splitNode(parent_id))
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

	void PlanetRenderData::destroyTerrainTree(MeshGenerationTelemetry& telemetry,
		MeshDeletionReason reason)
	{
		DSE_WATCH();
		for(PlanetTerrainNode& node : terrain_tree.nodes)
		{
			if(node.mesh.mesh == nullptr)
			{
				continue;
			}
			destroyMeshRenderData(node.mesh);
			telemetry.recordMeshDeletion(reason);
		}
		terrain_tree.clear();
		terrain_generation_selection.clear();
		terrain_render_selection.clear();
		terrain_coverage_stage = 0;
	}

	void PlanetRenderData::applyTerrainChangesToTree(const PlanetData& planet,
		MeshGenerationTelemetry& telemetry)
	{
		DSE_WATCH();
		PlanetTerrainTree& tree = terrain_tree;
		if(tree.root_id == PlanetTerrainTree::invalid_node)
		{
			tree.createRoot();
		}

		if(terrain_tree_revision != planet.terrain_revision)
		{
			for(PlanetTerrainNode& node : tree.nodes)
			{
				node.generation_pending = false;
				node.pending_terrain_revision = 0;
				node.pending_node_generation_id = 0;
				bool dirty = pending_terrain_dirty_regions.empty();
				for(const PlanetTerrainDirtyRegion& region : pending_terrain_dirty_regions)
				{
					if(!node.intersectsSphere(region.center, region.radius))
					{
						continue;
					}
					dirty = true;
					break;
				}
				if(dirty)
				{
					node.mesh_revision = 0;
					node.mesh_generated = false;
					node.render_active = false;
					node.generation_id = tree.next_node_generation_id++;
					if(tree.next_node_generation_id == 0)
					{
						tree.next_node_generation_id++;
					}
				}
				else if(node.mesh_generated)
				{
					node.mesh_revision = planet.terrain_revision;
				}
			}
			pending_terrain_dirty_regions.clear();
			terrain_tree_revision = planet.terrain_revision;
		}

		if(tree.nodes.size() + 8192 <= PlanetTerrainTree::maximum_node_count)
		{
			return;
		}
		for(PlanetTerrainNode& node : tree.nodes)
		{
			if(node.mesh.mesh == nullptr)
			{
				continue;
			}
			destroyMeshRenderData(node.mesh);
			telemetry.recordMeshDeletion(MeshDeletionReason::tree_node_limit);
		}
		tree.clear();
		tree.createRoot();
	}

	void PlanetRenderData::updateTerrainStreaming(const PlanetData& planet,
		const glm::dvec3& camera_position, double height,
		const PlanetSettings& planet_settings, MeshGenerationTelemetry& telemetry)
	{
		DSE_WATCH();
		const bool terrain_revision_changed = terrain_tree_revision != planet.terrain_revision;
		const size_t previous_node_count = terrain_tree.nodes.size();
		const PlanetTerrainNodeId previous_root_id = terrain_tree.root_id;
		const uint8 previous_depth = terrain_streaming_active ? getCurrentTerrainDepth() : 0;
		applyTerrainChangesToTree(planet, telemetry);
		const bool tree_was_rebuilt = previous_root_id != terrain_tree.root_id
			|| terrain_tree.nodes.size() < previous_node_count;
		const uint8 requested_depth = getTerrainDepth(camera_position, height,
			streaming_detail_scale);
		const double node_width = (terrain_tree.initial_root_half_extent * 2.0)
			/ static_cast<double>(uint64(1) << requested_depth);
		glm::dvec3 requested_window_minimum;
		glm::dvec3 requested_window_maximum;
		terrain_tree.updateRenderWindow(camera_position, height, planet_settings,
			requested_window_minimum, requested_window_maximum);
		snapTerrainRenderWindow(terrain_tree, node_width,
			requested_window_minimum, requested_window_maximum);
		const bool render_window_changed = !areTerrainRenderWindowsEqual(
			requested_window_minimum, requested_window_maximum,
			render_window_minimum, render_window_maximum);
		const bool surface_mode_changed = terrain_streaming_active
			&& ((height < 0.0) != (streaming_height < 0.0));
		const bool target_depth_changed = terrain_streaming_active
			&& previous_depth != requested_depth;
		const bool selection_invalidated = !terrain_streaming_active || render_window_changed
			|| surface_mode_changed || target_depth_changed || terrain_revision_changed
			|| tree_was_rebuilt;
		streaming_camera_position = camera_position;
		streaming_height = height;
		terrain_streaming_active = true;

		if(selection_invalidated)
		{
			double detail_scale = 0.0;
			size_t target_node_count = 0;
			size_t detail_scale_adjustments = 0;
			terrain_tree.calculateStreamingDetailScale(camera_position, height,
				planet_settings, render_window_minimum, render_window_maximum, detail_scale,
				target_node_count, detail_scale_adjustments);
			streaming_detail_scale = detail_scale;
			const uint8 detail_depth = getCurrentTerrainDepth();
			const double detail_node_width = (terrain_tree.initial_root_half_extent * 2.0)
				/ static_cast<double>(uint64(1) << detail_depth);
			snapTerrainRenderWindow(terrain_tree, detail_node_width,
				render_window_minimum, render_window_maximum);
			if(render_window_changed || surface_mode_changed || target_depth_changed
				|| terrain_revision_changed || tree_was_rebuilt) terrain_coverage_stage = 0;
			updateTerrainGenerationSelection(planet_settings);
			updateTerrainRenderSelection(planet_settings);
		}

		while(advanceTerrainCoverageStage(planet_settings))
		{
			updateTerrainGenerationSelection(planet_settings);
			updateTerrainRenderSelection(planet_settings);
		}

		recordDiagnostics(telemetry, terrain_generation_selection.size(), 0,
			streaming_detail_scale);
	}
}

#include <cmath>

#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/data/data.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	PlanetRenderData::PlanetRenderData(const PlanetData& planet,
		const PlanetSettings& settings, uint64 runtime_generation_id)
		: planet_id(planet.id), runtime_generation_id(runtime_generation_id),
		  terrain_tree_revision(planet.terrain_revision), terrain_tree(settings)
	{
	}

	namespace
	{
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

	void PlanetRenderData::destroyTerrainTree(MeshGenerationTelemetry& telemetry,
		MeshDeletionReason reason)
	{
		DSE_WATCH();
		for(PlanetTerrainTree::Iterator iterator = terrain_tree.begin(); iterator != terrain_tree.end(); ++iterator)
		{
			PlanetTerrainNode& node = terrain_tree.nodes[*iterator];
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
			for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end(); ++iterator)
			{
				PlanetTerrainNode& node = tree.nodes[*iterator];
				node.generation_pending = false;
				node.pending_terrain_revision = 0;
				node.pending_node_generation_id = 0;
				bool dirty = pending_terrain_dirty_regions.empty();
				for(const PlanetTerrainDirtyRegion& region : pending_terrain_dirty_regions)
				{
					if(!node.intersectsSphere(region.center, region.radius,
						tree.getNodeHalfExtent(iterator.depth())))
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
		for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end(); ++iterator)
		{
			PlanetTerrainNode& node = tree.nodes[*iterator];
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
		const uint8 requested_depth = getTerrainDepth(height);
		glm::dvec3 requested_window_minimum;
		glm::dvec3 requested_window_maximum;
		terrain_tree.updateRenderWindow(camera_position, height, planet_settings,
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
			updateTerrainGenerationSelection(planet_settings);
			updateTerrainRenderSelection(planet_settings);
		}

		recordDiagnostics(telemetry, terrain_generation_selection.size(), 0,
			streaming_detail_scale);
	}
}

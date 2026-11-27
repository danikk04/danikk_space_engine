#include <danikk_engine/danikk_engine.h>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet_render/system/system.h>
#include <danikk_space_engine/systems/planet_render/system/internal.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	void PlanetRenderSystem::evictCachedMeshes(PlanetRenderData& render_data)
	{
		DSE_WATCH();
		constexpr uint32 mesh_cache_timeout_ms = 5000;
		constexpr uint8 terrain_render_diameter = 4;
		constexpr uint8 terrain_render_center_cutout_diameter = 2;
		const uint32 now = danikk_engine::getMsTimestamp();
		PlanetTerrainTree& tree = render_data.terrain_tree;
		uint64 cached_mesh_count = 0;
		uint64 active_mesh_count = 0;
		uint64 evicted_mesh_count = 0;
		for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end(); ++iterator)
		{
			PlanetTerrainNode& node = tree.nodes[*iterator];
			if(node.mesh.mesh == nullptr)
			{
				continue;
			}
			cached_mesh_count++;
			const uint8 current_depth = render_data.getCurrentTerrainDepth();
			const uint8 depth = static_cast<uint8>(iterator.depth());
			const double node_half_extent = tree.getNodeHalfExtent(depth);
			const glm::dvec3 node_center = iterator.center();
			const glm::dvec3 anchor = render_data.getTerrainCoverageAnchor();
			bool needed_for_current_coverage = depth <= current_depth
				&& tree.isInRenderCoverage(node, node_center, node_half_extent, anchor,
					current_depth, terrain_render_diameter, 0);
			if(!planet_render_internal::target_terrain_depth_only
				&& depth == current_depth + 1)
			{
				const double center_half_extent = terrain_render_center_cutout_diameter
					* node_half_extent * 2.0;
				needed_for_current_coverage = true;
				for(uint8 axis = 0; axis < 3; ++axis)
				{
					if(std::abs(node_center[axis] - anchor[axis]) > center_half_extent)
					{
						needed_for_current_coverage = false;
						break;
					}
				}
			}
			if(node.last_rendered_timestamp_ms == 0)
			{
				if(needed_for_current_coverage)
				{
					continue;
				}
				destroyMeshRenderData(node.mesh);
				world.getTelemetrySystem().mesh_generation_telemetry.recordMeshDeletion(
					MeshDeletionReason::cache_capacity);
				node.mesh_revision = 0;
				node.mesh_generated = false;
				cached_mesh_count--;
				evicted_mesh_count++;
				continue;
			}
			const uint32 time_since_render_ms = now - node.last_rendered_timestamp_ms;
			if(time_since_render_ms <= mesh_cache_timeout_ms)
			{
				active_mesh_count++;
				continue;
			}
			destroyMeshRenderData(node.mesh);
			world.getTelemetrySystem().mesh_generation_telemetry.recordMeshDeletion(
				MeshDeletionReason::cache_capacity);
			node.mesh_revision = 0;
			node.mesh_generated = false;
			cached_mesh_count--;
			evicted_mesh_count++;
		}
		world.getTelemetrySystem().mesh_generation_telemetry.recordPlanetMeshEviction(evicted_mesh_count);
		world.getTelemetrySystem().mesh_generation_telemetry.recordPlanetTerrainCache(
			cached_mesh_count, active_mesh_count, PlanetTerrainTree::maximum_node_count);
	}
}

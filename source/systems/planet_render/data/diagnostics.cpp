#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/data/data.h>
#include <danikk_space_engine/world.h>
#include <danikk_engine/danikk_engine.h>

namespace danikk_space_engine
{
	void PlanetRenderData::recordDiagnostics(MeshGenerationTelemetry& telemetry,
		size_t target_node_count, size_t detail_scale_adjustments, double detail_scale) const
	{
		DSE_WATCH();
		PlanetTerrainTreeTelemetry snapshot;
		constexpr uint32 mesh_cache_timeout_ms = 5000;
		const uint32 now = danikk_engine::getMsTimestamp();
		snapshot.nodes = terrain_tree.nodes.size();
		snapshot.target_nodes = target_node_count;
		snapshot.detail_scale_adjustments = detail_scale_adjustments;
		snapshot.detail_scale_total = detail_scale;
		for(PlanetTerrainTree::Iterator iterator = terrain_tree.begin(); iterator != terrain_tree.end(); ++iterator)
		{
			const PlanetTerrainNode& node = terrain_tree.nodes[*iterator];
			const double node_half_extent = terrain_tree.getNodeHalfExtent(iterator.depth());
			if(node.last_rendered_timestamp_ms != 0
				&& now - node.last_rendered_timestamp_ms <= mesh_cache_timeout_ms)
			{
				snapshot.active_nodes++;
				if(snapshot.finest_active_half_extent == 0.0
					|| node_half_extent < snapshot.finest_active_half_extent)
					snapshot.finest_active_half_extent = node_half_extent;
			}
		}
		for(PlanetTerrainTree::Iterator iterator = terrain_tree.begin(); iterator != terrain_tree.end(); ++iterator)
		{
			const PlanetTerrainNode& node = terrain_tree.nodes[*iterator];
			if(!node.generation_pending)
			{
				continue;
			}
			snapshot.generation_pending_nodes++;
			snapshot.queued_jobs++;
			const double node_width = terrain_tree.getNodeHalfExtent(iterator.depth()) * 2.0;
			if(node_width <= 128.0)
			{
				snapshot.fine_queued++;
			}
			if(snapshot.finest_job_width == 0.0
				|| node_width < snapshot.finest_job_width)
				snapshot.finest_job_width = node_width;
		}
		telemetry.recordPlanetTerrainTree(snapshot);
	}
}

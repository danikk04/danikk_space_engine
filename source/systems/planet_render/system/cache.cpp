#include <cmath>

#include <danikk_engine/danikk_engine.h>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet_render/data/data.h>
#include <danikk_space_engine/systems/planet_render/system/internal.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint32 mesh_cache_timeout_ms = 5000;
		constexpr uint8 terrain_generation_diameter = 4;
		constexpr uint8 terrain_render_center_cutout_diameter = 2;
	}

	size_t PlanetRenderData::processTerrainNodes(const PlanetData& planet,
		const PlanetSettings& planet_settings, MeshGenerationTelemetry& telemetry,
		bool expand_coverage)
	{
		DSE_WATCH();
		PlanetTerrainTree& tree = terrain_tree;
		if(expand_coverage && !tree.nodes.isOccupied(tree.root_index))
		{
			tree.createRoot();
		}

		const uint32 now = danikk_engine::getMsTimestamp();
		const bool terrain_changed = terrain_tree_revision != planet.terrain_revision;
		const uint8 current_depth = getCurrentTerrainDepth();
		const glm::dvec3 anchor = getTerrainCoverageAnchor();
		size_t target_node_count = 0;
		uint64 cached_mesh_count = 0;
		uint64 active_mesh_count = 0;
		uint64 evicted_mesh_count = 0;
		PlanetTerrainTreeTelemetry snapshot;

		if(tree.nodes.isOccupied(tree.root_index))
		{
			for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end();)
			{
				const PlanetTerrainNodeIndex node_index = *iterator;
				const uint8 depth = static_cast<uint8>(iterator.depth());
				PlanetTerrainNode& node = tree.nodes[node_index];
				const double node_half_extent = tree.getNodeHalfExtent(depth);
				const glm::dvec3 node_center = iterator.center();
				if(terrain_changed)
				{
					bool dirty = pending_terrain_dirty_regions.empty();
					for(const PlanetTerrainDirtyRegion& region : pending_terrain_dirty_regions)
					{
						if(node.intersectsSphere(node_center, region.center, region.radius, node_half_extent))
						{
							dirty = true;
							break;
						}
					}
					if(dirty)
					{
						node.mesh_revision = 0;
						node.mesh_generated = false;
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

				const bool in_render_region = expand_coverage
					&& depth <= current_depth
					&& node.isInTerrainRenderRegion(render_window_minimum, render_window_maximum,
						node_center, streaming_camera_position, streaming_height,
						planet_settings, node_half_extent);
				const bool generation_coverage = in_render_region
					&& tree.isInRenderCoverage(node, node_center, node_half_extent, anchor,
						current_depth, terrain_generation_diameter, 0);
				const bool intersects_generation_coverage = expand_coverage && in_render_region
					&& depth < current_depth
					&& tree.intersectsTerrainCoverage(node, node_center, node_half_extent,
						anchor, current_depth, terrain_generation_diameter);
				if(generation_coverage)
				{
					target_node_count++;
				}

				bool needed_for_current_coverage = generation_coverage || intersects_generation_coverage;
				if(expand_coverage && !planet_render_internal::target_terrain_depth_only
					&& depth == current_depth + 1
					&& node.isInTerrainRenderRegion(render_window_minimum, render_window_maximum,
						node_center, streaming_camera_position, streaming_height,
						planet_settings, node_half_extent))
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

				bool should_expand_node = false;
				if(intersects_generation_coverage)
				{
					should_expand_node = true;
				}
				else if(in_render_region && !planet_render_internal::target_terrain_depth_only
					&& depth == current_depth && depth < tree.maximum_depth)
				{
					const double center_half_extent = terrain_render_center_cutout_diameter * node_half_extent;
					const glm::dvec3 center_minimum = anchor - glm::dvec3(center_half_extent);
					const glm::dvec3 center_maximum = anchor + glm::dvec3(center_half_extent);
					if(node.intersectsBounds(node_center, center_minimum, center_maximum, node_half_extent))
					{
						should_expand_node = true;
					}
				}

				if(node.last_rendered_timestamp_ms != 0
					&& now - node.last_rendered_timestamp_ms <= mesh_cache_timeout_ms)
				{
					snapshot.active_nodes++;
					if(snapshot.finest_active_half_extent == 0.0
						|| node_half_extent < snapshot.finest_active_half_extent)
					{
						snapshot.finest_active_half_extent = node_half_extent;
					}
				}
				if(node.generation_job_pending)
				{
					snapshot.generation_pending_nodes++;
					snapshot.queued_jobs++;
					const double node_width = node_half_extent * 2.0;
					if(node_width <= 128.0)
					{
						snapshot.fine_queued++;
					}
					if(snapshot.finest_job_width == 0.0 || node_width < snapshot.finest_job_width)
					{
						snapshot.finest_job_width = node_width;
					}
				}

				if(node.mesh.mesh != nullptr)
				{
					cached_mesh_count++;
					const bool cache_expired = node.last_rendered_timestamp_ms == 0
						|| now - node.last_rendered_timestamp_ms > mesh_cache_timeout_ms;
					if(!needed_for_current_coverage && cache_expired)
					{
						destroyMeshRenderData(node.mesh);
						node.mesh_revision = 0;
						node.mesh_generated = false;
						telemetry.recordMeshDeletion(MeshDeletionReason::cache_capacity);
						cached_mesh_count--;
						evicted_mesh_count++;
					}
					else if(!cache_expired)
					{
						active_mesh_count++;
					}
				}

				if(node_index != tree.root_index && !node.hasChildren())
				{
					const bool cache_expired = node.last_rendered_timestamp_ms == 0
						|| now - node.last_rendered_timestamp_ms > mesh_cache_timeout_ms;
					if(!needed_for_current_coverage && !node.generation_job_pending
						&& node.mesh.mesh == nullptr && cache_expired)
					{
						const PlanetTerrainNodeIndex parent_index = iterator.parentIndex();
						const uint8 child_octant_index = iterator.childOctantIndex();
						if(tree.eraseLeaf(node_index, parent_index, child_octant_index))
						{
							iterator.skipNode();
							continue;
						}
					}
				}
				if(should_expand_node)
				{
					tree.ensureChildren(iterator);
				}
				++iterator;
			}
		}

		if(terrain_changed)
		{
			pending_terrain_dirty_regions.clear();
			terrain_tree_revision = planet.terrain_revision;
		}
		snapshot.nodes = tree.nodes.size();
		snapshot.target_nodes = target_node_count;
		telemetry.recordPlanetTerrainTree(snapshot);
		telemetry.recordPlanetMeshEviction(evicted_mesh_count);
		telemetry.recordPlanetTerrainCache(cached_mesh_count, active_mesh_count,
			PlanetTerrainTree::maximum_node_count);
		return target_node_count;
	}
}

#include <cmath>

#include <danikk_engine/danikk_engine.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet_render/system/internal.h>
#include <danikk_space_engine/systems/planet_render/system/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint32 mesh_cache_timeout_ms = 5000;
		constexpr uint8 terrain_generation_diameter = 4;
		constexpr uint8 terrain_render_center_cutout_diameter = 2;
	}

	void PlanetRenderSystem::synchronizeTerrainNodeRevision(PlanetRenderData& render_data,
		PlanetTerrainNode& node,
		const glm::dvec3& node_center, double node_half_extent, const PlanetData& planet,
		bool terrain_changed)
	{
		if(!terrain_changed)
		{
			return;
		}

		bool dirty = render_data.pending_terrain_dirty_regions.empty();
		for(const PlanetTerrainDirtyRegion& region : render_data.pending_terrain_dirty_regions)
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
			node.generation_id = render_data.terrain_tree.next_node_generation_id++;
			if(render_data.terrain_tree.next_node_generation_id == 0)
			{
				render_data.terrain_tree.next_node_generation_id++;
			}
		}
		else if(node.mesh_generated)
		{
			node.mesh_revision = planet.terrain_revision;
		}
	}

	PlanetRenderSystem::TerrainNodeCoverage PlanetRenderSystem::classifyTerrainNodeCoverage(
		PlanetRenderData& render_data, PlanetTerrainNode& node,
		const glm::dvec3& node_center, uint8 depth,
		double node_half_extent, const glm::dvec3& anchor, uint8 current_depth,
		const PlanetSettings& planet_settings, bool expand_coverage) const
	{
		TerrainNodeCoverage coverage;
		coverage.in_render_region = expand_coverage && depth <= current_depth
			&& node.isInTerrainRenderRegion(render_data.render_window_minimum,
				render_data.render_window_maximum, node_center, render_data.planet_camera_position,
				render_data.planet_camera_height,
				planet_settings, node_half_extent);
		coverage.generation_coverage = coverage.in_render_region
			&& render_data.terrain_tree.isInRenderCoverage(node, node_center, node_half_extent, anchor,
				current_depth, terrain_generation_diameter, 0);
		coverage.intersects_generation_coverage = expand_coverage && coverage.in_render_region
			&& depth < current_depth
			&& render_data.terrain_tree.intersectsTerrainCoverage(node, node_center, node_half_extent,
				anchor, current_depth, terrain_generation_diameter);
		coverage.needed_for_current_coverage = coverage.generation_coverage
			|| coverage.intersects_generation_coverage;
		if(expand_coverage && !planet_render_internal::target_terrain_depth_only
			&& depth == current_depth + 1
			&& node.isInTerrainRenderRegion(render_data.render_window_minimum,
				render_data.render_window_maximum, node_center, render_data.planet_camera_position,
				render_data.planet_camera_height,
				planet_settings, node_half_extent))
		{
			// Keep the whole child set of every parent that can overlap the render cutout.
			const double center_half_extent = terrain_render_center_cutout_diameter
				* node_half_extent * 2.0 + node_half_extent * 3.0;
			coverage.needed_for_current_coverage = true;
			for(uint8 axis = 0; axis < 3; ++axis)
			{
				if(std::abs(node_center[axis] - anchor[axis]) > center_half_extent)
				{
					coverage.needed_for_current_coverage = false;
					break;
				}
			}
		}

		if(coverage.intersects_generation_coverage)
		{
			coverage.should_expand_node = true;
		}
		else if(coverage.in_render_region && !planet_render_internal::target_terrain_depth_only
			&& depth == current_depth && depth < render_data.terrain_tree.maximum_depth)
		{
			const double center_half_extent = terrain_render_center_cutout_diameter * node_half_extent;
			const glm::dvec3 center_minimum = anchor - glm::dvec3(center_half_extent);
			const glm::dvec3 center_maximum = anchor + glm::dvec3(center_half_extent);
			coverage.should_expand_node = node.intersectsBounds(node_center, center_minimum,
				center_maximum, node_half_extent);
		}
		return coverage;
	}

	void PlanetRenderSystem::recordTerrainNodeDiagnostics(const PlanetTerrainNode& node,
		double node_half_extent, uint32 now, PlanetTerrainTreeTelemetry& snapshot) const
	{
		if(node.last_used_timestamp_ms != 0
			&& now - node.last_used_timestamp_ms <= mesh_cache_timeout_ms)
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
	}

	bool PlanetRenderSystem::isTerrainNodeCacheExpired(const PlanetTerrainNode& node, uint32 now) const
	{
		return node.last_used_timestamp_ms == 0
			|| now - node.last_used_timestamp_ms > mesh_cache_timeout_ms;
	}

	void PlanetRenderSystem::evictExpiredTerrainNodeMesh(PlanetTerrainNode& node,
		bool needed_for_current_coverage, uint32 now, MeshGenerationTelemetry& telemetry,
		uint64& cached_mesh_count, uint64& active_mesh_count, uint64& evicted_mesh_count)
	{
		if(node.mesh.mesh == nullptr)
		{
			return;
		}

		cached_mesh_count++;
		if(!needed_for_current_coverage && isTerrainNodeCacheExpired(node, now))
		{
			destroyMeshRenderData(node.mesh);
			node.mesh_revision = 0;
			node.mesh_generated = false;
			telemetry.recordMeshDeletion(MeshDeletionReason::cache_capacity);
			cached_mesh_count--;
			evicted_mesh_count++;
		}
		else if(!isTerrainNodeCacheExpired(node, now))
		{
			active_mesh_count++;
		}
	}

	bool PlanetRenderSystem::removeUnusedTerrainLeaf(PlanetRenderData& render_data,
		PlanetTerrainTree::Iterator& iterator,
		PlanetTerrainNodeIndex node_index, const PlanetTerrainNode& node,
		bool needed_for_current_coverage, uint32 now)
	{
		if(node_index == render_data.terrain_tree.root_index || node.hasChildren()
			|| needed_for_current_coverage || node.generation_job_pending
			|| node.mesh.mesh != nullptr || !isTerrainNodeCacheExpired(node, now))
		{
			return false;
		}

		const PlanetTerrainNodeIndex parent_index = iterator.parentIndex();
		const uint8 child_octant_index = iterator.childOctantIndex();
		if(!render_data.terrain_tree.eraseLeaf(node_index, parent_index, child_octant_index))
		{
			return false;
		}
		iterator.skipNode();
		return true;
	}

	size_t PlanetRenderSystem::processTerrainNodes(PlanetRenderData& render_data,
		const PlanetData& planet,
		const PlanetSettings& planet_settings, MeshGenerationTelemetry& telemetry,
		bool expand_coverage)
	{
		DSE_WATCH();
		PlanetTerrainTree& tree = render_data.terrain_tree;
		if(expand_coverage && !tree.nodes.isOccupied(tree.root_index))
		{
			tree.createRoot();
		}

		const uint32 now = danikk_engine::getMsTimestamp();
		const bool terrain_changed = render_data.terrain_tree_revision != planet.terrain_revision;
		const uint8 current_depth = render_data.target_depths.base;
		const glm::dvec3 anchor = getTerrainCoverageAnchor(render_data);
		constexpr size_t maximum_generation_depths = 8;
		constexpr size_t maximum_candidates_per_depth = 8;
		constexpr size_t maximum_depth_slots = 256;
		TerrainMeshGenerationCandidate level_candidates[maximum_generation_depths]
			[maximum_candidates_per_depth] = {};
		uint8 level_candidate_counts[maximum_generation_depths] = {};
		uint32 level_pending_job_counts[maximum_depth_slots] = {};
		const int32 minimum_generation_depth = render_data.target_depths.coarsest_generate;
		const int32 maximum_generation_depth = render_data.target_depths.finest_generate;
		const size_t generation_depth_count = static_cast<size_t>(
			maximum_generation_depth - minimum_generation_depth + 1);
		const glm::dvec3 camera_world_position = world.getCameraSystem().getWorldPosition();
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet.world_body_id);
		size_t target_node_count = 0;
		uint64 cached_mesh_count = 0;
		uint64 active_mesh_count = 0;
		uint64 evicted_mesh_count = 0;
		uint64 child_expansion_failures = 0;
		PlanetTerrainTreeTelemetry snapshot;
		static uint32 last_expansion_candidate_diagnostics_timestamp_ms = 0;
		static uint32 last_children_ensured_diagnostics_timestamp_ms = 0;

		if(tree.nodes.isOccupied(tree.root_index))
		{
			for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end();)
			{
				const PlanetTerrainNodeIndex node_index = *iterator;
				const uint8 depth = static_cast<uint8>(iterator.depth());
				PlanetTerrainNode& node = tree.nodes[node_index];
				const double node_half_extent = tree.getNodeHalfExtent(depth);
				const glm::dvec3 node_center = iterator.center();
				synchronizeTerrainNodeRevision(render_data, node, node_center, node_half_extent,
					planet, terrain_changed);
				TerrainNodeCoverage coverage = classifyTerrainNodeCoverage(render_data, node, node_center,
					depth, node_half_extent, anchor, current_depth, planet_settings, expand_coverage);
				const bool generation_eligible = expand_coverage
					&& depth >= minimum_generation_depth && depth <= maximum_generation_depth
					&& depth < maximum_depth_slots
					&& isTerrainNodeInGenerationCoverage(render_data, node, node_center, planet_settings);
				const bool retained_for_generation = generation_eligible
					&& !coverage.needed_for_current_coverage;
				coverage.needed_for_current_coverage = coverage.needed_for_current_coverage
					|| generation_eligible;
				if(retained_for_generation && planet_render_internal::enable_terrain_streaming_diagnostics)
				{
					static uint32 last_retained_node_diagnostics_timestamp_ms = 0;
					if(last_retained_node_diagnostics_timestamp_ms == 0
						|| now - last_retained_node_diagnostics_timestamp_ms >= 1000)
					{
						last_retained_node_diagnostics_timestamp_ms = now;
						danikk_framework::formatLogInfo(
							"Planet terrain node retained for generation: planet=% node=% depth=% previous_coverage=% mesh_generated=% pending=%",
							planet.id, node_index, depth, false, node.mesh_generated,
							node.generation_job_pending);
					}
				}
				if(coverage.generation_coverage)
				{
					target_node_count++;
				}
				if(planet_render_internal::enable_terrain_streaming_diagnostics
					&& depth >= current_depth - glm::min(current_depth, uint8(2))
					&& (coverage.intersects_generation_coverage || coverage.should_expand_node))
				{
					if(now - last_expansion_candidate_diagnostics_timestamp_ms >= 1000)
					{
						last_expansion_candidate_diagnostics_timestamp_ms = now;
						danikk_framework::formatLogInfo(
							"Planet terrain expansion candidate: planet=% node=% depth=% generation_coverage=% intersects_generation=% expand=% render_region=% children=%",
							planet.id, node_index, depth, coverage.generation_coverage,
							coverage.intersects_generation_coverage, coverage.should_expand_node,
							coverage.in_render_region, node.hasChildren());
					}
				}
				if(generation_eligible)
				{
					const bool mesh_current = node.hasCurrentMesh(planet.terrain_revision,
						settings.planet_mesh_generator);
					const bool job_current = node.generation_job_pending
						&& node.pending_terrain_revision == planet.terrain_revision
						&& node.pending_node_generation_id == node.generation_id
						&& node.pending_mesh_generator == settings.planet_mesh_generator;
					if(!mesh_current && node.generation_job_pending)
					{
						if(job_current)
						{
							level_pending_job_counts[depth]++;
						}
					}
					else if(!mesh_current)
					{
						const glm::dvec3 node_world_position = body.position + body.rotation * node_center;
						const double center_distance = glm::length(node_world_position - camera_world_position);
						const double distance_to_node = glm::max(0.0,
							center_distance - node_half_extent * 1.7320508075688772);
						const size_t level_index = static_cast<size_t>(depth - minimum_generation_depth);
						if(level_index < generation_depth_count)
						{
							TerrainMeshGenerationCandidate candidate;
							candidate.planet_id = planet.id;
							candidate.node_index = node_index;
							candidate.runtime_generation_id = render_data.runtime_generation_id;
							candidate.node_generation_id = node.generation_id;
							candidate.node_center = node_center;
							candidate.distance_squared = distance_to_node * distance_to_node;
							candidate.depth = depth;
							candidate.pending_jobs_at_depth = 1;
							if(depth > render_data.target_depths.coarsest_render
								&& depth <= render_data.target_depths.finest_render)
							{
								const double cutout_half_extent = node_half_extent
									* terrain_render_center_cutout_diameter * 2.0;
								const glm::dvec3 cutout_minimum = anchor
									- glm::dvec3(cutout_half_extent);
								const glm::dvec3 cutout_maximum = anchor
									+ glm::dvec3(cutout_half_extent);
								if(node.intersectsBounds(node_center, cutout_minimum,
									cutout_maximum, node_half_extent))
								{
									candidate.pending_jobs_at_depth = 0;
								}
							}
							uint8 insertion_index = 0;
							while(insertion_index < level_candidate_counts[level_index]
								&& !isTerrainMeshGenerationCandidateHigherPriority(candidate,
									level_candidates[level_index][insertion_index]))
							{
								insertion_index++;
							}
							if(level_candidate_counts[level_index] < maximum_candidates_per_depth
								|| insertion_index < maximum_candidates_per_depth)
							{
								if(level_candidate_counts[level_index] < maximum_candidates_per_depth)
								{
									level_candidate_counts[level_index]++;
								}
								for(uint8 index = level_candidate_counts[level_index] - 1;
									index > insertion_index; --index)
								{
									level_candidates[level_index][index] =
										level_candidates[level_index][index - 1];
								}
								level_candidates[level_index][insertion_index] = candidate;
							}
						}
					}
				}
				recordTerrainNodeDiagnostics(node, node_half_extent, now, snapshot);
				evictExpiredTerrainNodeMesh(node, coverage.needed_for_current_coverage, now,
					telemetry, cached_mesh_count, active_mesh_count, evicted_mesh_count);
				const uint32 last_used_timestamp_ms = node.last_used_timestamp_ms;
				if(removeUnusedTerrainLeaf(render_data, iterator, node_index, node,
					coverage.needed_for_current_coverage, now))
				{
					if(planet_render_internal::enable_terrain_streaming_diagnostics)
					{
						danikk_framework::formatLogInfo(
							"Planet terrain leaf removed: planet=% node=% depth=% generation_eligible=% last_used_ms=%",
							planet.id, node_index, depth, generation_eligible,
							last_used_timestamp_ms);
					}
					continue;
				}
				if(coverage.should_expand_node)
				{
					const bool children_ready = tree.ensureChildren(iterator);
					if(!children_ready)
					{
						child_expansion_failures++;
					}
					if(planet_render_internal::enable_terrain_streaming_diagnostics
						&& (last_children_ensured_diagnostics_timestamp_ms == 0
							|| now - last_children_ensured_diagnostics_timestamp_ms >= 1000))
					{
						last_children_ensured_diagnostics_timestamp_ms = now;
						danikk_framework::formatLogInfo(
							"Planet terrain children ensured: planet=% node=% depth=% success=% children=% nodes=%",
							planet.id, node_index, depth, children_ready,
							node.hasChildren(), tree.nodes.size());
					}
				}
				++iterator;
			}
		}
		if(expand_coverage)
		{
			for(size_t level_index = 0; level_index < generation_depth_count; ++level_index)
			{
				for(uint8 candidate_index = 0; candidate_index < level_candidate_counts[level_index];
					++candidate_index)
				{
					TerrainMeshGenerationCandidate& candidate =
						level_candidates[level_index][candidate_index];
					candidate.pending_jobs_at_depth = level_pending_job_counts[candidate.depth]
						+ candidate_index + (candidate.pending_jobs_at_depth == 0 ? 0 : 1000000);
					addTerrainMeshGenerationCandidate(candidate);
				}
			}
			static uint32 last_candidate_diagnostics_timestamp_ms = 0;
			if(planet_render_internal::enable_terrain_streaming_diagnostics
				&& (last_candidate_diagnostics_timestamp_ms == 0
					|| now - last_candidate_diagnostics_timestamp_ms >= 1000))
			{
				last_candidate_diagnostics_timestamp_ms = now;
				for(uint8 candidate_index = 0;
					candidate_index < terrain_mesh_generation_candidate_count; ++candidate_index)
				{
					const TerrainMeshGenerationCandidate& candidate =
						terrain_mesh_generation_candidates[candidate_index];
					danikk_framework::formatLogInfo(
						"Planet terrain candidate: planet=% rank=% node=% depth=% blocker_priority=% distance_squared=% generation_id=%",
						candidate.planet_id, candidate_index, candidate.node_index, candidate.depth,
						candidate.pending_jobs_at_depth, candidate.distance_squared,
						candidate.node_generation_id);
				}
			}
		}

		if(terrain_changed)
		{
			render_data.pending_terrain_dirty_regions.clear();
			render_data.terrain_tree_revision = planet.terrain_revision;
		}
		snapshot.nodes = tree.nodes.size();
		snapshot.target_nodes = target_node_count;
		telemetry.recordPlanetTerrainTree(snapshot);
		telemetry.recordPlanetMeshEviction(evicted_mesh_count);
		telemetry.recordPlanetTerrainCache(cached_mesh_count, active_mesh_count,
			PlanetTerrainTree::maximum_node_count);
		static uint32 last_diagnostics_timestamp_ms = 0;
		if(planet_render_internal::enable_terrain_streaming_diagnostics
			&& (last_diagnostics_timestamp_ms == 0
				|| now - last_diagnostics_timestamp_ms >= 1000))
		{
			last_diagnostics_timestamp_ms = now;
			if(terrain_mesh_generation_candidate_count > 0)
			{
				danikk_framework::formatLogInfo(
					"Planet terrain stream: planet=% height=% m target_depth=% render=%-% generate=%-% nodes=%/% targets=% pending=% candidates=% first_candidate_depth=% expand_failures=%",
					planet.id, render_data.planet_camera_height, current_depth,
					render_data.target_depths.coarsest_render, render_data.target_depths.finest_render,
					render_data.target_depths.coarsest_generate,
					render_data.target_depths.finest_generate, tree.nodes.size(),
					PlanetTerrainTree::maximum_node_count, target_node_count,
					snapshot.generation_pending_nodes, terrain_mesh_generation_candidate_count,
					terrain_mesh_generation_candidates[0].depth, child_expansion_failures);
			}
			else
			{
				danikk_framework::formatLogInfo(
					"Planet terrain stream: planet=% height=% m target_depth=% render=%-% generate=%-% nodes=%/% targets=% pending=% candidates=0 first_candidate_depth=none expand_failures=%",
					planet.id, render_data.planet_camera_height, current_depth,
					render_data.target_depths.coarsest_render, render_data.target_depths.finest_render,
					render_data.target_depths.coarsest_generate,
					render_data.target_depths.finest_generate, tree.nodes.size(),
					PlanetTerrainTree::maximum_node_count, target_node_count,
					snapshot.generation_pending_nodes, child_expansion_failures);
			}
		}
		return target_node_count;
	}
}

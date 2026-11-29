#include <danikk_engine/danikk_engine.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/internal.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint32 mesh_cache_timeout_ms = 5000;
	}

	void MeshOctreePlanetRenderSystem::synchronizeTerrainNodeRevision(PlanetRenderData& render_data,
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

	bool MeshOctreePlanetRenderSystem::isTerrainNodeCacheExpired(const PlanetTerrainNode& node, uint32 now) const
	{
		return node.last_used_timestamp_ms == 0
			|| now - node.last_used_timestamp_ms > mesh_cache_timeout_ms;
	}

	void MeshOctreePlanetRenderSystem::evictExpiredTerrainNodeMesh(PlanetTerrainNode& node,
		bool needed_for_current_coverage, uint32 now)
	{
		if(node.mesh.mesh == nullptr)
		{
			return;
		}

		if(!needed_for_current_coverage && isTerrainNodeCacheExpired(node, now))
		{
			destroyTerrainNodeMeshes(node);
			node.mesh_revision = 0;
			node.mesh_generated = false;
		}
	}

	bool MeshOctreePlanetRenderSystem::removeUnusedTerrainLeaf(PlanetRenderData& render_data,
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

	void MeshOctreePlanetRenderSystem::cacheCheck(PlanetRenderData& render_data,
		const PlanetData& planet, const PlanetSettings& planet_settings,
		PlanetTerrainTree::Iterator iterator)
	{
		PlanetTerrainTree& tree = render_data.terrain_tree;
		const PlanetTerrainNodeIndex subtree_root_index = *iterator;
		const uint32 subtree_root_depth = iterator.depth();
		const uint32 now = danikk_engine::getMsTimestamp();
		const bool terrain_changed = render_data.terrain_tree_revision != planet.terrain_revision;
		while(iterator != tree.end())
		{
			if(*iterator != subtree_root_index && iterator.depth() <= subtree_root_depth)
			{
				break;
			}
			const PlanetTerrainNodeIndex node_index = *iterator;
			const uint8 depth = static_cast<uint8>(iterator.depth());
			PlanetTerrainNode& node = tree.nodes[node_index];
			const double node_half_extent = tree.getNodeHalfExtent(depth);
			const glm::dvec3 node_center = iterator.center();
			synchronizeTerrainNodeRevision(render_data, node, node_center, node_half_extent,
				planet, terrain_changed);
			const bool in_render_region = node.isInTerrainRenderRegion(
				render_data.render_window_minimum, render_data.render_window_maximum,
				node_center, render_data.planet_camera_position,
				render_data.planet_camera_height, planet_settings, node_half_extent);
			evictExpiredTerrainNodeMesh(node, in_render_region, now);
			const uint32 last_used_timestamp_ms = node.last_used_timestamp_ms;
			if(removeUnusedTerrainLeaf(render_data, iterator, node_index, node,
				in_render_region, now))
			{
				if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
				{
					static uint32 last_leaf_removal_diagnostics_timestamp_ms = 0;
					if(last_leaf_removal_diagnostics_timestamp_ms == 0
						|| now - last_leaf_removal_diagnostics_timestamp_ms >= 1000)
					{
						last_leaf_removal_diagnostics_timestamp_ms = now;
						danikk_framework::formatLogInfo(
							"Planet terrain leaf removed: planet=% node=% depth=% generation_eligible=% last_used_ms=%",
							planet.id, node_index, depth, false, last_used_timestamp_ms);
					}
				}
				continue;
			}
			++iterator;
		}
	}

	bool MeshOctreePlanetRenderSystem::processTerrainNodeCoverage(PlanetRenderData& render_data,
		const PlanetData& planet, const PlanetSettings& planet_settings,
		PlanetTerrainTree::Iterator& iterator,
		TerrainRenderArea render_area, bool terrain_changed, uint32 now,
		int32 minimum_generation_depth, int32 maximum_generation_depth,
		size_t generation_depth_count, TerrainMeshGenerationCandidate* level_candidates,
		uint8* level_candidate_counts, uint32* level_pending_job_counts,
		size_t& target_node_count)
	{
		PlanetTerrainTree& tree = render_data.terrain_tree;
		const PlanetTerrainNodeIndex node_index = *iterator;
		const uint8 depth = static_cast<uint8>(iterator.depth());
		PlanetTerrainNode& node = tree.nodes[node_index];
		const double node_half_extent = tree.getNodeHalfExtent(depth);
		const glm::dvec3 node_center = iterator.center();
		synchronizeTerrainNodeRevision(render_data, node, node_center, node_half_extent,
			planet, terrain_changed);
		const bool in_render_region = node.isInTerrainRenderRegion(
			render_data.render_window_minimum, render_data.render_window_maximum,
			node_center, render_data.planet_camera_position,
			render_data.planet_camera_height, planet_settings, node_half_extent);
		const bool terminal_render_depth = depth == render_data.target_depths.finest_render;
		const bool prefetch_parent = render_area == TerrainRenderArea::inside_inner_aabb
			&& depth < render_data.target_depths.finest_render
			&& (depth + 1 == render_data.target_depths.finest_render
				|| (settings.planet_mesh_generator == PlanetMeshGenerator::transvoxel && depth >= render_data.target_depths.coarsest_render));
		const bool generation_eligible =
			(render_area == TerrainRenderArea::between_aabbs || render_area == TerrainRenderArea::generation_only
				|| prefetch_parent
				|| ((terminal_render_depth || depth == maximum_generation_depth)
					&& render_area == TerrainRenderArea::inside_inner_aabb))
			&& depth >= minimum_generation_depth && depth <= maximum_generation_depth
			&& depth < 256;
		const bool intersects_generation_coverage = render_area != TerrainRenderArea::outside_generation_aabb
			&& depth < maximum_generation_depth;
		const bool needed_for_current_coverage = in_render_region
			|| render_area != TerrainRenderArea::outside_generation_aabb;
		if(generation_eligible)
		{
			target_node_count++;
		}
		static uint32 last_expansion_candidate_diagnostics_timestamp_ms = 0;
		if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics
			&& (intersects_generation_coverage
				|| render_area == TerrainRenderArea::inside_inner_aabb))
		{
			if(now - last_expansion_candidate_diagnostics_timestamp_ms >= 1000)
			{
				last_expansion_candidate_diagnostics_timestamp_ms = now;
				danikk_framework::formatLogInfo(
					"Planet terrain expansion candidate: planet=% node=% depth=% generation_coverage=% intersects_generation=% expand=% render_region=% children=%",
					planet.id, node_index, depth, generation_eligible,
					intersects_generation_coverage,
					render_area == TerrainRenderArea::inside_inner_aabb,
					in_render_region, node.hasChildren());
			}
		}
		if(generation_eligible)
		{
			bool child_meshes_ready = true;
			if(render_area != TerrainRenderArea::generation_only && !terminal_render_depth && depth < maximum_generation_depth && node.hasChildren())
			{
				for(uint8 child_index = 0; child_index < 8; ++child_index)
				{
					PlanetTerrainTree::Iterator child_iterator = iterator;
					if(!child_iterator.descendToChild(child_index))
					{
						continue;
					}
					const PlanetTerrainNode& child = tree.nodes[*child_iterator];
					const TerrainRenderArea child_area = checkNodeArea(render_data, child_iterator.center(), child.depth);
					const bool child_is_terminal = child.depth == render_data.target_depths.finest_render || child.depth == maximum_generation_depth;
					if(child_area == TerrainRenderArea::outside_generation_aabb || child_area == TerrainRenderArea::generation_only
						|| (child_area == TerrainRenderArea::inside_inner_aabb && !child_is_terminal))
					{
						continue;
					}
					if(!child.hasCurrentMesh(planet.terrain_revision,
						settings.planet_mesh_generator))
					{
						child_meshes_ready = false;
						break;
					}
				}
			}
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
			else if(!mesh_current && child_meshes_ready)
			{
				const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet.world_body_id);
				const glm::dvec3 node_world_position = body.position + body.rotation * node_center;
				const glm::dvec3 camera_world_position = world.getCameraSystem().getWorldPosition();
				const double center_distance = glm::length(node_world_position - camera_world_position);
				const double distance_to_node = glm::max(0.0,
					center_distance - node_half_extent * 1.7320508075688772);
				const size_t level_index = static_cast<size_t>(depth - minimum_generation_depth);
				if(level_index < generation_depth_count)
				{
					constexpr uint8 maximum_candidates_per_depth = 8;
					TerrainMeshGenerationCandidate candidate;
					candidate.planet_id = planet.id;
					candidate.node_index = node_index;
					candidate.runtime_generation_id = render_data.runtime_generation_id;
					candidate.node_generation_id = node.generation_id;
					candidate.node_center = node_center;
					candidate.distance_squared = distance_to_node * distance_to_node;
					candidate.depth = depth;
					const bool prefetch = render_area == TerrainRenderArea::generation_only
						|| depth < render_data.target_depths.coarsest_render || depth > render_data.target_depths.finest_render;
					constexpr uint32 prefetch_offset = mesh_octree_planet_render_internal::terrain_generation_prefetch_priority_offset;
					candidate.pending_jobs_at_depth = prefetch_parent ? prefetch_offset : (prefetch ? 2 * prefetch_offset : 0);
					const size_t candidate_offset = level_index * maximum_candidates_per_depth;
					uint8 insertion_index = 0;
					while(insertion_index < level_candidate_counts[level_index]
						&& !isTerrainMeshGenerationCandidateHigherPriority(candidate,
							level_candidates[candidate_offset + insertion_index]))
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
							level_candidates[candidate_offset + index] =
								level_candidates[candidate_offset + index - 1];
						}
						level_candidates[candidate_offset + insertion_index] = candidate;
					}
				}
		}
			}
		evictExpiredTerrainNodeMesh(node, needed_for_current_coverage, now);
		const uint32 last_used_timestamp_ms = node.last_used_timestamp_ms;
		if(removeUnusedTerrainLeaf(render_data, iterator, node_index, node,
			needed_for_current_coverage, now))
		{
			if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
			{
				static uint32 last_leaf_removal_diagnostics_timestamp_ms = 0;
				if(last_leaf_removal_diagnostics_timestamp_ms == 0
					|| now - last_leaf_removal_diagnostics_timestamp_ms >= 1000)
				{
					last_leaf_removal_diagnostics_timestamp_ms = now;
					danikk_framework::formatLogInfo(
						"Planet terrain leaf removed: planet=% node=% depth=% generation_eligible=% last_used_ms=%",
						planet.id, node_index, depth, generation_eligible, last_used_timestamp_ms);
				}
			}
			return true;
		}
		return false;
	}

	void MeshOctreePlanetRenderSystem::processTerrainNodeOutsideArea(PlanetRenderData& render_data,
		const PlanetData& planet, const PlanetSettings& planet_settings,
		PlanetTerrainTree::Iterator iterator, bool cache_sweep_due)
	{
		if(cache_sweep_due)
		{
			cacheCheck(render_data, planet, planet_settings, iterator);
		}
	}

	void MeshOctreePlanetRenderSystem::processTerrainNodeBetweenAreas(PlanetRenderData& render_data,
		const PlanetData& planet, const PlanetSettings& planet_settings,
		PlanetTerrainTree::Iterator iterator,
		bool terrain_changed, bool cache_sweep_due, uint32 now,
		int32 minimum_generation_depth, int32 maximum_generation_depth,
		uint8 maximum_detail_depth, size_t generation_depth_count,
		TerrainMeshGenerationCandidate* level_candidates, uint8* level_candidate_counts,
		uint32* level_pending_job_counts, uint32* aabb_target_counts_by_depth,
		size_t& target_node_count, uint64& child_expansion_failures)
	{
		processTerrainNodeCoverage(render_data, planet, planet_settings, iterator,
			TerrainRenderArea::between_aabbs, terrain_changed, now, minimum_generation_depth,
			maximum_generation_depth, generation_depth_count, level_candidates,
			level_candidate_counts, level_pending_job_counts, target_node_count);
		const uint32 depth = iterator.depth();
		const PlanetTerrainNode& node = render_data.terrain_tree.nodes[*iterator];
		const bool mesh_current = node.hasCurrentMesh(planet.terrain_revision, settings.planet_mesh_generator);
		const bool current_mesh_available = mesh_current && node.mesh.mesh != nullptr && node.mesh.material_ranges.size() > 0;
		const bool can_stop_at_node = depth >= render_data.target_depths.coarsest_render && (current_mesh_available || !node.hasChildren());
		if(static_cast<int32>(depth) >= maximum_generation_depth)
		{
			return;
		}
		if(can_stop_at_node)
		{
			// A child can overlap its generation AABB only if the parent overlaps this smaller window.
			const double node_width = render_data.terrain_tree.getNodeHalfExtent(depth) * 2.0;
			const glm::dvec3 to_node = glm::abs(iterator.center() - render_data.camera_terrain_position);
			if(!mesh_current || glm::any(glm::greaterThan(to_node, glm::dvec3(node_width * 2.0))))
			{
				return;
			}
		}
		PlanetTerrainTree& tree = render_data.terrain_tree;
		if(!tree.ensureChildren(iterator))
		{
			child_expansion_failures++;
			return;
		}
		for(uint8 child_index = 0; child_index < 8; ++child_index)
		{
			PlanetTerrainTree::Iterator child_iterator = iterator;
			if(child_iterator.descendToChild(child_index))
			{
				if(can_stop_at_node && checkNodeArea(render_data, child_iterator.center(), child_iterator.depth()) != TerrainRenderArea::generation_only)
				{
					continue;
				}
				processTerrainNode(render_data, planet, planet_settings, child_iterator,
					terrain_changed, cache_sweep_due, now, minimum_generation_depth,
					maximum_generation_depth, maximum_detail_depth, generation_depth_count,
					level_candidates, level_candidate_counts, level_pending_job_counts,
					aabb_target_counts_by_depth, target_node_count, child_expansion_failures);
			}
		}
	}

	void MeshOctreePlanetRenderSystem::processTerrainNodeInsideArea(PlanetRenderData& render_data,
		const PlanetData& planet, const PlanetSettings& planet_settings,
		PlanetTerrainTree::Iterator iterator,
		bool terrain_changed, bool cache_sweep_due, uint32 now,
		int32 minimum_generation_depth, int32 maximum_generation_depth,
		uint8 maximum_detail_depth, size_t generation_depth_count,
		TerrainMeshGenerationCandidate* level_candidates, uint8* level_candidate_counts,
		uint32* level_pending_job_counts, uint32* aabb_target_counts_by_depth,
		size_t& target_node_count, uint64& child_expansion_failures)
	{
		if(processTerrainNodeCoverage(render_data, planet, planet_settings, iterator,
			TerrainRenderArea::inside_inner_aabb, terrain_changed, now,
			minimum_generation_depth, maximum_generation_depth, generation_depth_count,
			level_candidates, level_candidate_counts, level_pending_job_counts,
			target_node_count))
		{
			return;
		}
		const uint32 depth = iterator.depth();
		if(depth >= maximum_detail_depth)
		{
			return;
		}
		PlanetTerrainTree& tree = render_data.terrain_tree;
		const PlanetTerrainNodeIndex node_index = *iterator;
		const bool children_ready = tree.ensureChildren(iterator);
		if(!children_ready)
		{
			child_expansion_failures++;
		}
		static uint32 last_children_ensured_diagnostics_timestamp_ms = 0;
		if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics
			&& (last_children_ensured_diagnostics_timestamp_ms == 0
				|| now - last_children_ensured_diagnostics_timestamp_ms >= 1000))
		{
			last_children_ensured_diagnostics_timestamp_ms = now;
			danikk_framework::formatLogInfo(
				"Planet terrain children ensured: planet=% node=% depth=% success=% children=% nodes=%",
				planet.id, node_index, depth, children_ready, tree.nodes[node_index].hasChildren(), tree.nodes.size());
		}
		if(!children_ready)
		{
			return;
		}
		for(uint8 child_index = 0; child_index < 8; ++child_index)
		{
			PlanetTerrainTree::Iterator child_iterator = iterator;
			if(child_iterator.descendToChild(child_index))
			{
				processTerrainNode(render_data, planet, planet_settings, child_iterator,
					terrain_changed, cache_sweep_due, now, minimum_generation_depth,
					maximum_generation_depth, maximum_detail_depth, generation_depth_count,
					level_candidates, level_candidate_counts, level_pending_job_counts,
					aabb_target_counts_by_depth, target_node_count, child_expansion_failures);
			}
		}
	}

	void MeshOctreePlanetRenderSystem::processTerrainNode(PlanetRenderData& render_data,
		const PlanetData& planet, const PlanetSettings& planet_settings,
		PlanetTerrainTree::Iterator iterator,
		bool terrain_changed, bool cache_sweep_due, uint32 now,
		int32 minimum_generation_depth, int32 maximum_generation_depth,
		uint8 maximum_detail_depth, size_t generation_depth_count,
		TerrainMeshGenerationCandidate* level_candidates, uint8* level_candidate_counts,
		uint32* level_pending_job_counts, uint32* aabb_target_counts_by_depth,
		size_t& target_node_count, uint64& child_expansion_failures)
	{
		const uint32 depth = iterator.depth();
		const TerrainRenderArea render_area = checkNodeArea(render_data, iterator.center(), depth);
		if(render_area != TerrainRenderArea::outside_generation_aabb && depth < 256)
		{
			aabb_target_counts_by_depth[depth]++;
		}
		switch(render_area)
		{
		case TerrainRenderArea::outside_generation_aabb:
			processTerrainNodeOutsideArea(render_data, planet, planet_settings,
				iterator, cache_sweep_due);
			return;
		case TerrainRenderArea::generation_only:
			processTerrainNodeCoverage(render_data, planet, planet_settings, iterator, render_area,
				terrain_changed, now, minimum_generation_depth, maximum_generation_depth,
				generation_depth_count, level_candidates, level_candidate_counts,
				level_pending_job_counts, target_node_count);
			return;
		case TerrainRenderArea::between_aabbs:
			processTerrainNodeBetweenAreas(render_data, planet, planet_settings,
				iterator, terrain_changed, cache_sweep_due, now, minimum_generation_depth,
				maximum_generation_depth, maximum_detail_depth, generation_depth_count,
				level_candidates, level_candidate_counts, level_pending_job_counts,
				aabb_target_counts_by_depth, target_node_count, child_expansion_failures);
			return;
		case TerrainRenderArea::inside_inner_aabb:
			processTerrainNodeInsideArea(render_data, planet, planet_settings,
				iterator, terrain_changed, cache_sweep_due, now, minimum_generation_depth,
				maximum_generation_depth, maximum_detail_depth, generation_depth_count,
				level_candidates, level_candidate_counts, level_pending_job_counts,
				aabb_target_counts_by_depth, target_node_count, child_expansion_failures);
			return;
		}
	}

	size_t MeshOctreePlanetRenderSystem::processTerrainNodes(PlanetRenderData& render_data,
		const PlanetData& planet,
		const PlanetSettings& planet_settings, bool expand_coverage)
	{
		PlanetTerrainTree& tree = render_data.terrain_tree;
		if(expand_coverage && !tree.nodes.isOccupied(tree.root_index))
		{
			tree.createRoot();
		}

		const uint32 now = danikk_engine::getMsTimestamp();
		const bool terrain_changed = render_data.terrain_tree_revision != planet.terrain_revision;
		const bool cache_sweep_due = !expand_coverage || terrain_changed
			|| now / 1000 % 5 == planet.id % 5;
		const uint8 current_depth = render_data.target_depths.base;
		constexpr size_t maximum_generation_depths = 9;
		constexpr size_t maximum_candidates_per_depth = 8;
		constexpr size_t maximum_depth_slots = 256;
		TerrainMeshGenerationCandidate level_candidates[
			maximum_generation_depths * maximum_candidates_per_depth] = {};
		uint8 level_candidate_counts[maximum_generation_depths] = {};
		uint32 level_pending_job_counts[maximum_depth_slots] = {};
		uint32 aabb_target_counts_by_depth[maximum_depth_slots] = {};
		const int32 minimum_generation_depth = render_data.target_depths.coarsest_generate;
		const int32 maximum_generation_depth = render_data.target_depths.finest_generate;
		const uint8 maximum_detail_depth = glm::max(render_data.target_depths.finest_render,
			render_data.target_depths.finest_generate);
		const size_t generation_depth_count = static_cast<size_t>(
			maximum_generation_depth - minimum_generation_depth + 1);
		size_t target_node_count = 0;
		uint64 child_expansion_failures = 0;
		if(tree.nodes.isOccupied(tree.root_index))
		{
			if(expand_coverage)
			{
				processTerrainNode(render_data, planet, planet_settings, tree.begin(),
					terrain_changed, cache_sweep_due, now, minimum_generation_depth,
					maximum_generation_depth, maximum_detail_depth, generation_depth_count,
					level_candidates, level_candidate_counts, level_pending_job_counts,
					aabb_target_counts_by_depth, target_node_count, child_expansion_failures);
			}
			else
			{
				cacheCheck(render_data, planet, planet_settings, tree.begin());
			}
		}
		if(expand_coverage)
		{
			for(size_t level_index = 0; level_index < generation_depth_count; ++level_index)
			{
				for(uint8 candidate_index = 0; candidate_index < level_candidate_counts[level_index];
					++candidate_index)
				{
					TerrainMeshGenerationCandidate& candidate = level_candidates[
						level_index * maximum_candidates_per_depth + candidate_index];
					candidate.pending_jobs_at_depth += level_pending_job_counts[candidate.depth] + candidate_index;
					addTerrainMeshGenerationCandidate(candidate);
				}
			}
			static uint32 last_candidate_diagnostics_timestamp_ms = 0;
			if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics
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
		static uint32 last_diagnostics_timestamp_ms = 0;
		if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics
			&& (last_diagnostics_timestamp_ms == 0
				|| now - last_diagnostics_timestamp_ms >= 1000))
		{
			last_diagnostics_timestamp_ms = now;
			if(terrain_mesh_generation_candidate_count > 0)
			{
				danikk_framework::formatLogInfo(
				"Planet terrain stream: planet=% height=% m target_depth=% render=%-% generate=%-% nodes=%/% targets=% candidates=% first_candidate_depth=% expand_failures=% aabb_targets=%/%/%/%/%/% early_targets=%/%/%/%/%",
					planet.id, render_data.planet_camera_height, current_depth,
					render_data.target_depths.coarsest_render, render_data.target_depths.finest_render,
					render_data.target_depths.coarsest_generate,
					render_data.target_depths.finest_generate, tree.nodes.size(),
					PlanetTerrainTree::maximum_node_count, target_node_count,
					terrain_mesh_generation_candidate_count,
					terrain_mesh_generation_candidates[0].depth, child_expansion_failures,
					aabb_target_counts_by_depth[minimum_generation_depth],
					aabb_target_counts_by_depth[minimum_generation_depth + 1],
					aabb_target_counts_by_depth[minimum_generation_depth + 2],
					aabb_target_counts_by_depth[minimum_generation_depth + 3],
					aabb_target_counts_by_depth[minimum_generation_depth + 4],
					aabb_target_counts_by_depth[minimum_generation_depth + 5],
					aabb_target_counts_by_depth[0], aabb_target_counts_by_depth[1],
					aabb_target_counts_by_depth[2],
					aabb_target_counts_by_depth[render_data.target_depths.coarsest_render],
					aabb_target_counts_by_depth[render_data.target_depths.base]);
			}
			else
			{
				danikk_framework::formatLogInfo(
				"Planet terrain stream: planet=% height=% m target_depth=% render=%-% generate=%-% nodes=%/% targets=% candidates=0 first_candidate_depth=none expand_failures=% aabb_targets=%/%/%/%/%/% early_targets=%/%/%/%/%",
					planet.id, render_data.planet_camera_height, current_depth,
					render_data.target_depths.coarsest_render, render_data.target_depths.finest_render,
					render_data.target_depths.coarsest_generate,
					render_data.target_depths.finest_generate, tree.nodes.size(),
					PlanetTerrainTree::maximum_node_count, target_node_count,
					child_expansion_failures,
					aabb_target_counts_by_depth[minimum_generation_depth],
					aabb_target_counts_by_depth[minimum_generation_depth + 1],
					aabb_target_counts_by_depth[minimum_generation_depth + 2],
					aabb_target_counts_by_depth[minimum_generation_depth + 3],
					aabb_target_counts_by_depth[minimum_generation_depth + 4],
					aabb_target_counts_by_depth[minimum_generation_depth + 5],
					aabb_target_counts_by_depth[0], aabb_target_counts_by_depth[1],
					aabb_target_counts_by_depth[2],
					aabb_target_counts_by_depth[render_data.target_depths.coarsest_render],
					aabb_target_counts_by_depth[render_data.target_depths.base]);
			}
		}
		return target_node_count;
	}
}

#include <cmath>
#include <limits>

#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/system/internal.h>
#include <danikk_space_engine/systems/planet_render/system/system.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_engine/danikk_engine.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint8 terrain_generation_diameter = 4;
		constexpr uint8 terrain_render_center_cutout_diameter = 2;

	}

	bool PlanetRenderSystem::isTerrainNodeInGenerationCoverage(const PlanetRenderData& render_data,
		const PlanetTerrainNode& node, const glm::dvec3& node_center,
		const PlanetSettings& planet_settings) const
	{
		const uint8 current_depth = render_data.target_depths.base;
		if(node.depth < render_data.target_depths.coarsest_generate
			|| node.depth > render_data.target_depths.finest_generate)
		{
			return false;
		}
		const double node_half_extent = render_data.terrain_tree.getNodeHalfExtent(node.depth);
		if(!node.isInTerrainRenderRegion(render_data.render_window_minimum,
			render_data.render_window_maximum, node_center,
			render_data.planet_camera_position, render_data.planet_camera_height,
			planet_settings, node_half_extent))
		{
			return false;
		}
		const glm::dvec3 anchor = getTerrainCoverageAnchor(render_data);
		if(node.depth <= current_depth)
		{
			if(current_depth - node.depth > 5)
			{
				return false;
			}
			const double coverage_half_extent = terrain_generation_diameter * node_half_extent;
			const glm::dvec3 coverage_minimum = anchor - glm::dvec3(coverage_half_extent);
			const glm::dvec3 coverage_maximum = anchor + glm::dvec3(coverage_half_extent);
			return node.intersectsBounds(node_center, coverage_minimum, coverage_maximum,
				node_half_extent);
		}
		if(planet_render_internal::target_terrain_depth_only
			|| node.depth != current_depth + 1)
		{
			return false;
		}
		// Include child centers across the full bounds of parents intersecting the render cutout.
		const double center_half_extent = terrain_render_center_cutout_diameter
			* node_half_extent * 2.0 + node_half_extent * 3.0;
		for(uint8 axis = 0; axis < 3; ++axis)
		{
			if(std::abs(node_center[axis] - anchor[axis]) > center_half_extent)
			{
				return false;
			}
		}
		return true;
	}

	bool PlanetRenderSystem::findNextMeshGenerationJob(MeshGenerationJob& job,
		double& distance_squared)
	{
		DSE_WATCH();
		while(terrain_mesh_generation_candidate_count > 0)
		{
			const TerrainMeshGenerationCandidate& candidate = terrain_mesh_generation_candidates[0];
			PlanetData* planet = world.getPlanetSystem().findPlanet(candidate.planet_id);
			PlanetRenderData* render_data = findPlanetRenderData(candidate.planet_id);
			if(planet == nullptr || render_data == nullptr || !render_data->terrain_streaming_active
				|| render_data->runtime_generation_id != candidate.runtime_generation_id
				|| !render_data->terrain_tree.nodes.isOccupied(candidate.node_index))
			{
				MeshGenerationJob stale_job;
				stale_job.planet_id = candidate.planet_id;
				stale_job.planet_render_generation_id = candidate.runtime_generation_id;
				stale_job.terrain_node_index = candidate.node_index;
				stale_job.terrain_node_generation_id = candidate.node_generation_id;
				removeTerrainMeshGenerationCandidate(stale_job);
				continue;
			}
			const PlanetTerrainNode& node = render_data->terrain_tree.nodes[candidate.node_index];
			if(node.generation_id != candidate.node_generation_id || node.generation_job_pending
				|| node.hasCurrentMesh(planet->terrain_revision, settings.planet_mesh_generator))
			{
				MeshGenerationJob stale_job;
				stale_job.planet_id = candidate.planet_id;
				stale_job.planet_render_generation_id = candidate.runtime_generation_id;
				stale_job.terrain_node_index = candidate.node_index;
				stale_job.terrain_node_generation_id = candidate.node_generation_id;
				removeTerrainMeshGenerationCandidate(stale_job);
				continue;
			}
			const double node_half_extent = render_data->terrain_tree.getNodeHalfExtent(node.depth);
			job = MeshGenerationJob();
			job.source = MeshGenerationSource::planet_terrain_node;
			job.planet_id = planet->id;
			job.planet_render_generation_id = render_data->runtime_generation_id;
			job.terrain_revision = planet->terrain_revision;
			job.terrain_node_index = candidate.node_index;
			job.terrain_node_depth = node.depth;
			job.terrain_node_generation_id = node.generation_id;
			job.planet_mesh_generator = settings.planet_mesh_generator;
			job.node_width = node_half_extent * 2.0;
			job.voxel_size = glm::max(2.0, job.node_width / 16.0);
			job.node_minimum = candidate.node_center - glm::dvec3(node_half_extent);
			if(!isMeshGenerationJobWanted(job))
			{
				removeTerrainMeshGenerationCandidate(job);
				continue;
			}
			distance_squared = candidate.distance_squared;
			if(planet_render_internal::enable_terrain_streaming_diagnostics)
			{
				danikk_framework::formatLogInfo(
					"Planet terrain job selected: planet=% node=% depth=% width=% candidates_left=% generation_id=% terrain_revision=%",
					planet->id, candidate.node_index, node.depth, job.node_width,
					terrain_mesh_generation_candidate_count, job.terrain_node_generation_id,
					job.terrain_revision);
			}
			return true;
		}
		return false;
	}

	bool PlanetRenderSystem::isTerrainMeshGenerationCandidateHigherPriority(
		const TerrainMeshGenerationCandidate& first,
		const TerrainMeshGenerationCandidate& second) const
	{
		const bool first_blocks_render_cutout = first.pending_jobs_at_depth < 1000000;
		const bool second_blocks_render_cutout = second.pending_jobs_at_depth < 1000000;
		if(first_blocks_render_cutout != second_blocks_render_cutout)
		{
			return first_blocks_render_cutout;
		}
		if(first_blocks_render_cutout && first.depth != second.depth)
		{
			return first.depth < second.depth;
		}
		if(first.pending_jobs_at_depth != second.pending_jobs_at_depth)
		{
			return first.pending_jobs_at_depth < second.pending_jobs_at_depth;
		}
		if(first.distance_squared != second.distance_squared)
		{
			return first.distance_squared < second.distance_squared;
		}
		if(first.depth != second.depth)
		{
			return first.depth > second.depth;
		}
		if(first.planet_id != second.planet_id)
		{
			return first.planet_id < second.planet_id;
		}
		return first.node_index < second.node_index;
	}

	void PlanetRenderSystem::addTerrainMeshGenerationCandidate(
		const TerrainMeshGenerationCandidate& candidate)
	{
		uint8 insertion_index = 0;
		while(insertion_index < terrain_mesh_generation_candidate_count
			&& !isTerrainMeshGenerationCandidateHigherPriority(candidate,
				terrain_mesh_generation_candidates[insertion_index]))
		{
			insertion_index++;
		}
		if(terrain_mesh_generation_candidate_count == 8 && insertion_index == 8)
		{
			return;
		}
		if(terrain_mesh_generation_candidate_count < 8)
		{
			terrain_mesh_generation_candidate_count++;
		}
		for(uint8 index = terrain_mesh_generation_candidate_count - 1;
			index > insertion_index; --index)
		{
			terrain_mesh_generation_candidates[index] = terrain_mesh_generation_candidates[index - 1];
		}
		terrain_mesh_generation_candidates[insertion_index] = candidate;
	}

	void PlanetRenderSystem::removeTerrainMeshGenerationCandidate(const MeshGenerationJob& job)
	{
		for(uint8 candidate_index = 0; candidate_index < terrain_mesh_generation_candidate_count;
			++candidate_index)
		{
			const TerrainMeshGenerationCandidate& candidate =
				terrain_mesh_generation_candidates[candidate_index];
			if(candidate.planet_id != job.planet_id || candidate.node_index != job.terrain_node_index
				|| candidate.runtime_generation_id != job.planet_render_generation_id
				|| candidate.node_generation_id != job.terrain_node_generation_id)
			{
				continue;
			}
			for(uint8 index = candidate_index + 1;
				index < terrain_mesh_generation_candidate_count; ++index)
			{
				terrain_mesh_generation_candidates[index - 1] = terrain_mesh_generation_candidates[index];
			}
			terrain_mesh_generation_candidate_count--;
			return;
		}
	}

	bool PlanetRenderSystem::isMeshGenerationJobWanted(const MeshGenerationJob& job) const
	{
		if(job.source != MeshGenerationSource::planet_terrain_node)
		{
			return false;
		}
		const PlanetData* planet = world.getPlanetSystem().findPlanet(job.planet_id);
		const PlanetRenderData* render_data = findPlanetRenderData(job.planet_id);
		if(planet == nullptr || render_data == nullptr || !render_data->terrain_streaming_active
			|| render_data->runtime_generation_id != job.planet_render_generation_id
			|| planet->terrain_revision != job.terrain_revision
			|| job.planet_mesh_generator != settings.planet_mesh_generator
			|| !render_data->terrain_tree.nodes.isOccupied(job.terrain_node_index))
		{
			return false;
		}
		const PlanetTerrainNode& node = render_data->terrain_tree.nodes[job.terrain_node_index];
		if(node.generation_id != job.terrain_node_generation_id)
		{
			return false;
		}
		const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet->settings_id);
		const double node_half_extent = render_data->terrain_tree.getNodeHalfExtent(node.depth);
		const glm::dvec3 node_center = job.node_minimum + glm::dvec3(node_half_extent);
		return isTerrainNodeInGenerationCoverage(*render_data, node, node_center, planet_settings)
			&& !node.hasCurrentMesh(planet->terrain_revision, settings.planet_mesh_generator);
	}

	void PlanetRenderSystem::setMeshGenerationJobPending(const MeshGenerationJob& job, bool pending)
	{
		if(job.source != MeshGenerationSource::planet_terrain_node)
		{
			return;
		}
		const PlanetData* planet = world.getPlanetSystem().findPlanet(job.planet_id);
		PlanetRenderData* render_data = findPlanetRenderData(job.planet_id);
		if(planet == nullptr || render_data == nullptr
			|| render_data->runtime_generation_id != job.planet_render_generation_id
			|| !render_data->terrain_tree.nodes.isOccupied(job.terrain_node_index))
		{
			return;
		}
		PlanetTerrainNode& node = render_data->terrain_tree.nodes[job.terrain_node_index];
		if(pending)
		{
			if(node.generation_id != job.terrain_node_generation_id)
			{
				return;
			}
			node.generation_job_pending = true;
			node.pending_terrain_revision = job.terrain_revision;
			node.pending_node_generation_id = job.terrain_node_generation_id;
			node.pending_mesh_generator = job.planet_mesh_generator;
			removeTerrainMeshGenerationCandidate(job);
			return;
		}
		if(!node.generation_job_pending
			|| node.pending_terrain_revision != job.terrain_revision
			|| node.pending_node_generation_id != job.terrain_node_generation_id
			|| node.pending_mesh_generator != job.planet_mesh_generator)
		{
			return;
		}
		node.generation_job_pending = false;
		node.pending_terrain_revision = 0;
		node.pending_node_generation_id = 0;
	}
}

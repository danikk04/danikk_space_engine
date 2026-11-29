#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/internal.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/system.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_engine/danikk_engine.h>

namespace danikk_space_engine
{
	MeshOctreePlanetRenderSystem::TerrainRenderArea MeshOctreePlanetRenderSystem::checkNodeArea(
		const PlanetRenderData& render_data, const glm::dvec3& node_center, uint32 depth) const
	{
		const double node_half_extent = render_data.terrain_tree.getNodeHalfExtent(depth);
		const double node_width = node_half_extent * 2.0;
		const double outer_render_half_extent = node_width * 2.0;
		const double generation_half_extent = outer_render_half_extent + node_width;
		const double inner_render_half_extent = node_width;
		const glm::dvec3 terrain_position_to_node = glm::abs(node_center - render_data.camera_terrain_position);
		bool inside_inner_aabb = true;
		bool intersects_render_aabb = true;
		for(uint8 axis = 0; axis < 3; ++axis)
		{
			const double distance_to_node_edge = terrain_position_to_node[axis] - node_half_extent;
			if(distance_to_node_edge > generation_half_extent)
			{
				return TerrainRenderArea::outside_generation_aabb;
			}
			if(distance_to_node_edge > outer_render_half_extent)
			{
				intersects_render_aabb = false;
			}
			if(terrain_position_to_node[axis] > inner_render_half_extent)
			{
				inside_inner_aabb = false;
			}
		}
		if(!intersects_render_aabb)
		{
			return TerrainRenderArea::generation_only;
		}
		return inside_inner_aabb ? TerrainRenderArea::inside_inner_aabb
			: TerrainRenderArea::between_aabbs;
	}

	bool MeshOctreePlanetRenderSystem::findNextMeshGenerationJob(MeshGenerationJob& job,
		double& distance_squared)
	{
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
			if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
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

	bool MeshOctreePlanetRenderSystem::isTerrainMeshGenerationCandidateHigherPriority(
		const TerrainMeshGenerationCandidate& first,
		const TerrainMeshGenerationCandidate& second) const
	{
		constexpr uint32 prefetch_offset = mesh_octree_planet_render_internal::terrain_generation_prefetch_priority_offset;
		const bool first_blocks_render_cutout = first.pending_jobs_at_depth < prefetch_offset;
		const bool second_blocks_render_cutout = second.pending_jobs_at_depth < prefetch_offset;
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

	void MeshOctreePlanetRenderSystem::addTerrainMeshGenerationCandidate(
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

	void MeshOctreePlanetRenderSystem::removeTerrainMeshGenerationCandidate(const MeshGenerationJob& job)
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

	bool MeshOctreePlanetRenderSystem::isMeshGenerationJobWanted(const MeshGenerationJob& job) const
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
		const double node_half_extent = render_data->terrain_tree.getNodeHalfExtent(node.depth);
		const glm::dvec3 node_center = job.node_minimum + glm::dvec3(node_half_extent);
		return checkNodeArea(*render_data, node_center, node.depth)
			!= TerrainRenderArea::outside_generation_aabb
			&& !node.hasCurrentMesh(planet->terrain_revision, settings.planet_mesh_generator);
	}

	void MeshOctreePlanetRenderSystem::setMeshGenerationJobPending(const MeshGenerationJob& job, bool pending)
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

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

namespace danikk_space_engine
{
	bool PlanetRenderSystem::findNextMeshGenerationJob(MeshGenerationJob& job,
		double& best_distance_squared)
	{
		DSE_WATCH();
		if(!world.getCameraSystem().isActive())
		{
			return false;
		}
		const glm::dvec3 camera_world_position = world.getCameraSystem().getWorldPosition();
		best_distance_squared = std::numeric_limits<double>::infinity();
		bool has_candidate = false;
		MeshGenerationJob nearest_job;
		for(PlanetRenderData& render_data : planet_render_data)
		{
			PlanetData* planet = world.getPlanetSystem().findPlanet(render_data.planet_id);
			if(planet == nullptr || !render_data.terrain_streaming_active)
			{
				continue;
			}
			MeshGenerationJob candidate_job;
			double candidate_distance_squared = std::numeric_limits<double>::infinity();
			if(!findNextMeshGenerationJobInSelection(*planet, render_data,
				camera_world_position, candidate_job, candidate_distance_squared)) continue;
			if(!has_candidate || candidate_distance_squared < best_distance_squared)
			{
				nearest_job = static_cast<MeshGenerationJob&&>(candidate_job);
				best_distance_squared = candidate_distance_squared;
				has_candidate = true;
			}
		}
		if(!has_candidate)
		{
			return false;
		}
		job = static_cast<MeshGenerationJob&&>(nearest_job);
		return true;
	}

	bool PlanetRenderSystem::findNextMeshGenerationJobInSelection(const PlanetData& planet,
		PlanetRenderData& render_data,
		const glm::dvec3& camera_world_position,
		MeshGenerationJob& job, double& distance_squared)
	{
		distance_squared = std::numeric_limits<double>::infinity();
		PlanetTerrainTree& tree = render_data.terrain_tree;
		const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet.settings_id);
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet.world_body_id);
		PlanetTerrainNodeId nearest_node_id = PlanetTerrainTree::invalid_node;
		const int32 current_depth = render_data.getCurrentTerrainDepth();
		const int32 maximum_depth = planet_render_internal::target_terrain_depth_only
			? current_depth
			: glm::min(current_depth + 1, static_cast<int32>(tree.maximum_depth));
		const int32 minimum_depth = planet_render_internal::target_terrain_depth_only
			? current_depth
			: glm::max(0, current_depth - 5);
		// Balance queued work across LODs while choosing coarser levels first on ties.
		size_t best_level_pending_job_count = std::numeric_limits<size_t>::max();
		for(int32 depth = minimum_depth; depth <= maximum_depth; ++depth)
		{
			PlanetTerrainNodeId level_nearest_node_id = PlanetTerrainTree::invalid_node;
			double level_nearest_distance_squared = std::numeric_limits<double>::infinity();
			size_t level_pending_job_count = 0;
			for(const PlanetTerrainNodeId node_id : render_data.terrain_generation_selection)
			{
				if(node_id >= tree.nodes.size())
				{
					continue;
				}
				const PlanetTerrainNode& node = tree.nodes[node_id];
				const double node_half_extent = tree.getNodeHalfExtent(node.depth);
				if(node.depth != depth || !node.isInTerrainRenderRegion(
					render_data.render_window_minimum, render_data.render_window_maximum,
					render_data.streaming_camera_position, render_data.streaming_height,
					planet_settings, node_half_extent))
				{
					continue;
				}
				const bool mesh_current = node.hasCurrentMesh(planet.terrain_revision,
					settings.planet_mesh_generator);
				const bool job_current = node.generation_pending
					&& node.pending_terrain_revision == planet.terrain_revision
					&& node.pending_node_generation_id == node.generation_id
					&& node.pending_mesh_generator == settings.planet_mesh_generator;
				if(mesh_current)
				{
					continue;
				}
				if(job_current)
				{
					level_pending_job_count++;
					continue;
				}
				const glm::dvec3 node_world_position = body.position + body.rotation * node.center;
				const double center_distance = glm::length(node_world_position - camera_world_position);
				const double distance_to_node = glm::max(0.0,
					center_distance - node_half_extent * 1.7320508075688772);
				const double node_distance_squared = distance_to_node * distance_to_node;
				if(node_distance_squared < level_nearest_distance_squared)
				{
					level_nearest_distance_squared = node_distance_squared;
					level_nearest_node_id = node_id;
				}
			}
			if(level_nearest_node_id != PlanetTerrainTree::invalid_node
				&& level_pending_job_count < best_level_pending_job_count)
			{
				nearest_node_id = level_nearest_node_id;
				distance_squared = level_nearest_distance_squared;
				best_level_pending_job_count = level_pending_job_count;
			}
		}

		if(nearest_node_id == PlanetTerrainTree::invalid_node)
		{
			return false;
		}
		const PlanetTerrainNode& node = tree.nodes[nearest_node_id];
		const double node_half_extent = tree.getNodeHalfExtent(node.depth);
		job = MeshGenerationJob();
		job.source = MeshGenerationSource::planet_terrain_node;
		job.planet_id = planet.id;
		job.planet_render_generation_id = render_data.runtime_generation_id;
		job.terrain_revision = planet.terrain_revision;
		job.terrain_node_id = nearest_node_id;
		job.terrain_node_depth = node.depth;
		job.terrain_node_generation_id = node.generation_id;
		job.planet_mesh_generator = settings.planet_mesh_generator;
		job.node_width = node_half_extent * 2.0;
		job.voxel_size = glm::max(2.0, job.node_width / 16.0);
		job.node_minimum = node.center - glm::dvec3(node_half_extent);
		return true;
	}

	bool PlanetRenderSystem::isMeshGenerationJobWanted(const MeshGenerationJob& job) const
	{
		if(job.source != MeshGenerationSource::planet_terrain_node
			|| !world.getCameraSystem().isActive()) return false;
		const PlanetData* planet = world.getPlanetSystem().findPlanet(job.planet_id);
		const PlanetRenderData* render_data = findPlanetRenderData(job.planet_id);
		if(planet == nullptr || render_data == nullptr || !render_data->terrain_streaming_active
			|| render_data->runtime_generation_id != job.planet_render_generation_id
			|| planet->terrain_revision != job.terrain_revision
			|| job.planet_mesh_generator != settings.planet_mesh_generator
			|| job.terrain_node_id >= render_data->terrain_tree.nodes.size()) return false;
		const PlanetTerrainNode& node = render_data->terrain_tree.nodes[job.terrain_node_id];
		if(node.generation_id != job.terrain_node_generation_id)
		{
			return false;
		}
		bool selected_for_generation = false;
		for(const PlanetTerrainNodeId node_id : render_data->terrain_generation_selection)
		{
			if(node_id == job.terrain_node_id)
			{
				selected_for_generation = true;
				break;
			}
		}
		if(!selected_for_generation)
		{
			return false;
		}
		const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet->settings_id);
		const double node_half_extent = render_data->terrain_tree.getNodeHalfExtent(node.depth);
		if(!node.isInTerrainRenderRegion(render_data->render_window_minimum,
			render_data->render_window_maximum, render_data->streaming_camera_position,
			render_data->streaming_height, planet_settings, node_half_extent)) return false;
		return !node.hasCurrentMesh(planet->terrain_revision, settings.planet_mesh_generator);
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
			|| job.terrain_node_id >= render_data->terrain_tree.nodes.size()) return;
		PlanetTerrainNode& node = render_data->terrain_tree.nodes[job.terrain_node_id];
		if(node.generation_id != job.terrain_node_generation_id)
		{
			return;
		}
		if(pending)
		{
			node.generation_pending = true;
			node.pending_terrain_revision = job.terrain_revision;
			node.pending_node_generation_id = job.terrain_node_generation_id;
			node.pending_mesh_generator = job.planet_mesh_generator;
			return;
		}
		if(!node.generation_pending
			|| node.pending_terrain_revision != job.terrain_revision
			|| node.pending_node_generation_id != job.terrain_node_generation_id
			|| node.pending_mesh_generator != job.planet_mesh_generator)
		{
			return;
		}
		node.generation_pending = false;
		node.pending_terrain_revision = 0;
		node.pending_node_generation_id = 0;
	}
}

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

		bool isTerrainNodeInGenerationCoverage(const PlanetRenderData& render_data,
			const PlanetTerrainNode& node, const glm::dvec3& node_center,
			const PlanetSettings& planet_settings)
		{
			const uint8 current_depth = render_data.getCurrentTerrainDepth();
			const double node_half_extent = render_data.terrain_tree.getNodeHalfExtent(node.depth);
			if(!node.isInTerrainRenderRegion(render_data.render_window_minimum,
				render_data.render_window_maximum, node_center,
				render_data.streaming_camera_position, render_data.streaming_height,
				planet_settings, node_half_extent))
			{
				return false;
			}
			const glm::dvec3 anchor = render_data.getTerrainCoverageAnchor();
			if(node.depth <= current_depth)
			{
				return render_data.terrain_tree.isInRenderCoverage(node, node_center,
					node_half_extent, anchor, current_depth, terrain_generation_diameter, 0);
			}
			if(planet_render_internal::target_terrain_depth_only
				|| node.depth != current_depth + 1)
			{
				return false;
			}
			const double center_half_extent = terrain_render_center_cutout_diameter
				* node_half_extent * 2.0;
			for(uint8 axis = 0; axis < 3; ++axis)
			{
				if(std::abs(node_center[axis] - anchor[axis]) > center_half_extent)
				{
					return false;
				}
			}
			return true;
		}
	}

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
			if(!findNextMeshGenerationJobInTree(*planet, render_data,
				camera_world_position, candidate_job, candidate_distance_squared))
			{
				continue;
			}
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

	bool PlanetRenderSystem::findNextMeshGenerationJobInTree(const PlanetData& planet,
		PlanetRenderData& render_data,
		const glm::dvec3& camera_world_position,
		MeshGenerationJob& job, double& distance_squared)
	{
		distance_squared = std::numeric_limits<double>::infinity();
		PlanetTerrainTree& tree = render_data.terrain_tree;
		const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet.settings_id);
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet.world_body_id);
		constexpr size_t maximum_depth_slots = 256;
		uint32 level_pending_job_counts[maximum_depth_slots] = {};
		PlanetTerrainNodeIndex level_nearest_node_indices[maximum_depth_slots] = {};
		glm::dvec3 level_nearest_centers[maximum_depth_slots] = {};
		double level_nearest_distances[maximum_depth_slots];
		for(size_t depth = 0; depth < maximum_depth_slots; ++depth)
		{
			level_nearest_node_indices[depth] = PlanetTerrainTree::invalid_node_index;
			level_nearest_distances[depth] = std::numeric_limits<double>::infinity();
		}
		const int32 current_depth = render_data.getCurrentTerrainDepth();
		const int32 maximum_depth = planet_render_internal::target_terrain_depth_only
			? current_depth
			: glm::min(current_depth + 1, static_cast<int32>(tree.maximum_depth));
		const int32 minimum_depth = planet_render_internal::target_terrain_depth_only
			? current_depth
			: glm::max(0, current_depth - 5);
		const glm::dvec3 anchor = render_data.getTerrainCoverageAnchor();
		// Balance queued work across LODs while choosing coarser levels first on ties.
		for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end();)
		{
			const PlanetTerrainNodeIndex node_index = *iterator;
			PlanetTerrainNode& node = tree.nodes[node_index];
			const uint8 depth = static_cast<uint8>(iterator.depth());
			if(depth > maximum_depth || depth >= maximum_depth_slots)
			{
				iterator.skipNode();
				continue;
			}
			const double node_half_extent = tree.getNodeHalfExtent(depth);
			const glm::dvec3 node_center = iterator.center();
			if(!node.isInTerrainRenderRegion(render_data.render_window_minimum,
				render_data.render_window_maximum, node_center,
				render_data.streaming_camera_position, render_data.streaming_height,
				planet_settings, node_half_extent))
			{
				iterator.skipNode();
				continue;
			}
			if(depth < minimum_depth)
			{
				if(depth < current_depth && tree.intersectsTerrainCoverage(node, node_center,
					node_half_extent, anchor, current_depth, terrain_generation_diameter))
				{
					++iterator;
				}
				else
				{
					iterator.skipNode();
				}
				continue;
			}
			if(depth >= minimum_depth && depth <= maximum_depth
				&& isTerrainNodeInGenerationCoverage(render_data, node, node_center, planet_settings))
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
					const double node_distance_squared = distance_to_node * distance_to_node;
					if(node_distance_squared < level_nearest_distances[depth])
					{
						level_nearest_distances[depth] = node_distance_squared;
						level_nearest_node_indices[depth] = node_index;
						level_nearest_centers[depth] = node_center;
					}
				}
			}
			if(depth < maximum_depth)
			{
				const bool intersects_generation = depth < current_depth
					&& tree.intersectsTerrainCoverage(node, node_center, node_half_extent,
						anchor, current_depth, terrain_generation_diameter);
				bool intersects_center = false;
				if(!planet_render_internal::target_terrain_depth_only && depth == current_depth)
				{
					const double center_half_extent = terrain_render_center_cutout_diameter * node_half_extent;
					const glm::dvec3 center_minimum = anchor - glm::dvec3(center_half_extent);
					const glm::dvec3 center_maximum = anchor + glm::dvec3(center_half_extent);
					intersects_center = node.intersectsBounds(node_center, center_minimum,
						center_maximum, node_half_extent);
				}
				if(intersects_generation || intersects_center)
				{
					if(tree.ensureChildren(iterator))
					{
						++iterator;
					}
					else
					{
						iterator.skipNode();
					}
					continue;
				}
			}
			iterator.skipNode();
		}

		size_t best_level_pending_job_count = std::numeric_limits<size_t>::max();
		PlanetTerrainNodeIndex nearest_node_index = PlanetTerrainTree::invalid_node_index;
		uint8 nearest_depth = 0;
		for(int32 depth = minimum_depth; depth <= maximum_depth; ++depth)
		{
			if(level_nearest_node_indices[depth] != PlanetTerrainTree::invalid_node_index
				&& level_pending_job_counts[depth] < best_level_pending_job_count)
			{
				nearest_node_index = level_nearest_node_indices[depth];
				nearest_depth = static_cast<uint8>(depth);
				distance_squared = level_nearest_distances[depth];
				best_level_pending_job_count = level_pending_job_counts[depth];
			}
		}

		if(nearest_node_index == PlanetTerrainTree::invalid_node_index)
		{
			return false;
		}
		const PlanetTerrainNode& node = tree.nodes[nearest_node_index];
		const double node_half_extent = tree.getNodeHalfExtent(node.depth);
		job = MeshGenerationJob();
		job.source = MeshGenerationSource::planet_terrain_node;
		job.planet_id = planet.id;
		job.planet_render_generation_id = render_data.runtime_generation_id;
		job.terrain_revision = planet.terrain_revision;
		job.terrain_node_index = nearest_node_index;
		job.terrain_node_depth = node.depth;
		job.terrain_node_generation_id = node.generation_id;
		job.planet_mesh_generator = settings.planet_mesh_generator;
		job.node_width = node_half_extent * 2.0;
		job.voxel_size = glm::max(2.0, job.node_width / 16.0);
		job.node_minimum = level_nearest_centers[nearest_depth] - glm::dvec3(node_half_extent);
		return true;
	}

	bool PlanetRenderSystem::isMeshGenerationJobWanted(const MeshGenerationJob& job) const
	{
		if(job.source != MeshGenerationSource::planet_terrain_node
			|| !world.getCameraSystem().isActive())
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

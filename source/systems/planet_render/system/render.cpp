#include <cmath>
#include <limits>

#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet_render/system/system.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/system/internal.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>
#include <danikk_engine/danikk_engine.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint8 terrain_render_diameter = 4;
		constexpr uint8 terrain_render_center_cutout_diameter = 2;

		bool areTerrainChildrenReadyForRenderCutout(PlanetTerrainTree& terrain_tree,
			const PlanetTerrainTree::Iterator& parent_iterator, uint64 terrain_revision,
			PlanetMeshGenerator mesh_generator, const glm::dvec3& render_window_minimum,
			const glm::dvec3& render_window_maximum, const glm::dvec3& camera_position,
			double height, const PlanetSettings& planet_settings)
		{
			if(!terrain_tree.ensureChildren(parent_iterator))
			{
				return false;
			}
			bool has_renderable_child = false;
			for(uint8 child_index = 0; child_index < 8; ++child_index)
			{
				PlanetTerrainTree::Iterator child_iterator = parent_iterator;
				if(!child_iterator.descendToChild(child_index))
				{
					return false;
				}
				const PlanetTerrainNode& child = terrain_tree.nodes[*child_iterator];
				if(!child.isInTerrainRenderRegion(render_window_minimum, render_window_maximum,
					child_iterator.center(), camera_position, height, planet_settings,
					terrain_tree.getNodeHalfExtent(child_iterator.depth())))
				{
					continue;
				}
				has_renderable_child = true;
				if(!child.hasCurrentMesh(terrain_revision, mesh_generator))
				{
					return false;
				}
			}
			return has_renderable_child;
		}
	}

	void PlanetRenderSystem::drawTerrainMeshes(const glm::dvec3& camera_position)
	{
		for(PlanetRenderData& planet : planet_render_data)
		{
			const PlanetData* planet_data = world.getPlanetSystem().findPlanet(planet.planet_id);
			if(planet_data == nullptr)
			{
				continue;
			}
			const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet_data->world_body_id);
			const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet_data->settings_id);
			PlanetTerrainTree& tree = planet.terrain_tree;
			if(!tree.nodes.isOccupied(tree.root_index))
			{
				continue;
			}
			const uint8 current_depth = planet.getCurrentTerrainDepth();
			const uint8 coarsest_depth = planet_render_internal::target_terrain_depth_only
				? current_depth
				: (current_depth > 5 ? static_cast<uint8>(current_depth - 5) : 0);
			const uint8 finest_render_depth = planet_render_internal::target_terrain_depth_only
				? current_depth
				: glm::min(static_cast<uint8>(current_depth + 1), tree.maximum_depth);
			const glm::dvec3 anchor = planet.getTerrainCoverageAnchor();
			for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end();)
			{
				const PlanetTerrainNodeIndex node_index = *iterator;
				const uint8 depth = static_cast<uint8>(iterator.depth());
				PlanetTerrainNode& node = tree.nodes[node_index];
				const double node_half_extent = tree.getNodeHalfExtent(depth);
				const glm::dvec3 node_center = iterator.center();
				if(depth > finest_render_depth || !node.isInTerrainRenderRegion(
					planet.render_window_minimum, planet.render_window_maximum, node_center,
					planet.streaming_camera_position, planet.streaming_height,
					planet_settings, node_half_extent))
				{
					iterator.skipNode();
					continue;
				}
				if(depth < coarsest_depth)
				{
					const double coarsest_node_width = std::ldexp(
						tree.root_half_extent * 2.0, -static_cast<int>(coarsest_depth));
					const double coverage_half_extent = terrain_render_diameter * coarsest_node_width * 0.5;
					const glm::dvec3 coverage_minimum = anchor - glm::dvec3(coverage_half_extent);
					const glm::dvec3 coverage_maximum = anchor + glm::dvec3(coverage_half_extent);
					if(!node.intersectsBounds(node_center, coverage_minimum, coverage_maximum,
						node_half_extent) || !tree.ensureChildren(iterator))
					{
						iterator.skipNode();
						continue;
					}
					++iterator;
					continue;
				}
				if(depth == coarsest_depth)
				{
					const double outer_half_extent = terrain_render_diameter * node_half_extent;
					bool inside_outer_coverage = true;
					for(uint8 axis = 0; axis < 3; ++axis)
					{
						if(std::abs(node_center[axis] - anchor[axis]) > outer_half_extent)
						{
							inside_outer_coverage = false;
							break;
						}
					}
					if(!inside_outer_coverage)
					{
						iterator.skipNode();
						continue;
					}
				}
				bool refine_render_coverage = false;
				if(depth < finest_render_depth)
				{
					const double center_half_extent = terrain_render_center_cutout_diameter * node_half_extent;
					const glm::dvec3 center_minimum = anchor - glm::dvec3(center_half_extent);
					const glm::dvec3 center_maximum = anchor + glm::dvec3(center_half_extent);
					refine_render_coverage = node.intersectsBounds(node_center, center_minimum,
						center_maximum, node_half_extent)
						&& areTerrainChildrenReadyForRenderCutout(tree, iterator,
							planet_data->terrain_revision, settings.planet_mesh_generator,
							planet.render_window_minimum, planet.render_window_maximum,
							planet.streaming_camera_position, planet.streaming_height, planet_settings);
				}
				if(refine_render_coverage)
				{
					++iterator;
					continue;
				}
				PlanetTerrainNode& draw_node = tree.nodes[node_index];
				const MeshRenderData& mesh = draw_node.mesh;
				if(mesh.mesh != nullptr && mesh.material_ranges.size() > 0)
				{
					const glm::dvec3 world_position = body.position + body.rotation * draw_node.mesh_position;
					const glm::dvec3 relative_position = world_position - camera_position;
					mat4 body_rotation(1.0f);
					body_rotation[0] = vec4(vec3(body.rotation * glm::dvec3(1.0, 0.0, 0.0)), 0.0f);
					body_rotation[1] = vec4(vec3(body.rotation * glm::dvec3(0.0, 1.0, 0.0)), 0.0f);
					body_rotation[2] = vec4(vec3(body.rotation * glm::dvec3(0.0, 0.0, 1.0)), 0.0f);
					const mat4 world_matrix = glm::translate(mat4(1.0f), vec3(relative_position)) * body_rotation;
					drawMeshRenderData(mesh, world_matrix);
					draw_node.last_rendered_timestamp_ms = danikk_engine::getMsTimestamp();
				}
				iterator.skipNode();
		}
		}
	}

	/** @brief Draws planet terrain in far and near depth ranges when the planet exceeds camera range. */
	void PlanetRenderSystem::renderPlanetTerrainMeshes()
	{
		DSE_WATCH();
		CameraSystem& camera = world.getCameraSystem();
		PlanetSystem& planet_system = world.getPlanetSystem();
		if(!camera.isActive())
		{
			static_asset_collection.base3d_shader.use();
			setDepthRange(0.0f, 1.0f);
			for(PlanetRenderData& render_data : planet_render_data)
			{
				evictCachedMeshes(render_data);
			}
			return;
		}

		camera.setProjectionMode(CameraProjectionMode::near_clip, camera.near_clip_distance, camera.far_clip_distance);

		const glm::dvec3 camera_position = camera.getWorldPosition();
		const glm::dmat4 view = glm::lookAt(glm::dvec3(0.0), glm::dvec3(camera.getFront()), glm::dvec3(camera.getUp()));

		double far_render_distance;
		double closest_planet_surface_distance;
		planet_system.updateRenderDistances(camera_position, camera.far_clip_distance, far_render_distance, closest_planet_surface_distance);
		static_asset_collection.planet_terrain_shader.use();
		setViewMatrix(mat4(view));

		if(far_render_distance > camera.far_clip_distance * 1.05)
		{
			float near_clip = camera.far_clip_distance * 0.95f;
			if(closest_planet_surface_distance < std::numeric_limits<double>::max())
			{
				near_clip = glm::min(near_clip, static_cast<float>(glm::max(static_cast<double>(camera.near_clip_distance), closest_planet_surface_distance * 0.5)));
			}
			const float far_clip = static_cast<float>(glm::min(far_render_distance * 1.02, static_cast<double>(std::numeric_limits<float>::max() / 2.0f)));
			camera.setProjectionMode(CameraProjectionMode::far_clip, near_clip, far_clip);
			camera.applyProjection();
			setDepthRange(0.5f, 1.0f);
			drawTerrainMeshes(camera_position);
			camera.setProjectionMode(CameraProjectionMode::near_clip, camera.near_clip_distance, camera.far_clip_distance);
			camera.applyProjection();
			setDepthRange(0.0f, 0.5f);
			drawTerrainMeshes(camera_position);
		}
		else
		{
			camera.applyProjection();
			setDepthRange(0.0f, 1.0f);
			drawTerrainMeshes(camera_position);
		}

		static_asset_collection.base3d_shader.use();
		camera.setProjectionMode(CameraProjectionMode::near_clip, camera.near_clip_distance, camera.far_clip_distance);
		camera.applyProjection();
		setViewMatrix(mat4(view));
		for(PlanetRenderData& render_data : planet_render_data)
		{
			evictCachedMeshes(render_data);
		}
	}
}

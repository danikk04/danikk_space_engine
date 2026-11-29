#include <cmath>
#include <limits>

#include <danikk_space_engine/systems/mesh_octree_planet_render/system/system.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/internal.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>
#include <danikk_engine/danikk_engine.h>
#include <danikk_engine/texture_methods.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint terrain_transition_mask_location = 10;
		constexpr uint terrain_transition_face_location = 11;
		constexpr uint terrain_node_width_location = 12;
	}

	void MeshOctreePlanetRenderSystem::drawTerrainNodeMesh(const WorldBody& body,
		PlanetTerrainNode& node,
		uint32 depth, uint32 (&drawn_meshes_by_depth)[256], uint8 transition_faces, float node_width)
	{
		const glm::dvec3 camera_position = world.getCameraSystem().getWorldPosition();
		const MeshRenderData& mesh = node.mesh;
		const bool has_regular_mesh = mesh.mesh != nullptr && !mesh.material_ranges.empty();
		if(!has_regular_mesh && transition_faces == 0)
		{
			return;
		}
		const glm::dvec3 world_position = body.position + body.rotation * node.mesh_position;
		const glm::dvec3 relative_position = world_position - camera_position;
		mat4 body_rotation(1.0f);
		body_rotation[0] = vec4(vec3(body.rotation * glm::dvec3(1.0, 0.0, 0.0)), 0.0f);
		body_rotation[1] = vec4(vec3(body.rotation * glm::dvec3(0.0, 1.0, 0.0)), 0.0f);
		body_rotation[2] = vec4(vec3(body.rotation * glm::dvec3(0.0, 0.0, 1.0)), 0.0f);
		const mat4 world_matrix = glm::translate(mat4(1.0f), vec3(relative_position)) * body_rotation;
		if(settings.planet_mesh_generator == PlanetMeshGenerator::transvoxel)
		{
			setFloatUniform(terrain_transition_mask_location, static_cast<float>(transition_faces));
			setFloatUniform(terrain_transition_face_location, -1.0f);
			setFloatUniform(terrain_node_width_location, node_width);
		}
		bool drawn = has_regular_mesh && drawMeshRenderData(mesh, world_matrix) == MeshDrawResult::drawn;
		for(uint8 face = 0; face < 6 && transition_faces != 0; ++face)
		{
			if((transition_faces & (1U << face)) != 0 && !node.transition_meshes[face].material_ranges.empty())
			{
				setFloatUniform(terrain_transition_face_location, static_cast<float>(face));
				drawn |= drawMeshRenderData(node.transition_meshes[face], world_matrix) == MeshDrawResult::drawn;
			}
		}
		if(drawn)
		{
			node.last_used_timestamp_ms = danikk_engine::getMsTimestamp();
			drawn_meshes_by_depth[depth]++;
		}
	}

	void MeshOctreePlanetRenderSystem::drawTerrainNodeChildren(PlanetRenderData& render_data,
		const PlanetData& planet, const WorldBody& body, PlanetTerrainTree::Iterator iterator,
		uint32 (&drawn_meshes_by_depth)[256], uint32& expanded_target_nodes,
		uint32& target_nodes_by_base_depth, uint32& target_nodes_with_current_mesh,
		uint32& target_nodes_with_gpu_mesh, uint32& target_nodes_with_material_ranges,
		uint32 (&visited_nodes_by_depth)[256])
	{
		for(uint8 child_index = 0; child_index < 8; ++child_index)
		{
			PlanetTerrainTree::Iterator child_iterator = iterator;
			if(child_iterator.descendToChild(child_index))
			{
				drawTerrainNode(render_data, planet, body, child_iterator, drawn_meshes_by_depth,
					expanded_target_nodes, target_nodes_by_base_depth,
					target_nodes_with_current_mesh, target_nodes_with_gpu_mesh,
					target_nodes_with_material_ranges, visited_nodes_by_depth);
			}
		}
	}

	void MeshOctreePlanetRenderSystem::drawTerrainNodeOutsideArea(PlanetTerrainTree::Iterator)
	{
	}

	void MeshOctreePlanetRenderSystem::drawTerrainNodeBetweenAreas(PlanetRenderData& render_data,
		const PlanetData& planet, const WorldBody& body, PlanetTerrainTree::Iterator iterator,
		uint32 (&drawn_meshes_by_depth)[256], uint32& expanded_target_nodes,
		uint32& target_nodes_by_base_depth, uint32& target_nodes_with_current_mesh,
		uint32& target_nodes_with_gpu_mesh, uint32& target_nodes_with_material_ranges,
		uint32 (&visited_nodes_by_depth)[256])
	{
		const uint32 depth = iterator.depth();
		PlanetTerrainNode& node = render_data.terrain_tree.nodes[*iterator];
		if(depth >= render_data.target_depths.coarsest_render && node.mesh.mesh != nullptr && node.mesh.material_ranges.size() > 0)
		{
			drawTerrainNodeMesh(body, node, depth, drawn_meshes_by_depth);
			return;
		}
		if(depth >= render_data.target_depths.finest_render)
		{
			return;
		}
		drawTerrainNodeChildren(render_data, planet, body, iterator, drawn_meshes_by_depth,
			expanded_target_nodes, target_nodes_by_base_depth,
			target_nodes_with_current_mesh, target_nodes_with_gpu_mesh,
			target_nodes_with_material_ranges, visited_nodes_by_depth);
	}

	void MeshOctreePlanetRenderSystem::drawTerrainNodeInsideArea(PlanetRenderData& render_data,
		const PlanetData& planet, const WorldBody& body, PlanetTerrainTree::Iterator iterator,
		uint32 (&drawn_meshes_by_depth)[256], uint32& expanded_target_nodes,
		uint32& target_nodes_by_base_depth, uint32& target_nodes_with_current_mesh,
		uint32& target_nodes_with_gpu_mesh, uint32& target_nodes_with_material_ranges,
		uint32 (&visited_nodes_by_depth)[256])
	{
		const uint32 depth = iterator.depth();
		const PlanetTerrainNodeIndex index = *iterator;
		if(depth >= render_data.target_depths.finest_render)
		{
			drawTerrainNodeMesh(body, render_data.terrain_tree.nodes[index], depth, drawn_meshes_by_depth);
			return;
		}
		if(!render_data.terrain_tree.ensureChildren(iterator))
		{
			if(depth >= render_data.target_depths.coarsest_render)
			{
				drawTerrainNodeMesh(body, render_data.terrain_tree.nodes[index], depth, drawn_meshes_by_depth);
			}
			return;
		}
		expanded_target_nodes++;
		drawTerrainNodeChildren(render_data, planet, body, iterator, drawn_meshes_by_depth,
			expanded_target_nodes, target_nodes_by_base_depth,
			target_nodes_with_current_mesh, target_nodes_with_gpu_mesh,
			target_nodes_with_material_ranges, visited_nodes_by_depth);
	}

	void MeshOctreePlanetRenderSystem::drawTerrainNode(PlanetRenderData& render_data,
		const PlanetData& planet, const WorldBody& body, PlanetTerrainTree::Iterator iterator,
		uint32 (&drawn_meshes_by_depth)[256], uint32& expanded_target_nodes,
		uint32& target_nodes_by_base_depth, uint32& target_nodes_with_current_mesh,
		uint32& target_nodes_with_gpu_mesh, uint32& target_nodes_with_material_ranges,
		uint32 (&visited_nodes_by_depth)[256])
	{
		const uint32 depth = iterator.depth();
		if(depth >= 256)
		{
			return;
		}
		visited_nodes_by_depth[depth]++;
		PlanetTerrainNode& node = render_data.terrain_tree.nodes[*iterator];
		const TerrainRenderArea render_area = checkNodeArea(render_data, iterator.center(), depth);
		if(depth == render_data.target_depths.base
			&& (render_area == TerrainRenderArea::between_aabbs || render_area == TerrainRenderArea::inside_inner_aabb))
		{
			target_nodes_by_base_depth++;
			if(node.hasCurrentMesh(planet.terrain_revision, settings.planet_mesh_generator))
			{
				target_nodes_with_current_mesh++;
			}
			if(node.mesh.mesh != nullptr)
			{
				target_nodes_with_gpu_mesh++;
			}
			if(node.mesh.material_ranges.size() > 0)
			{
				target_nodes_with_material_ranges++;
			}
		}
		switch(render_area)
		{
		case TerrainRenderArea::outside_generation_aabb:
		case TerrainRenderArea::generation_only:
			drawTerrainNodeOutsideArea(iterator);
			return;
		case TerrainRenderArea::between_aabbs:
			drawTerrainNodeBetweenAreas(render_data, planet, body, iterator,
				drawn_meshes_by_depth, expanded_target_nodes, target_nodes_by_base_depth,
				target_nodes_with_current_mesh, target_nodes_with_gpu_mesh,
				target_nodes_with_material_ranges, visited_nodes_by_depth);
			return;
		case TerrainRenderArea::inside_inner_aabb:
			drawTerrainNodeInsideArea(render_data, planet, body, iterator,
				drawn_meshes_by_depth, expanded_target_nodes, target_nodes_by_base_depth,
				target_nodes_with_current_mesh, target_nodes_with_gpu_mesh,
				target_nodes_with_material_ranges, visited_nodes_by_depth);
			return;
		}
	}

	void MeshOctreePlanetRenderSystem::drawTerrainMeshes()
	{
		const glm::dvec3 camera_position = world.getCameraSystem().getWorldPosition();
		for(PlanetRenderData& mesh_octree_planet_render : planet_render_data)
		{
			const PlanetData* planet = world.getPlanetSystem().findPlanet(mesh_octree_planet_render.planet_id);
			if(planet == nullptr)
			{
				continue;
			}
			const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet->world_body_id);
			PlanetTerrainTree& tree = mesh_octree_planet_render.terrain_tree;
			if(!tree.nodes.isOccupied(tree.root_index))
			{
				continue;
			}
			uint32 drawn_meshes_by_depth[256] = {};
			if(settings.planet_mesh_generator == PlanetMeshGenerator::transvoxel)
			{
				drawTransvoxelTerrain(mesh_octree_planet_render, body, drawn_meshes_by_depth);
				continue;
			}
			uint32 visited_nodes_by_depth[256] = {};
			uint32 target_nodes_by_base_depth = 0;
			uint32 target_nodes_with_current_mesh = 0;
			uint32 target_nodes_with_gpu_mesh = 0;
			uint32 target_nodes_with_material_ranges = 0;
			uint32 expanded_target_nodes = 0;
			drawTerrainNode(mesh_octree_planet_render, *planet, body, tree.begin(), drawn_meshes_by_depth,
				expanded_target_nodes, target_nodes_by_base_depth,
				target_nodes_with_current_mesh, target_nodes_with_gpu_mesh,
				target_nodes_with_material_ranges, visited_nodes_by_depth);
			static uint32 last_render_diagnostics_timestamp_ms = 0;
			const uint32 now = danikk_engine::getMsTimestamp();
			if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics
				&& (last_render_diagnostics_timestamp_ms == 0
					|| now - last_render_diagnostics_timestamp_ms >= 1000))
			{
				last_render_diagnostics_timestamp_ms = now;
				uint32 visited_parent_nodes = 0;
				for(uint32 depth = 0; depth < 256; ++depth)
				{
					if(depth < mesh_octree_planet_render.target_depths.base)
					{
						visited_parent_nodes += visited_nodes_by_depth[depth];
					}
				}
				danikk_framework::formatLogInfo(
					"Planet terrain draw: planet=% target_depth=% finest_depth=% target_aabb=% target_current=% target_gpu_mesh=% target_material_ranges=% drawn_target=% drawn_finest=% expanded_target=%",
					mesh_octree_planet_render.planet_id, mesh_octree_planet_render.target_depths.base,
					mesh_octree_planet_render.target_depths.finest_render, target_nodes_by_base_depth,
					target_nodes_with_current_mesh, target_nodes_with_gpu_mesh,
					target_nodes_with_material_ranges,
					drawn_meshes_by_depth[mesh_octree_planet_render.target_depths.base],
					drawn_meshes_by_depth[mesh_octree_planet_render.target_depths.finest_render],
					expanded_target_nodes);
				danikk_framework::formatLogInfo(
					"Planet terrain traversal: planet=% visited_target=% visited_parent_nodes=% expanded_target=%",
					mesh_octree_planet_render.planet_id, visited_nodes_by_depth[mesh_octree_planet_render.target_depths.base],
					visited_parent_nodes, expanded_target_nodes);
				danikk_framework::formatLogInfo(
					"Planet terrain draw camera: planet=% world_position=%/%/% local_position=%/%/% height=% m",
					mesh_octree_planet_render.planet_id, camera_position.x, camera_position.y, camera_position.z,
					mesh_octree_planet_render.planet_camera_position.x, mesh_octree_planet_render.planet_camera_position.y,
					mesh_octree_planet_render.planet_camera_position.z, mesh_octree_planet_render.planet_camera_height);
			}
		}
	}

	/** @brief Draws planet terrain in far and near depth ranges when the planet exceeds camera range. */
	void MeshOctreePlanetRenderSystem::renderPlanetTerrainMeshes()
	{
		CameraSystem& camera = world.getCameraSystem();
		PlanetSystem& planet_system = world.getPlanetSystem();
		camera.validateBinding();

		camera.setProjectionMode(CameraProjectionMode::near_clip, camera.near_clip_distance, camera.far_clip_distance);

		const glm::dvec3 camera_position = camera.getWorldPosition();

		double far_render_distance;
		double closest_planet_surface_distance;
		planet_system.updateRenderDistances(camera_position, camera.far_clip_distance, far_render_distance, closest_planet_surface_distance);
		static_asset_collection.planet_terrain_shader.use();
		setFloatUniform(terrain_transition_mask_location, 0.0f);
		camera.applyViewMatrix();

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
			drawTerrainMeshes();
			camera.setProjectionMode(CameraProjectionMode::near_clip, camera.near_clip_distance, camera.far_clip_distance);
			camera.applyProjection();
			setDepthRange(0.0f, 0.5f);
			drawTerrainMeshes();
		}
		else
		{
			camera.applyProjection();
			setDepthRange(0.0f, 1.0f);
			drawTerrainMeshes();
		}

		static_asset_collection.base3d_shader.use();
		camera.setProjectionMode(CameraProjectionMode::near_clip, camera.near_clip_distance, camera.far_clip_distance);
		camera.applyProjection();
		camera.applyViewMatrix();
	}
}

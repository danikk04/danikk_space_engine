#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/internal.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/system.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/world.h>
#include <danikk_framework/log.h>

#include <utility>

namespace danikk_space_engine
{
	void MeshOctreePlanetRenderSystem::acceptGeneratedTerrainNodeMesh(const MeshGenerationJob& job)
	{
		if(job.source != MeshGenerationSource::planet_terrain_node)
		{
			return;
		}
		PlanetData* planet = world.getPlanetSystem().findPlanet(job.planet_id);
		if(planet == nullptr)
		{
			if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
			{
				danikk_framework::formatLogInfo("Planet terrain result rejected: reason=missing_planet planet=% node=% depth=%",
					job.planet_id, job.terrain_node_index, job.terrain_node_depth);
			}
			return;
		}
		PlanetRenderData* render_data = findPlanetRenderData(job.planet_id);
		if(render_data == nullptr
			|| render_data->runtime_generation_id != job.planet_render_generation_id)
		{
			if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
			{
				danikk_framework::formatLogInfo("Planet terrain result rejected: reason=stale_render_data planet=% node=% depth=% job_runtime=% current_runtime=%",
					job.planet_id, job.terrain_node_index, job.terrain_node_depth,
					job.planet_render_generation_id,
					render_data == nullptr ? uint64(0) : render_data->runtime_generation_id);
			}
			return;
		}
		if(!render_data->terrain_tree.nodes.isOccupied(job.terrain_node_index))
		{
			if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
			{
				danikk_framework::formatLogInfo("Planet terrain result rejected: reason=missing_node planet=% node=% depth=% nodes=%",
					job.planet_id, job.terrain_node_index, job.terrain_node_depth,
					render_data->terrain_tree.nodes.size());
			}
			return;
		}
		PlanetTerrainNode& node = render_data->terrain_tree.nodes[job.terrain_node_index];
		if(node.generation_id != job.terrain_node_generation_id)
		{
			if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
			{
				danikk_framework::formatLogInfo("Planet terrain result rejected: reason=stale_node planet=% node=% depth=% job_generation=% current_generation=%",
					job.planet_id, job.terrain_node_index, job.terrain_node_depth,
					job.terrain_node_generation_id, node.generation_id);
			}
			return;
		}
		if(planet->terrain_revision != job.terrain_revision)
		{
			if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
			{
				danikk_framework::formatLogInfo("Planet terrain result rejected: reason=stale_terrain planet=% node=% job_revision=% current_revision=%",
					job.planet_id, job.terrain_node_index, job.terrain_revision,
					planet->terrain_revision);
			}
			return;
		}
		if(job.planet_mesh_generator != settings.planet_mesh_generator)
		{
			if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
			{
				danikk_framework::formatLogInfo("Planet terrain result rejected: reason=stale_generator planet=% node=% job_generator=% current_generator=%",
					job.planet_id, job.terrain_node_index,
					static_cast<uint32>(job.planet_mesh_generator),
					static_cast<uint32>(settings.planet_mesh_generator));
			}
			return;
		}
		node.mesh_position = job.node_minimum;
		// Build into a separate GPU mesh so the currently visible buffers remain
		// intact until the replacement has been uploaded completely.
		MeshRenderData replacement;
		createMeshRenderData(replacement,
			job.point_positions.data(), job.point_positions.size(),
			job.triangle_point_indices.data(), job.triangle_point_indices.size(),
			job.triangle_material_ids.data(), job.triangle_material_ids.size());

		MeshRenderData previous;
		previous.mesh = node.mesh.mesh;
		previous.material_ranges = std::move(node.mesh.material_ranges);
		node.mesh.mesh = replacement.mesh;
		replacement.mesh = nullptr;
		node.mesh.material_ranges = std::move(replacement.material_ranges);
		destroyMeshRenderData(previous);
		for(uint8 face = 0; face < 6; ++face)
		{
			const auto& [positions, indices, materials] = job.transition_geometry[face];
			MeshRenderData& transition = node.transition_meshes[face];
			destroyMeshRenderData(transition);
			if(!indices.empty())
			{
				createMeshRenderData(transition, positions.data(), positions.size(), indices.data(), indices.size(), materials.data(), materials.size());
			}
		}

		node.mesh_revision = job.terrain_revision;
		node.mesh_generated = true;
		node.mesh_generator = job.planet_mesh_generator;
		node.last_used_timestamp_ms = danikk_engine::getMsTimestamp();
		if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
		{
			uint32 void_material_triangles = 0;
			uint32 valid_material_triangles = 0;
			uint32 invalid_material_triangles = 0;
			for(MaterialId material_id : job.triangle_material_ids)
			{
				if(material_id == default_materials::void_material)
				{
					void_material_triangles++;
				}
				else if(material_id < getMaterialCount())
				{
					valid_material_triangles++;
				}
				else
				{
					invalid_material_triangles++;
				}
			}
			danikk_framework::formatLogInfo(
				"Planet terrain result accepted: planet=% node=% depth=% vertices=% triangles=% void_material_triangles=% valid_material_triangles=% invalid_material_triangles=% material_ranges=% revision=%",
				planet->id, job.terrain_node_index, job.terrain_node_depth,
				job.point_positions.size(), job.triangle_point_indices.size() / 3,
				void_material_triangles, valid_material_triangles, invalid_material_triangles,
				node.mesh.material_ranges.size(),
				job.terrain_revision);
		}
	}
}

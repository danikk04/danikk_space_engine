#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/system/system.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	void PlanetRenderSystem::evictCachedMeshes(PlanetRenderData& render_data,
		const glm::dvec3& camera_position)
	{
		DSE_WATCH();
		PlanetTerrainTree& tree = render_data.terrain_tree;
		constexpr size_t maximum_cached_meshes_per_level = 1024;
		DynamicArray<size_t> cached_meshes_per_level(tree.maximum_depth + 1, 0);
		size_t cached_mesh_count = 0;
		uint64 evicted_mesh_count = 0;
		for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end(); ++iterator)
		{
			const PlanetTerrainNode& node = tree.nodes[*iterator];
			if(node.mesh.mesh == nullptr) continue;
			cached_meshes_per_level[iterator.depth()]++;
			cached_mesh_count++;
		}

		for(uint8 level = 0; level <= tree.maximum_depth; ++level)
		{
			while(cached_meshes_per_level[level] > maximum_cached_meshes_per_level)
			{
				PlanetTerrainNodeId eviction_id = PlanetTerrainTree::invalid_node;
				double farthest_distance_squared = -1.0;
				for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end(); ++iterator)
				{
					const PlanetTerrainNodeId node_id = *iterator;
					if(iterator.depth() != level) continue;
					const PlanetTerrainNode& node = tree.nodes[node_id];
					if(node.render_active || node.generation_pending
						|| node.mesh.mesh == nullptr) continue;
					const glm::dvec3 offset = node.center - camera_position;
					const double distance_squared = glm::dot(offset, offset);
					if(distance_squared <= farthest_distance_squared) continue;
					farthest_distance_squared = distance_squared;
					eviction_id = node_id;
				}
				if(eviction_id == PlanetTerrainTree::invalid_node) break;
				PlanetTerrainNode& node = tree.nodes[eviction_id];
				destroyMeshRenderData(node.mesh);
				world.getTelemetrySystem().mesh_generation_telemetry.recordMeshDeletion(
					MeshDeletionReason::cache_capacity);
				node.mesh_revision = 0;
				node.mesh_generated = false;
				cached_meshes_per_level[level]--;
				cached_mesh_count--;
				evicted_mesh_count++;
			}
		}
		world.getTelemetrySystem().mesh_generation_telemetry.recordPlanetMeshEviction(evicted_mesh_count);
		uint64 active_mesh_count = 0;
		for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end(); ++iterator)
		{
			const PlanetTerrainNode& node = tree.nodes[*iterator];
			if(node.render_active && node.mesh.mesh != nullptr) active_mesh_count++;
		}
		world.getTelemetrySystem().mesh_generation_telemetry.recordPlanetTerrainCache(cached_mesh_count,
			active_mesh_count,
			(maximum_cached_meshes_per_level * (tree.maximum_depth + 1)));
	}
}

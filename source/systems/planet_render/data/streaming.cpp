#include <cmath>

#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/data/data.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	PlanetRenderData::PlanetRenderData(const PlanetData& planet,
		const PlanetSettings& settings, uint64 runtime_generation_id)
		: planet_id(planet.id), runtime_generation_id(runtime_generation_id),
		  terrain_tree_revision(planet.terrain_revision), terrain_tree(settings)
	{
	}

	void PlanetRenderData::destroyTerrainTree(MeshGenerationTelemetry& telemetry,
		MeshDeletionReason reason)
	{
		DSE_WATCH();
		for(PlanetTerrainTree::Iterator iterator = terrain_tree.begin(); iterator != terrain_tree.end(); ++iterator)
		{
			PlanetTerrainNode& node = terrain_tree.nodes[*iterator];
			if(node.mesh.mesh == nullptr)
			{
				continue;
			}
			destroyMeshRenderData(node.mesh);
			telemetry.recordMeshDeletion(reason);
		}
		terrain_tree.clear();
	}

	void PlanetRenderData::applyTerrainChangesToTree(const PlanetData& planet,
		MeshGenerationTelemetry& telemetry)
	{
		DSE_WATCH();
		PlanetTerrainTree& tree = terrain_tree;
		if(tree.root_index == PlanetTerrainTree::invalid_node_index)
		{
			tree.createRoot();
		}

		if(terrain_tree_revision != planet.terrain_revision)
		{
			for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end(); ++iterator)
			{
				PlanetTerrainNode& node = tree.nodes[*iterator];
				node.generation_pending = false;
				node.pending_terrain_revision = 0;
				node.pending_node_generation_id = 0;
				bool dirty = pending_terrain_dirty_regions.empty();
				for(const PlanetTerrainDirtyRegion& region : pending_terrain_dirty_regions)
				{
					if(!node.intersectsSphere(iterator.center(), region.center, region.radius,
						tree.getNodeHalfExtent(iterator.depth())))
					{
						continue;
					}
					dirty = true;
					break;
				}
				if(dirty)
				{
					node.mesh_revision = 0;
					node.mesh_generated = false;
					node.generation_id = tree.next_node_generation_id++;
					if(tree.next_node_generation_id == 0)
					{
						tree.next_node_generation_id++;
					}
				}
				else if(node.mesh_generated)
				{
					node.mesh_revision = planet.terrain_revision;
				}
			}
			pending_terrain_dirty_regions.clear();
			terrain_tree_revision = planet.terrain_revision;
		}

		if(tree.nodes.size() + 8192 <= PlanetTerrainTree::maximum_node_count)
		{
			return;
		}
		for(PlanetTerrainTree::Iterator iterator = tree.begin(); iterator != tree.end(); ++iterator)
		{
			PlanetTerrainNode& node = tree.nodes[*iterator];
			if(node.mesh.mesh == nullptr)
			{
				continue;
			}
			destroyMeshRenderData(node.mesh);
			telemetry.recordMeshDeletion(MeshDeletionReason::tree_node_limit);
		}
		tree.clear();
		tree.createRoot();
	}

	void PlanetRenderData::updateTerrainStreaming(const PlanetData& planet,
		const glm::dvec3& camera_position, double height,
		const PlanetSettings& planet_settings, MeshGenerationTelemetry& telemetry)
	{
		DSE_WATCH();
		applyTerrainChangesToTree(planet, telemetry);
		glm::dvec3 requested_window_minimum;
		glm::dvec3 requested_window_maximum;
		terrain_tree.updateRenderWindow(camera_position, height, planet_settings,
			requested_window_minimum, requested_window_maximum);
		streaming_camera_position = camera_position;
		streaming_height = height;
		render_window_minimum = requested_window_minimum;
		render_window_maximum = requested_window_maximum;
		terrain_streaming_active = true;

		const size_t target_node_count = ensureTerrainCoverageNodes(planet_settings);
		recordDiagnostics(telemetry, target_node_count);
	}
}

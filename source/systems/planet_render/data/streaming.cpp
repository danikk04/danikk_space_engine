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

	void PlanetRenderData::updateTerrainStreaming(const PlanetData& planet,
		const glm::dvec3& camera_position, double height,
		const PlanetSettings& planet_settings, MeshGenerationTelemetry& telemetry)
	{
		DSE_WATCH();
		glm::dvec3 requested_window_minimum;
		glm::dvec3 requested_window_maximum;
		terrain_tree.updateRenderWindow(camera_position, height, planet_settings,
			requested_window_minimum, requested_window_maximum);
		streaming_camera_position = camera_position;
		streaming_height = height;
		render_window_minimum = requested_window_minimum;
		render_window_maximum = requested_window_maximum;
		terrain_streaming_active = true;

		processTerrainNodes(planet, planet_settings, telemetry, true);
	}

	void PlanetRenderData::maintainTerrainCache(const PlanetData& planet,
		const PlanetSettings& planet_settings, MeshGenerationTelemetry& telemetry)
	{
		terrain_streaming_active = false;
		processTerrainNodes(planet, planet_settings, telemetry, false);
	}
}

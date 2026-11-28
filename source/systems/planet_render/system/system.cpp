#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>
#include <danikk_space_engine/systems/planet_render/system/system.h>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	PlanetRenderData* PlanetRenderSystem::findPlanetRenderData(PlanetId planet_id)
	{
		return planet_render_data.get(planet_id);
	}

	const PlanetRenderData* PlanetRenderSystem::findPlanetRenderData(PlanetId planet_id) const
	{
		return planet_render_data.get(planet_id);
	}

	void PlanetRenderSystem::removePlanetRenderData(PlanetId planet_id,
		MeshDeletionReason reason)
	{
		PlanetRenderData* data = planet_render_data.get(planet_id);
		if(data == nullptr)
		{
			return;
		}
		world.getMeshGenerationSystem().cancelPlanetJobs(planet_id);
		data->destroyTerrainTree(world.getTelemetrySystem().mesh_generation_telemetry, reason);
		planet_render_data.erase(planet_id);
	}

	void PlanetRenderSystem::destroyPlanet(PlanetId planet_id)
	{
		removePlanetRenderData(planet_id, MeshDeletionReason::planet_removed);
	}

	void PlanetRenderSystem::markTerrainDirty(PlanetId planet_id,
		const PlanetTerrainDirtyRegion& region)
	{
		PlanetRenderData* data = findPlanetRenderData(planet_id);
		if(data != nullptr)
		{
			data->pending_terrain_dirty_regions.push(region);
		}
	}

	void PlanetRenderSystem::shutdown()
	{
		while(!planet_render_data.empty())
		{
			const PlanetId planet_id = planet_render_data.begin().id();
			removePlanetRenderData(planet_id, MeshDeletionReason::planet_system_shutdown);
		}
	}
}

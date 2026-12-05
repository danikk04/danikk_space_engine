#include <danikk_space_engine/core/verbose.h>
#include <danikk_space_engine/systems/world_action/system.h>
#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_framework/log.h>

#include <danikk_space_engine/systems/raycast/raycast.h>

namespace danikk_space_engine
{
	/**
	 * @brief Applies a six-metre-radius stone fill or terrain cut to a planet hit.
	 * @param action Terrain action; only extrude and erase are recognized.
	 * @param hit Raycast result defining the triangle-centered edit.
	 * @return Empty selection result; misses, non-planet bodies, and unsupported actions do nothing.
	 */
	static WorldActionResult applyTerrainTool(const RaycastHit& hit,
		MaterialId material_id, const char* action_name)
	{
		if(!hit.hit || hit.hit_build_part)
		{
			if constexpr(verbose::terrain_edit_tool)
			{
				danikk_framework::formatLogInfo(
					"Terrain tool ignored hit: hit=% terrain=% build_part=% action=%",
					hit.hit, hit.hit_terrain, hit.hit_build_part, action_name);
			}
			return WorldActionResult();
		}
		const PlanetId planet_id = hit.planet_id;
		if(!getPlanetSystem().isPlanet(planet_id))
		{
			if constexpr(verbose::terrain_edit_tool)
			{
				danikk_framework::formatLogWarning(
					"Terrain tool hit has no valid planet: action=% planet=% body=% terrain=%",
					action_name, planet_id, hit.body_id, hit.hit_terrain);
			}
			return WorldActionResult();
		}
		const bool applied = getPlanetSystem().editPlanetGround(
			planet_id, hit.position, 6.0, material_id, 0.5f);
		if constexpr(verbose::terrain_edit_tool)
		{
			danikk_framework::formatLogInfo(
				"Terrain edit result: action=% applied=% planet=% position=(%,%,%)",
				action_name, applied, planet_id,
				hit.position.x, hit.position.y, hit.position.z);
		}
		return WorldActionResult();
	}

	WorldActionResult WorldActionSystem::applyTerrainExtrude(const RaycastHit& hit,
		const vec3&, uint8)
	{
		return applyTerrainTool(hit, default_materials::stone, "extrude");
	}

	WorldActionResult WorldActionSystem::applyTerrainErase(const RaycastHit& hit,
		const vec3&, uint8)
	{
		return applyTerrainTool(hit, default_materials::void_material, "erase");
	}
}

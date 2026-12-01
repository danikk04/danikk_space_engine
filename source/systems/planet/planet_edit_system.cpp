#include <cmath>
#include <danikk_framework/log.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/scalar_field_planet_render/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/save/system.h>

namespace danikk_space_engine
{
	bool PlanetSystem::removePlanetTerrainEdit(PlanetId planet_id, PlanetTerrainEditId edit_id)
	{
		PlanetData* planet = findPlanet(planet_id);
		if(planet == nullptr) return false;
		if(!planet->terrain_edits.pool->isActive(edit_id)) return false;
		const PlanetTerrainEdit& edit = (*planet->terrain_edits.pool)[edit_id];
		const PlanetTerrainDirtyRegion dirty_region{edit.getCenter(), edit.getRadius()};
		if(!planet->terrain_edits.remove(edit_id)) return false;
		planet->terrain_revision++;
		if(planet->terrain_revision == 0) planet->terrain_revision++;
		world.getScalarFieldPlanetRenderSystem().markTerrainDirty(planet_id, dirty_region);
		world.getSaveSystem().savePlanetTerrainEdits(planet_id);
		return true;
	}
	bool PlanetSystem::editPlanetGround(PlanetId planet_id, const glm::dvec3& position,
		double radius, MaterialId material_id, double force)
	{
		constexpr bool enable_terrain_edit_system_logs = true;
		if(!std::isfinite(position.x) || !std::isfinite(position.y) || !std::isfinite(position.z)
			|| !std::isfinite(radius) || radius <= 0.0 || !std::isfinite(force) || force < 0.0 || force > 1.0
			|| (material_id != default_materials::void_material && material_id >= getMaterialCount()))
		{
			if constexpr(enable_terrain_edit_system_logs)
				danikk_framework::formatLogWarning(
					"Planet terrain edit rejected: invalid arguments planet=% radius=% material=%",
					planet_id, radius, material_id);
			return false;
		}
		PlanetData* planet = findPlanet(planet_id);
		if(planet == nullptr)
		{
			if constexpr(enable_terrain_edit_system_logs)
				danikk_framework::formatLogWarning("Planet terrain edit rejected: missing planet=%", planet_id);
			return false;
		}
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet->world_body_id);
		const glm::dvec3 center = glm::conjugate(body.rotation) * (position - body.position);
		if(planet->terrain_edits.append(PlanetTerrainEdit{center, radius, material_id, force})
			== static_cast<PlanetTerrainEditId>(-1))
		{
			if constexpr(enable_terrain_edit_system_logs)
				danikk_framework::formatLogError(
					"Planet terrain edit rejected: octree append failed planet=% center=(%,%,%) radius=%",
					planet_id, center.x, center.y, center.z, radius);
			return false;
		}
		planet->terrain_revision++;
		if(planet->terrain_revision == 0) planet->terrain_revision++;
		const PlanetTerrainDirtyRegion dirty_region{center, radius};
		world.getScalarFieldPlanetRenderSystem().markTerrainDirty(planet_id, dirty_region);
		if constexpr(enable_terrain_edit_system_logs)
			danikk_framework::formatLogInfo(
				"Planet terrain edit accepted: planet=% revision=% center=(%,%,%) radius=% force=% material=%",
				planet_id, planet->terrain_revision, center.x, center.y, center.z, radius, force, material_id);
		world.getSaveSystem().savePlanetTerrainEdits(planet_id);
		return true;
	}
}

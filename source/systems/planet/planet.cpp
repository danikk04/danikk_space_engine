#include <cmath>
#include <limits>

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
	namespace
	{
		const PlanetSettings planet_settings[planet_settings_ids::count] =
		{
			{
				.system_name = "earth",
				.radius = 6371000.0,
				.core_radius = 3480000.0,
				.surface_gravity = 9.8,
				.atmosphere_color = glm::vec3(0.2f, 0.4f, 0.8f),
				.atmosphere_height = 100000.0,
				.noise_seed = 0,
				.terrain_noise_reference_radius = 6371000.0,
				.maximum_terrain_relief = 24000.0,
				.earth_noise_salts = {
					.continents = 0x243F6A8885A308D3ull,
					.continental_regions = 0x13198A2E03707344ull,
					.coastline = 0x9E3779B97F4A7C15ull,
					.mountain_mask = 0x94D049BB133111EBull,
					.mountain_ridges = 0xA4093822299F31D0ull,
					.mountain_foothills = 0x082EFA98EC4E6C89ull,
					.surface_detail_coarse = 0x452821E638D01377ull,
					.surface_detail_medium = 0xBE5466CF34E90C6Cull,
					.surface_detail_fine = 0x3F84D5B5B5470917ull
				}
			},
			{
				.system_name = "test",
				.radius = 1000.0,
				.core_radius = 546.2,
				.surface_gravity = 9.8,
				.atmosphere_color = glm::vec3(0.2f, 0.4f, 0.8f),
				.atmosphere_height = 1000.0,
				.noise_seed = 1,
				.terrain_noise_reference_radius = 6371000.0,
				.maximum_terrain_relief = 24000.0,
				.earth_noise_salts = {
					.continents = 0x243F6A8885A308D3ull,
					.continental_regions = 0x13198A2E03707344ull,
					.coastline = 0x9E3779B97F4A7C15ull,
					.mountain_mask = 0x94D049BB133111EBull,
					.mountain_ridges = 0xA4093822299F31D0ull,
					.mountain_foothills = 0x082EFA98EC4E6C89ull,
					.surface_detail_coarse = 0x452821E638D01377ull,
					.surface_detail_medium = 0xBE5466CF34E90C6Cull,
					.surface_detail_fine = 0x3F84D5B5B5470917ull
				}
			}
		};

	}

	void PlanetSystem::init()
	{
		danikk_framework::formatLogInfo("Init PlanetSystem");
	}

	void PlanetSystem::shutdown()
	{
		danikk_framework::formatLogInfo("Shutdown PlanetSystem");
	}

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

	const PlanetSettings& PlanetSystem::getPlanetSettings(PlanetSettingsId id)
	{
		if(id >= planet_settings_ids::count)
			danikk_engine::formatFatalError("Invalid planet settings ID %", id);
		return planet_settings[id];
	}

	PlanetData& PlanetSystem::createPlanet(PlanetSettingsId settings_id,
		WorldBodyId world_body_id)
	{
		if(!world.getWorldBodySystem().isWorldBodyActive(world_body_id))
			danikk_engine::formatFatalError("Cannot attach a planet to inactive WorldBody %", world_body_id);
		if(findPlanetByWorldBodyId(world_body_id) != nullptr)
			danikk_engine::formatFatalError("WorldBody % already owns a planet", world_body_id);
		getPlanetSettings(settings_id);
		PlanetId planet_id = 1;
		while(planet_id <= 64 && planets.get(planet_id) != nullptr) ++planet_id;
		if(planet_id > 64) danikk_engine::formatFatalError("Cannot create planet: SparsePool64 is full");
		PlanetData* planet = planets.emplace(planet_id, settings_id);
		if(planet == nullptr) danikk_engine::formatFatalError("Cannot allocate PlanetData for ID %", planet_id);
		planet->id = planet_id;
		planet->world_body_id = world_body_id;
		world.getSaveSystem().loadPlanetTerrainEdits(planet_id);
		return *planet;
	}

	void PlanetSystem::destroyPlanet(PlanetId planet_id)
	{
		if(planets.get(planet_id) == nullptr) return;
		world.getScalarFieldPlanetRenderSystem().forgetPlanet(planet_id);
		planets.erase(planet_id);
	}

	bool PlanetSystem::isPlanet(PlanetId planet_id) const
	{
		return findPlanet(planet_id) != nullptr;
	}

	PlanetData* PlanetSystem::findPlanet(PlanetId planet_id)
	{
		return planets.get(planet_id);
	}

	const PlanetData* PlanetSystem::findPlanet(PlanetId planet_id) const
	{
		return planets.get(planet_id);
	}

	PlanetData* PlanetSystem::findPlanetByWorldBodyId(WorldBodyId world_body_id)
	{
		for(PlanetData& planet : planets)
			if(planet.world_body_id == world_body_id) return &planet;
		return nullptr;
	}

	const PlanetData* PlanetSystem::findPlanetByWorldBodyId(WorldBodyId world_body_id) const
	{
		for(const PlanetData& planet : planets)
			if(planet.world_body_id == world_body_id) return &planet;
		return nullptr;
	}

	bool PlanetSystem::isPlanetWorldBody(WorldBodyId world_body_id) const
	{
		return findPlanetByWorldBodyId(world_body_id) != nullptr;
	}

	void PlanetSystem::destroyPlanetForWorldBody(WorldBodyId world_body_id)
	{
		for(const PlanetData& planet : planets)
			if(planet.world_body_id == world_body_id)
			{
				destroyPlanet(planet.id);
				return;
			}
	}

	PlanetData& PlanetSystem::getPlanet(PlanetId planet_id)
	{
		PlanetData* planet = findPlanet(planet_id);
		if(planet == nullptr) danikk_engine::formatFatalError("Planet % is not registered", planet_id);
		return *planet;
	}

	const PlanetData& PlanetSystem::getPlanet(PlanetId planet_id) const
	{
		const PlanetData* planet = findPlanet(planet_id);
		if(planet == nullptr) danikk_engine::formatFatalError("Planet % is not registered", planet_id);
		return *planet;
	}

	glm::vec3 PlanetSystem::getAtmosphereBackgroundColor(const glm::dvec3& world_position) const
	{
		const PlanetData* nearest_planet = nullptr;
		double nearest_surface_distance = std::numeric_limits<double>::max();
		double nearest_surface_height = 0.0;
		const PlanetSettings* nearest_settings = nullptr;
		for(const PlanetData& planet : planets)
		{
			const PlanetSettings& settings = getPlanetSettings(planet.settings_id);
			if(settings.atmosphere_height <= 0.0) continue;
			const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet.world_body_id);
			const glm::dvec3 planet_position = glm::conjugate(body.rotation)
				* (world_position - body.position);
			const double surface_height = getPlanetHeightAboveSurface(planet.id, planet_position);
			const double surface_distance = std::abs(surface_height);
			if(surface_distance >= nearest_surface_distance) continue;
			nearest_surface_distance = surface_distance;
			nearest_surface_height = surface_height;
			nearest_planet = &planet;
			nearest_settings = &settings;
		}
		if(nearest_planet == nullptr || nearest_settings == nullptr || nearest_surface_height < 0.0)
			return glm::vec3(0.0f);

		const double atmosphere_factor = 1.0 - glm::smoothstep(
			0.0, nearest_settings->atmosphere_height, nearest_surface_height);
		return nearest_settings->atmosphere_color * static_cast<float>(atmosphere_factor);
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

#include <cmath>
#include <limits>
#include <danikk_framework/log.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/scalar_field_planet_render/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/save/system.h>

namespace danikk_space_engine
{
	void PlanetSystem::init()
	{
		danikk_framework::formatLogInfo("Init PlanetSystem");
	}

	void PlanetSystem::shutdown()
	{
		danikk_framework::formatLogInfo("Shutdown PlanetSystem");
	}

	PlanetData& PlanetSystem::createPlanet(PlanetSettingsId settings_id,
		WorldBodyId world_body_id)
	{
		if(!getWorldBodySystem().isWorldBodyActive(world_body_id))
			danikk_space_engine::formatFatalError("Cannot attach a planet to inactive WorldBody %", world_body_id);
		if(findPlanetByWorldBodyId(world_body_id) != nullptr)
			danikk_space_engine::formatFatalError("WorldBody % already owns a planet", world_body_id);
		getPlanetSettings(settings_id);
		PlanetId planet_id = 1;
		while(planet_id <= 64 && planets.get(planet_id) != nullptr) ++planet_id;
		if(planet_id > 64) danikk_space_engine::formatFatalError("Cannot create planet: SparsePool64 is full");
		PlanetData* planet = planets.emplace(planet_id, settings_id);
		if(planet == nullptr) danikk_space_engine::formatFatalError("Cannot allocate PlanetData for ID %", planet_id);
		planet->id = planet_id;
		planet->world_body_id = world_body_id;
		getSaveSystem().loadPlanetTerrainEdits(planet_id);
		return *planet;
	}

	void PlanetSystem::destroyPlanet(PlanetId planet_id)
	{
		if(planets.get(planet_id) == nullptr) return;
		getScalarFieldPlanetRenderSystem().forgetPlanet(planet_id);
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
		if(planet == nullptr) danikk_space_engine::formatFatalError("Planet % is not registered", planet_id);
		return *planet;
	}

	const PlanetData& PlanetSystem::getPlanet(PlanetId planet_id) const
	{
		const PlanetData* planet = findPlanet(planet_id);
		if(planet == nullptr) danikk_space_engine::formatFatalError("Planet % is not registered", planet_id);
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
			const WorldBody& body = getWorldBodySystem().getWorldBody(planet.world_body_id);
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

	PlanetSystem& getPlanetSystem() { static PlanetSystem system; return system; }
}

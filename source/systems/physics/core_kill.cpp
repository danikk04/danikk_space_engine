#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/physics/physics.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/physics/internal.h>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/build_object/system.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr double planet_core_death_radius = 5.0;
		constexpr double planet_core_death_radius_squared =
			planet_core_death_radius * planet_core_death_radius;

		/**
		 * @brief Stores a planetary core center for body removal.
		 */
		struct PlanetCoreTarget
		{
			glm::dvec3 center;
		};

		/**
		 * @brief Tests a position against the fixed five-metre exclusion sphere of each planet.
		 * @param position World-space position to test.
		 * @param planets Snapshot of planetary core centers.
		 * @return True when squared distance to any center is strictly less than 25 m².
		 */
		bool isInsideAnyPlanetCore(const glm::dvec3& position,
			const DynamicArray<PlanetCoreTarget>& planets)
		{
			for(const PlanetCoreTarget& planet : planets)
			{
				const glm::dvec3 offset = position - planet.center;
				if(glm::dot(offset, offset) < planet_core_death_radius_squared) return true;
			}
			return false;
		}

	}

	/** @brief Destroys loaded non-planet bodies whose origins enter a planet core. */
	void PhysicsSystem::destroyEntitiesInsidePlanetCore()
	{
		PROFILER_WATCH();
		DynamicArray<PlanetCoreTarget> planets;
		const DynamicArray<WorldBodyId> world_body_ids(world.getWorldBodySystem().getUsedWorldBodyIds());
		for(const PlanetData& planet : world.getPlanetSystem().getPlanets())
			planets.push(PlanetCoreTarget{
				world.getWorldBodySystem().getWorldBody(planet.world_body_id).position});
		if(planets.size() == 0) return;

		DynamicArray<WorldBodyId> bodies_to_destroy;
		for(WorldBodyId body_id : world_body_ids)
		{
			if(!world.getWorldBodySystem().isWorldBodyActive(body_id)) continue;
			const WorldBody& body = world.getWorldBodySystem().getWorldBody(body_id);
			const BuildObjectId object_id = world.getBuildObjectSystem().findBuildObjectId(body_id);
			const bool has_build_parts = object_id != static_cast<BuildObjectId>(-1)
				&& world.getBuildObjectSystem().getBuildObject(object_id).build_part_ids.size() > 0;
			if(world.getPlanetSystem().isPlanetWorldBody(body_id)
				|| (!has_build_parts && body.collision_radius <= 0.0))
			{
				continue;
			}
			if(isInsideAnyPlanetCore(body.position, planets)) bodies_to_destroy.push(body_id);
		}
		for(WorldBodyId body_id : bodies_to_destroy)
		{
			world.getWorldBodySystem().destroyWorldBody(body_id);
		}
	}
}

#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/systems/physics/physics.h>
#include <danikk_framework/log.h>

namespace danikk_space_engine
{
	void PhysicsSystem::init() { danikk_framework::formatLogInfo("Init PhysicsSystem"); }
	void PhysicsSystem::shutdown() { danikk_framework::formatLogInfo("Shutdown PhysicsSystem"); }

	/**
	 * @brief Executes the physics stages in their fixed per-tick order.
	 * Runs integration, core removal, planet contacts, body-to-body contacts,
	 * and human separation. Since core removal follows integration, bodies and
	 * bodies that cross the exclusion radius are released before contact
	 * resolution in this tick.
	 */
	void PhysicsSystem::tick()
	{
		PROFILER_WATCH();
		integrateMotion();
		destroyEntitiesInsidePlanetCore();
		resolvePlanetCollisions();
		resolveBodyCollisions();
		resolveHumanCollisions();
	}

	PhysicsSystem& getPhysicsSystem() { static PhysicsSystem system; return system; }
}

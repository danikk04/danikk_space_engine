#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/human/system.h>
#include <danikk_space_engine/systems/bullet/system.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/build_object/system.h>
#include <danikk_space_engine/systems/build_part/system.h>

namespace danikk_space_engine
{
	/** @copydoc WorldBodySystem::destroyWorldBody */
	void WorldBodySystem::destroyWorldBody(WorldBodyId id)
	{
		if(!isWorldBodyActive(id)) return;
		getBuildObjectSystem().destroyBuildObjectForWorldBody(id);
		getHumanSystem().destroyWorldBodyHumans(id);
		getBulletSystem().destroyWorldBodyBullets(id);
		getPlanetSystem().destroyPlanetForWorldBody(id);
		world_bodies.erase(id);
	}

	/** @copydoc WorldBodySystem::destroyAllWorldBodies */
	void WorldBodySystem::destroyAllWorldBodies()
	{
		for(WorldBodyId id = findActiveWorldBodyId(); id != UINT32_MAX; id = findActiveWorldBodyId(id + 1))
		{
			destroyWorldBody(id);
		}
	}

	/** @copydoc WorldBodySystem::clear */
	void WorldBodySystem::clear()
	{
		for(WorldBodyId id = findActiveWorldBodyId(); id != UINT32_MAX; id = findActiveWorldBodyId(id + 1))
		{
			getPlanetSystem().destroyPlanetForWorldBody(id);
		}
		for(WorldBodyId id = findActiveWorldBodyId(); id != UINT32_MAX; id = findActiveWorldBodyId(id + 1))
		{
			getBuildObjectSystem().destroyBuildObjectForWorldBody(id);
		}
		getBulletSystem().clear();
		world_bodies.clear();
	}

	void WorldBodySystem::init()
	{
		destroyAllWorldBodies();
	}

	void WorldBodySystem::shutdown()
	{
		destroyAllWorldBodies();
		getBulletSystem().clear();
		world_bodies = {};
	}
}

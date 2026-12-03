#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/human/system.h>
#include <danikk_space_engine/systems/bullet/system.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/build_object/system.h>
#include <danikk_space_engine/systems/build_part/system.h>

namespace danikk_space_engine
{
	namespace
	{
		/** @brief Clears each supplied pool while retaining its allocated capacity. */
		template<typename... pool_t>
		void clearPools(pool_t&... pools) { (pools.clear(), ...); }

		/** @brief Releases the backing storage of each supplied pool. */
		template<typename... pool_t>
		void releasePools(pool_t&... pools) { (pools.releaseMemory(), ...); }

	}

	/** @copydoc WorldBodySystem::destroyWorldBody */
	void WorldBodySystem::destroyWorldBody(WorldBodyId id)
	{
		if(!isWorldBodyActive(id)) return;
		getBuildObjectSystem().destroyBuildObjectForWorldBody(id);
		getHumanSystem().destroyWorldBodyHumans(id);
		getBulletSystem().destroyWorldBodyBullets(id);
		getPlanetSystem().destroyPlanetForWorldBody(id);
		world_bodies.free(id);
	}

	/** @copydoc WorldBodySystem::destroyAllWorldBodies */
	void WorldBodySystem::destroyAllWorldBodies()
	{
		while(world_bodies.usedIds().size() > 0)
		{
			const DynamicArray<WorldBodyId>& body_ids = world_bodies.usedIds();
			destroyWorldBody(body_ids[body_ids.size() - 1]);
		}
	}

	/** @copydoc WorldBodySystem::clear */
	void WorldBodySystem::clear()
	{
		for(WorldBodyId id : world_bodies.usedIds())
			getPlanetSystem().destroyPlanetForWorldBody(id);
		for(WorldBodyId id : world_bodies.usedIds())
			getBuildObjectSystem().destroyBuildObjectForWorldBody(id);
		getBulletSystem().clear();
		clearPools(world_bodies);
	}

	void WorldBodySystem::init()
	{
		destroyAllWorldBodies();
	}

	void WorldBodySystem::shutdown()
	{
		destroyAllWorldBodies();
		getBulletSystem().clear();
		releasePools(world_bodies);
	}
}

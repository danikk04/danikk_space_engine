#pragma once

#include <danikk_space_engine/fwd.h>
#include <danikk_space_engine/resource_pool.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	/** @brief Owns WorldBody instances and coordinates their lifecycle operations. */
	class WorldBodySystem
	{
		/** @brief World whose planet, build-object, and entity state is coordinated during body removal. */
		World& world;
		/** @brief Stable-ID pool for positioned WorldBody resources. */
		WorldResourcePool<WorldBody, WorldBodyId> world_bodies{"WorldBody"};

	public:
		/** @brief Binds body lifecycle operations to their owning World. */
		explicit WorldBodySystem(World& world) : world(world) {}
		/** @brief Destroys bodies left from the previous world. */
		void init();
		/** @brief Destroys active bodies and releases the pool. */
		void shutdown();
		/** @brief Creates a default WorldBody and returns its ID. */
		WorldBodyId createWorldBody();
		/** @brief Destroys a body's humans, planet, build objects, projectiles, and resource. */
		void destroyWorldBody(WorldBodyId id);
		/** @brief Destroys every active body together with its owned and attached data. */
		void destroyAllWorldBodies();
		/** @brief Checks whether a WorldBody ID is active. */
		bool isWorldBodyActive(WorldBodyId id) const;
		/** @brief Returns active WorldBody IDs; invalidated by pool mutations. */
		const DynamicArray<WorldBodyId>& getUsedWorldBodyIds() const;
		/** @brief Gets a checked active WorldBody. */
		WorldBody& getWorldBody(WorldBodyId id);
		/** @brief Gets a checked active WorldBody without mutation access. */
		const WorldBody& getWorldBody(WorldBodyId id) const;
		/** @brief Returns allocated WorldBody slots, including reusable slots. */
		size_t getWorldBodySlotCount() const;
		/** @brief Destroys active body resources while retaining capacity. */
		void clear();
	};
}

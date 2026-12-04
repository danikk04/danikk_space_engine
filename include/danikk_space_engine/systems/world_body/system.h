#pragma once

#include <danikk_space_engine/fwd.h>
#include <danikk_framework/dynamic_sparse_array.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	/** @brief Owns WorldBody instances and coordinates their lifecycle operations. */
	class WorldBodySystem
	{
		/** @brief Sparse slots indexed by active WorldBody IDs. */
		danikk_framework::DynamicSparseArray<WorldBody> world_bodies;

	public:
		/** @brief Destroys bodies left from the previous world. */
		void init();
		/** @brief Destroys active bodies and releases its storage. */
		void shutdown();
		/** @brief Creates a default WorldBody and returns its ID. */
		WorldBodyId createWorldBody();
		/** @brief Destroys a body's humans, planet, build objects, projectiles, and resource. */
		void destroyWorldBody(WorldBodyId id);
		/** @brief Destroys every active body together with its owned and attached data. */
		void destroyAllWorldBodies();
		/** @brief Checks whether a WorldBody ID is active. */
		bool isWorldBodyActive(WorldBodyId id) const;
		/** @brief Returns the first active ID at or after first_id, or UINT32_MAX. */
		WorldBodyId findActiveWorldBodyId(WorldBodyId first_id = 0) const;
		/** @brief Gets a checked active WorldBody. */
		WorldBody& getWorldBody(WorldBodyId id);
		/** @brief Gets a checked active WorldBody without mutation access. */
		const WorldBody& getWorldBody(WorldBodyId id) const;
		/** @brief Returns allocated WorldBody slots, including reusable slots. */
		size_t getWorldBodySlotCount() const;
		/** @brief Destroys active body resources while retaining capacity. */
		void clear();
	};

	WorldBodySystem& getWorldBodySystem();
}

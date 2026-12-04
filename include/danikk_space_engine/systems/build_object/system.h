#pragma once

#include <danikk_space_engine/fwd.h>
#include <danikk_framework/dynamic_sparse_array.h>
#include <danikk_space_engine/systems/build_object/data.h>

namespace danikk_space_engine
{
	/** @brief Owns construction metadata that extends selected WorldBodies. */
	class BuildObjectSystem
	{
		danikk_framework::DynamicSparseArray<BuildObject> build_objects;
		/** @brief Direct WorldBodyId-to-BuildObjectId lookup; absent entries use the invalid ID. */
		DynamicArray<BuildObjectId> world_body_to_build_object;

	public:
		void init();
		void shutdown();
		BuildObjectId createBuildObject(WorldBodyId world_body_id);
		void destroyBuildObject(BuildObjectId id);
		void destroyBuildObjectForWorldBody(WorldBodyId world_body_id);
		bool hasBuildObject(WorldBodyId world_body_id) const;
		BuildObjectId findBuildObjectId(WorldBodyId world_body_id) const;
		bool isBuildObjectActive(BuildObjectId id) const;
		BuildObject& getBuildObject(BuildObjectId id);
		const BuildObject& getBuildObject(BuildObjectId id) const;

		BuildObjectId findActiveBuildObjectId(BuildObjectId first_id = 0) const;
		/** @brief Placeholder for Vulkan construction rendering from BuildPart state. */
		void render();
	};

	BuildObjectSystem& getBuildObjectSystem();
}

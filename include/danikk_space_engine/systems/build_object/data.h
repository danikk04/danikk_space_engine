#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	/** @brief Construction data attached one-to-one to a WorldBody. */
	struct BuildObject
	{
		/** @brief WorldBody whose transform defines this object's local frame. */
		WorldBodyId world_body_id = static_cast<WorldBodyId>(-1);
		/** @brief BuildPart IDs owned by this object; IDs are stable while parts are active. */
		DynamicArray<BuildPartId> build_part_ids;
	};
}

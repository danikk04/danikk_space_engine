#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/id.h>
#include <danikk_space_engine/mesh_render_data.h>

namespace danikk_space_engine
{
	/** @brief Construction data attached one-to-one to a WorldBody. */
	struct BuildObject
	{
		/** @brief WorldBody whose transform defines this object's local frame. */
		WorldBodyId world_body_id = static_cast<WorldBodyId>(-1);
		/** @brief BuildPart IDs owned by this object; IDs are stable while parts are active. */
		DynamicArray<BuildPartId> build_part_ids;
		/** @brief Combined BuildPart mesh in the associated WorldBody's local frame. */
		MeshRenderData detail_mesh;
		/** @brief Origin subtracted from generated vertices to preserve float precision. */
		glm::dvec3 detail_mesh_position = glm::dvec3(0.0);
		/** @brief Whether the combined structure mesh needs regeneration. */
		bool detail_mesh_dirty = false;
	};
}

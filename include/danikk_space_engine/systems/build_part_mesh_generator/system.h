#pragma once

#include <danikk_space_engine/fwd.h>

namespace danikk_space_engine
{
	struct BuildObject;

	/** @brief Rebuilds combined BuildObject meshes while the render thread owns the GL context. */
	class BuildPartMeshGenerator
	{
		static void rebuildMesh(const BuildPartSystem& parts, BuildObject& object);

	public:
		/** @brief Rebuilds the nearest dirty BuildObject, at most one per call. */
		static void rebuildNearestDirtyMesh();
	};
}

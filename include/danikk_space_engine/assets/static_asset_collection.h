#pragma once

#include <danikk_space_engine/render/mesh_2d.h>

namespace danikk_space_engine
{
	class StaticAssetCollection;
	StaticAssetCollection& getStaticAssetCollection();

	/** @brief Owns GPU assets whose lifetime spans the running application. */
	class StaticAssetCollection
	{
	public:
		void init();
		void shutdown();

		render::Mesh2D triangle_mesh; 			/** Shared triangle geometry used to verify the 2D mesh pipeline. */

	private:
		friend StaticAssetCollection& getStaticAssetCollection();

		StaticAssetCollection() = default;
		StaticAssetCollection(const StaticAssetCollection&) = delete;
		StaticAssetCollection& operator=(const StaticAssetCollection&) = delete;
	};
}

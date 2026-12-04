#include <danikk_space_engine/assets/static_asset_collection.h>

namespace danikk_space_engine
{
	StaticAssetCollection& getStaticAssetCollection()
	{
		static StaticAssetCollection collection;
		return collection;
	}

	void StaticAssetCollection::init()
	{
		const render::Mesh2DVertex triangle_vertices[3] = {
			{{-0.65f, -0.55f, 0.0f}, {0.0f, 0.0f}},
			{{0.65f, -0.55f, 0.0f}, {1.0f, 0.0f}},
			{{0.0f, 0.65f, 0.0f}, {0.5f, 1.0f}},
		};
		triangle_mesh.init(triangle_vertices, 3);
	}

	void StaticAssetCollection::shutdown()
	{
		triangle_mesh.shutdown();
	}
}

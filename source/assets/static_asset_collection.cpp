#include <danikk_space_engine/assets/static_asset_collection.h>

namespace danikk_space_engine
{
	StaticAssetCollection& getStaticAssetCollection()
	{
		static StaticAssetCollection collection;
		return collection;
	}

	void StaticAssetCollection::load()
	{
		gui_font.load("archive");
	}

	void StaticAssetCollection::shutdown()
	{
		gui_font.shutdown();
	}
}

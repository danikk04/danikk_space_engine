#pragma once

#include <danikk_space_engine/gui/system/font.h>

namespace danikk_space_engine
{
	class StaticAssetCollection;
	StaticAssetCollection& getStaticAssetCollection();

	/** @brief Owns GPU assets whose lifetime spans the running application. */
	class StaticAssetCollection
	{
	public:
		void load();
		void shutdown();

		Font gui_font; 		/** Font atlas used by the GUI renderer. */

	private:
		friend StaticAssetCollection& getStaticAssetCollection();

		StaticAssetCollection() = default;
		StaticAssetCollection(const StaticAssetCollection&) = delete;
		StaticAssetCollection& operator=(const StaticAssetCollection&) = delete;
	};
}

#pragma once

#include <danikk_framework/memory_buffer.h>
#include <danikk_framework/path_buffer.h>

namespace danikk_space_engine
{
	namespace internal
	{
		void initDataManager();

		bool loadDataToBuffer(const char* asset_type, const char* subdir, const char* name, const char* extension, bool is_fatal);

		bool loadDataToBuffer(const char* asset_type, const char* name, const char* extension, bool is_fatal);

		bool loadDataToBuffer(const char* path, bool is_fatal);

		bool loadAssetToBuffer(const char* relative_path);

		extern danikk_framework::MemoryBuffer asset_load_buffer;
		extern danikk_framework::String localpath_buffer;
	}
}

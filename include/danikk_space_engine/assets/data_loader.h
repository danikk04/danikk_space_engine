#pragma once

#include <danikk_framework/memory_buffer.h>
#include <danikk_framework/string.h>

typedef struct zip zip_t;

namespace danikk_space_engine
{
	class DataLoader
	{
	public:
		danikk_framework::String& getPath();
		danikk_framework::MemoryBuffer& getDataBuffer();
		bool loadData();

	private:
		DataLoader();
		~DataLoader();

		danikk_framework::String data_directory;
		zip_t* data_archive = nullptr;
		danikk_framework::String path_buffer;
		danikk_framework::MemoryBuffer data_buffer;

		friend DataLoader& getDataLoader();
	};

	DataLoader& getDataLoader();
}

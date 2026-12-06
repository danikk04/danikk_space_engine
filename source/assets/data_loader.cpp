#include <danikk_framework/memory_buffer.h>
#include <danikk_framework/filestream.h>
#include <danikk_framework/filesystem.h>
#include <danikk_framework/static_string.h>
#include <danikk_framework/cstring_functions.h>
#include <danikk_framework/zip.h>
#include <danikk_framework/memory.h>
#include <danikk_framework/format.h>

#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/core/runtime.h>

namespace danikk_space_engine
{
	using namespace danikk_framework;

	DataLoader::DataLoader()
	{
		String current_path = getExecutableDirectory();
		String archive_path = current_path;
		archive_path += "data.zip";

		int error;
		data_archive = zip_open(archive_path.c_string(), ZIP_RDONLY, &error);
		if(data_archive != nullptr)
		{
			return;
		}
		formatLogWarning("DATAPATH : %", archive_path);

		for(index_t i = 0; i < 3; i++)
		{
			String data_path = current_path;
			data_path += "data/";
			bool data_is_exits = exitsFile(data_path);
			if(data_is_exits)
			{
				formatLogInfo("DATAPATH : %", data_path);
				data_directory = data_path;
				return;
			}
			formatLogWarning("DATAPATH : %", data_path);
			current_path.resize(current_path.size() - 1);
			const size_t parent_slash = current_path.find_last_of('/');
			if(parent_slash == String::npos)
			{
				break;
			}
			current_path.resize(parent_slash + 1);
		}
		danikk_space_engine::fatalError("Cant find data");
	}

	DataLoader::~DataLoader()
	{
		if(data_archive != nullptr)
		{
			zip_close(data_archive);
		}
	}

	DataLoader& getDataLoader()
	{
		static DataLoader data_loader;
		return data_loader;
	}

	String& DataLoader::getPath()
	{
		return path_buffer;
	}

	MemoryBuffer& DataLoader::getDataBuffer()
	{
		return data_buffer;
	}

	bool DataLoader::loadData()
	{
		data_buffer.clear();
		if(data_directory.empty())
		{
			zip_stat_t data_stat;
			zip_stat_init(&data_stat);
			if(zip_stat(data_archive, path_buffer.c_string(), 0, &data_stat) != 0)
			{
				return false;
			}

			zip_file* data_zip_file = zip_fopen(data_archive, path_buffer.c_string(), 0);
			if(data_zip_file == nullptr)
			{
				return false;
			}
			const size_t data_size = data_stat.size;
			data_buffer.resize(data_size);
			const zip_int64_t bytes_read = zip_fread(data_zip_file, data_buffer.data(), data_size);
			zip_fclose(data_zip_file);
			if(bytes_read < 0 || static_cast<zip_uint64_t>(bytes_read) != data_size)
			{
				data_buffer.clear();
				return false;
			}
			return true;
		}

		String resolved_path_string(data_directory.c_string());
		resolved_path_string << path_buffer;
		FileReader reader;
		reader.open(resolved_path_string);
		if(!reader.isOpen())
		{
			formatLogWarning("Cannot load data file: %", resolved_path_string);
			return false;
		}
		data_buffer.resize(reader.size());
		reader.read(data_buffer.data(), data_buffer.size());
		return true;
	}
}

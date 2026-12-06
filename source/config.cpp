#include <danikk_space_engine/config.h>

#include <cstring>

#include <danikk_framework/filesystem.h>
#include <danikk_framework/log.h>

namespace danikk_space_engine
{
	Settings& getSettings()
	{
		static Settings settings;
		return settings;
	}

	Config& getConfig()
	{
		static Config config;
		return config;
	}

	DefaultCameraPosition Settings::getDefaultCameraPosition() const
	{
		return default_camera_position;
	}

	float Settings::getMinimumProfileTimeMs() const
	{
		return minimum_profile_time_ms;
	}

	bool Settings::isVSyncEnabled() const
	{
		return vsync;
	}

	uint32 Settings::getMaxFPS() const
	{
		return max_fps;
	}

	namespace
	{

		/**
		 * @brief Parses the exact `sky` or `ground` token into a camera spawn enum.
		 * @param destination Address of a DefaultCameraPosition field.
		 * @param value Non-null configuration value bytes.
		 * @param value_size Number of bytes in value; no terminator is required.
		 * @return True for one of the two recognized tokens; false leaves the field unchanged.
		 */
		bool parseDefaultCameraPosition(void* destination, const char* value, size_t value_size)
		{
			if(value_size == 3 && std::memcmp(value, "sky", 3) == 0)
			{
				*static_cast<DefaultCameraPosition*>(destination) = DefaultCameraPosition::sky;
				return true;
			}
			if(value_size == 6 && std::memcmp(value, "ground", 6) == 0)
			{
				*static_cast<DefaultCameraPosition*>(destination) = DefaultCameraPosition::ground;
				return true;
			}
			return false;
		}

		// Recognize removed keys so the strict parser still reads settings that follow them.
		bool ignoreRemovedSetting(void*, const char*, size_t)
		{
			return true;
		}

	}

	/**
	 * @brief Resolves settings.cfg beside the executable and binds all settings keys.
	 * Boolean parsing is delegated to the framework Config; camera placement uses
	 * the local exact-token parser for `sky` and `ground`.
	 */
	Config::Config()
		: path(danikk_framework::getExecutableDirectory())
	{
		Settings& settings = getSettings();
		path += "settings.cfg";
		values.bind("default_camera_position", &settings.default_camera_position, &parseDefaultCameraPosition);
		values.bind("planet_mesh_generator", this, &ignoreRemovedSetting);
		values.bind("planet_render_mode", this, &ignoreRemovedSetting);
		values.bind("minimum_average_profile_time_ms", settings.minimum_profile_time_ms);
		values.bind("vsync", settings.vsync);
		values.bind("max_fps", settings.max_fps);
	}

	/**
	 * @brief Reads settings.cfg into the bound fields, preserving defaults for omitted keys.
	 * @return True on successful read or empty-file creation; false on open,
	 *         seek, read, or framework parsing failure. Parse failures report the
	 *         line number supplied by the framework Config object.
	 */
	bool Config::load()
	{
		std::FILE* file = std::fopen(path.c_string(), "rb");
		if(file == nullptr)
		{
			file = std::fopen(path.c_string(), "wb");
			if(file == nullptr)
			{
				danikk_framework::formatLogError("Unable to create config file: %", path.c_string());
				return false;
			}
			std::fclose(file);
			return true;
		}

		if(std::fseek(file, 0, SEEK_END) != 0)
		{
			std::fclose(file);
			danikk_framework::formatLogError("Unable to seek config file: %", path.c_string());
			return false;
		}
		const long file_size = std::ftell(file);

		if(file_size < 0 || std::fseek(file, 0, SEEK_SET) != 0)
		{
			std::fclose(file);
			danikk_framework::formatLogError("Unable to read config file: %", path.c_string());
			return false;
		}

		danikk_framework::String contents(static_cast<size_t>(file_size));
		const size_t bytes_read = std::fread(contents.data(), 1, contents.size(), file);
		const bool read_succeeded = bytes_read == contents.size() && std::ferror(file) == 0;
		std::fclose(file);
		if(!read_succeeded)
		{
			danikk_framework::formatLogError("Unable to read config file: %", path.c_string());
			return false;
		}

		if(!values.load(contents))
		{
			danikk_framework::formatLogError(
				"Invalid config file at line %",
				values.last_error_line);
			return false;
		}
		return true;
	}

	/**
	 * @brief Serializes every setting as a `key=value` line and replaces settings.cfg.
	 * @return True only when the full buffer is written and fclose succeeds.
	 */
	bool Config::save() const
	{
		const Settings& settings = getSettings();
		danikk_framework::String contents;
		contents << "default_camera_position="
			<< (settings.default_camera_position == DefaultCameraPosition::ground ? "ground" : "sky") << '\n';
		contents << "minimum_average_profile_time_ms="
			<< settings.minimum_profile_time_ms << '\n';
		contents << "vsync=" << (settings.vsync ? "true" : "false") << '\n';
		contents << "max_fps=" << static_cast<uint64>(settings.max_fps) << '\n';

		std::FILE* file = std::fopen(path.c_string(), "wb");
		if(file == nullptr)
		{
			danikk_framework::formatLogError("Unable to save config file: %", path.c_string());
			return false;
		}
		const size_t bytes_written = std::fwrite(contents.data(), 1, contents.size(), file);
		const int close_result = std::fclose(file);
		const bool write_succeeded = bytes_written == contents.size() && close_result == 0;
		if(!write_succeeded)
		{
			danikk_framework::formatLogError("Unable to save config file: %", path.c_string());
			return false;
		}
		return true;
	}
}

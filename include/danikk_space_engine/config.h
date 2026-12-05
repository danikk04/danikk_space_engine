#pragma once

#include <danikk_framework/config.h>
#include <danikk_framework/path_buffer.h>
#include <danikk_framework/string.h>
#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	class Config;
	class Settings;
	Config& getConfig();
	Settings& getSettings();

	/** @brief Selects the default camera spawn location relative to the configured planet. */
	enum class DefaultCameraPosition : uint8
	{
		/** @brief Spawn the camera above the configured planet surface. */
		sky,
		/** @brief Search for a solid underground spawn point outside the protected core. */
		ground
	};

	/**
	 * @brief Provides read-only access to the process-wide settings and their defaults.
	 */
	class Settings
	{
		DefaultCameraPosition default_camera_position = DefaultCameraPosition::sky;
		float minimum_profile_time_ms = 1.0f;
		bool vsync = false;
		uint32 max_fps = 0;

		friend class Config;
		friend Settings& getSettings();
		Settings() = default;
		Settings(const Settings&) = delete;
		Settings& operator=(const Settings&) = delete;

	public:
		DefaultCameraPosition getDefaultCameraPosition() const;
		float getMinimumProfileTimeMs() const;
		bool isVSyncEnabled() const;
		uint32 getMaxFPS() const;
	};

	/**
	 * @brief Owns settings.cfg parsing and serialization for the process-wide settings singleton.
	 *
	 * The file uses one `key=value` entry per line. `load()` leaves current field
	 * values unchanged for absent keys and creates a zero-byte file when none exists;
	 * on the normal first application start those values are the Settings defaults.
	 * `default_camera_position` (`sky` or `ground`), `vsync` (defaults to false), `max_fps` (defaults to 0), and
	 * `minimum_average_profile_time_ms` (defaults to 1.0 and applies independently to the frame and tick profilers). `save()` rewrites the file with all supported keys
	 * and their current values, using lowercase `true`/`false` for booleans.
	 * Old terrain renderer keys are accepted when reading and omitted when saving.
	 */
	class Config
	{
		danikk_framework::Config values;
		danikk_framework::PathBuffer path;

		friend Config& getConfig();
		/** @brief Resolves the executable directory and binds each supported setting key. */
		Config();
		Config(const Config&) = delete;
		Config& operator=(const Config&) = delete;

	public:
		/**
		 * @brief Reads and validates configuration entries, retaining current values for missing keys.
		 * @return True when the file is read or successfully created empty; false on
		 *         file I/O or parse errors. Loading does not write defaults into an
		 *         existing file, reset fields after failure, or call save().
		 */
		bool load();

		/**
		 * @brief Rewrites settings.cfg with every currently supported setting.
		 * @return True when all bytes are written and the file closes successfully;
		 *         false when the file cannot be opened or the write/close fails.
		 */
		bool save() const;
	};

}

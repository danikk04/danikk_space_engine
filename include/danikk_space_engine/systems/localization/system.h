#pragma once

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	/** @brief Identifies text displayed by the game interface. */
	enum class LocalizationTextId : uint8
	{
		window_title,
		help_controls,
		debug_fps_label,
		debug_ram_label,
		debug_ram_unavailable,
		debug_mesh_count_label,
		debug_draw_calls_label,
		debug_world_unavailable,
		debug_mode_label,
		mode_god,
		mode_commander,
		debug_mesh_generation_average_label,
		debug_collecting,
		debug_build_size_label,
		debug_build_rotation_label,
		debug_wheel_hint,
		debug_size_axis_label,
		debug_size_axis_hint,
		debug_human_group_label,
	debug_human_type_label,
		debug_camera_speed_label,
		debug_planet_height_label,
		debug_target_terrain_depth_label,
		debug_unavailable,
		debug_camera_position_label,
		selected_units_label,
		selected_average_health_label,
		selected_health_unavailable,
		category_all,
		category_tools,
		category_parts,
		category_human,
		catalog_close_button,
		action_none,
		action_extrude_terrain,
		action_erase_terrain,
		action_drag,
		action_cube,
		action_slope,
		action_create_human,
	human_skin_usmc_marpat_woodland,
	human_skin_reimu_hakurei,
	human_skin_marisa_kirisame,
	human_skin_tsumi_bukuro,
		hotbar_shift_modifier,
		hotbar_control_modifier,
		notice_hello_world,
		notice_placement_occupied,
		unit_state_pursuit,
		unit_state_attack,
		unit_state_reconnaissance,
		unit_state_war,
		unit_state_to_work,
		unit_state_corpses,
		unit_state_work,
		unit_state_sleep,
		unit_state_idle,
		unit_meters,
		unit_meters_per_second,
		unit_mebibytes,
		unit_milliseconds,
		unit_degrees,
		count
	};

	/** @brief Loads the active language's fixed interface text into an indexed table. */
	class LocalizationSystem
	{
		/** @brief Text indexed by LocalizationTextId; entries are null until a language is loaded. */
		const char* texts[static_cast<size_t>(LocalizationTextId::count)]{};

		/** @brief Fills texts with English interface strings. */
		void loadEng();
		/** @brief Fills texts with Russian interface strings. */
		void loadRus();

	public:
		/** @brief Loads interface text for the system's current locale. */
		void init();
		/** @brief Clears loaded text pointers. */
		void shutdown();
		/** @brief Selects English or Russian from the process locale and loads that catalog. */
		void load();
		/** @brief Sets a text entry, ignoring IDs outside the table. */
		void setText(LocalizationTextId id, const char* text);
		/** @brief Returns the selected text, or null for an invalid ID or unloaded entry. */
		const char* getText(LocalizationTextId id) const;
	};

	/** @brief Returns the process-wide localization system. */
	LocalizationSystem& getLocalizationSystem();
}

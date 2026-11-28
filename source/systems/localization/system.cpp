#include <danikk_space_engine/systems/localization/system.h>

#include <locale>
#include <string>

namespace danikk_space_engine
{
	LocalizationSystem& getLocalizationSystem()
	{
		static LocalizationSystem localization_system;
		return localization_system;
	}

	void LocalizationSystem::init()
	{
		load();
	}

	void LocalizationSystem::shutdown()
	{
		for(size_t index = 0; index < static_cast<size_t>(LocalizationTextId::count); ++index)
		{
			setText(static_cast<LocalizationTextId>(index), nullptr);
		}
	}

	void LocalizationSystem::load()
	{
		shutdown();
		try
		{
			const std::string locale_name = std::locale("").name();
			if(locale_name.rfind("ru", 0) == 0)
			{
				loadRus();
				return;
			}
		}
		catch(...)
		{
		}
		loadEng();
	}

	const char* LocalizationSystem::getText(LocalizationTextId id) const
	{
		const size_t index = static_cast<size_t>(id);
		if(index >= static_cast<size_t>(LocalizationTextId::count))
		{
			return nullptr;
		}
		return texts[index];
	}

	void LocalizationSystem::setText(LocalizationTextId id, const char* text)
	{
		const size_t index = static_cast<size_t>(id);
		if(index >= static_cast<size_t>(LocalizationTextId::count))
		{
			return;
		}
		texts[index] = text;
	}

	void LocalizationSystem::loadEng()
	{
		setText(LocalizationTextId::window_title, "Danikk Space Engine");
		setText(LocalizationTextId::help_controls,
			"CONTROLS\n"
			"F1 — Toggle help\n"
			"WASD — Move camera\n"
			"Mouse — Look; Q/E — Roll\n"
			"Ctrl+wheel — Camera speed\n"
			"/ — Switch mode; G — Action catalog\n"
			"Left mouse — Use action; Commander — Select human\n"
			"Shift+left mouse — Toggle human selection\n"
			"1–0, -,+ — Hotbar row 1; Shift+key — row 2\n"
			"Ctrl+key — Hotbar row 3\n"
			"BUILD PARTS\n"
			"X/Y/Z — Size axis; wheel — Rotate\n"
			"Shift+wheel — Resize\n"
			"HUMANS\n"
			"Wheel — Columns; Shift+wheel — Rows\n"
			"Alt+wheel — Human type\n"
			"DRAG\n"
			"Hold left mouse — Drag human or body\n"
			"Wheel — Rotate body; Alt+wheel — Distance\n"
			"Alt+mouse movement — Rotate body\n"
			"Esc — Exit game");
		setText(LocalizationTextId::debug_fps_label, "FPS");
		setText(LocalizationTextId::debug_ram_label, "RAM");
		setText(LocalizationTextId::debug_ram_unavailable, "unavailable");
		setText(LocalizationTextId::debug_mesh_count_label, "Mesh count");
		setText(LocalizationTextId::debug_draw_calls_label, "Draw calls");
		setText(LocalizationTextId::debug_world_unavailable, "World unavailable");
		setText(LocalizationTextId::debug_mode_label, "Mode");
		setText(LocalizationTextId::mode_god, "God");
		setText(LocalizationTextId::mode_commander, "Commander");
		setText(LocalizationTextId::debug_mesh_generation_average_label, "Mesh generation average (50)");
		setText(LocalizationTextId::debug_collecting, "Collecting");
		setText(LocalizationTextId::debug_build_size_label, "Build size");
		setText(LocalizationTextId::debug_build_rotation_label, "Build rotation");
		setText(LocalizationTextId::debug_wheel_hint, "(Wheel)");
		setText(LocalizationTextId::debug_size_axis_label, "Size axis");
		setText(LocalizationTextId::debug_size_axis_hint, "(X/Y/Z, Shift+Wheel)");
		setText(LocalizationTextId::debug_human_group_label, "Human group");
		setText(LocalizationTextId::debug_human_type_label, "Human type");
		setText(LocalizationTextId::debug_camera_speed_label, "Camera speed");
		setText(LocalizationTextId::debug_planet_height_label, "Planet height");
		setText(LocalizationTextId::debug_target_terrain_depth_label, "Target LOD depth");
		setText(LocalizationTextId::debug_unavailable, "Unavailable");
		setText(LocalizationTextId::debug_camera_position_label, "Camera position");
		setText(LocalizationTextId::selected_units_label, "Units");
		setText(LocalizationTextId::selected_average_health_label, "Average health");
		setText(LocalizationTextId::selected_health_unavailable, "No health data");
		setText(LocalizationTextId::category_all, "All");
		setText(LocalizationTextId::category_tools, "Tools");
		setText(LocalizationTextId::category_parts, "Parts");
		setText(LocalizationTextId::category_human, "Human");
		setText(LocalizationTextId::catalog_close_button, "X");
		setText(LocalizationTextId::action_none, "None");
		setText(LocalizationTextId::action_extrude_terrain, "Extrude terrain");
		setText(LocalizationTextId::action_erase_terrain, "Erase terrain");
		setText(LocalizationTextId::action_drag, "Drag");
		setText(LocalizationTextId::action_cube, "Cube");
		setText(LocalizationTextId::action_slope, "Slope");
		setText(LocalizationTextId::action_create_human, "Create human");
		setText(LocalizationTextId::human_skin_usmc_marpat_woodland, "USMC MARPAT Woodland");
		setText(LocalizationTextId::human_skin_reimu_hakurei, "Reimu Hakurei");
		setText(LocalizationTextId::human_skin_marisa_kirisame, "Marisa Kirisame");
		setText(LocalizationTextId::human_skin_tsumi_bukuro, "Tsumi-bukuro");
		setText(LocalizationTextId::hotbar_shift_modifier, "Shift+");
		setText(LocalizationTextId::hotbar_control_modifier, "Ctrl+");
		setText(LocalizationTextId::notice_hello_world, "Hello, world!");
		setText(LocalizationTextId::notice_placement_occupied, "Placement location is occupied");
		setText(LocalizationTextId::unit_state_pursuit, "PURSUIT");
		setText(LocalizationTextId::unit_state_attack, "ATTACK");
		setText(LocalizationTextId::unit_state_reconnaissance, "RECON");
		setText(LocalizationTextId::unit_state_war, "WAR");
		setText(LocalizationTextId::unit_state_to_work, "TO WORK");
		setText(LocalizationTextId::unit_state_corpses, "CORPSES");
		setText(LocalizationTextId::unit_state_work, "WORK");
		setText(LocalizationTextId::unit_state_sleep, "SLEEP");
		setText(LocalizationTextId::unit_state_idle, "IDLE");
		setText(LocalizationTextId::unit_meters, "m");
		setText(LocalizationTextId::unit_meters_per_second, "m/s");
		setText(LocalizationTextId::unit_mebibytes, "MiB");
		setText(LocalizationTextId::unit_milliseconds, "ms");
		setText(LocalizationTextId::unit_degrees, "deg");
	}

	void LocalizationSystem::loadRus()
	{
		setText(LocalizationTextId::window_title, "Danikk Space Engine");
		setText(LocalizationTextId::help_controls,
			"УПРАВЛЕНИЕ\n"
			"F1 — открыть или закрыть справку\n"
			"WASD — движение камеры\n"
			"Мышь — обзор; Q/E — крен\n"
			"Ctrl+колесо — скорость камеры\n"
			"/ — смена режима; G — каталог действий\n"
			"ЛКМ — действие; Командир — выбрать человека\n"
			"Shift+ЛКМ — добавить или снять выбор\n"
			"1–0, -,+ — ряд хотбара 1; Shift+клавиша — ряд 2\n"
			"Ctrl+клавиша — ряд хотбара 3\n"
			"ДЕТАЛИ\n"
			"X/Y/Z — ось размера; колесо — поворот\n"
			"Shift+колесо — изменить размер\n"
			"ЛЮДИ\n"
			"Колесо — столбцы; Shift+колесо — ряды\n"
			"Alt+колесо — тип человека\n"
			"ПЕРЕМЕЩЕНИЕ\n"
			"Зажать ЛКМ — перемещать человека или объект\n"
			"Колесо — поворот объекта; Alt+колесо — дистанция\n"
			"Alt+движение мыши — вращать объект\n"
			"Esc — выйти из игры");
		setText(LocalizationTextId::debug_fps_label, "FPS");
		setText(LocalizationTextId::debug_ram_label, "ОЗУ");
		setText(LocalizationTextId::debug_ram_unavailable, "недоступно");
		setText(LocalizationTextId::debug_mesh_count_label, "Количество мешей");
		setText(LocalizationTextId::debug_draw_calls_label, "Количество вызовов отрисовки");
		setText(LocalizationTextId::debug_world_unavailable, "Мир недоступен");
		setText(LocalizationTextId::debug_mode_label, "Режим");
		setText(LocalizationTextId::mode_god, "Бог");
		setText(LocalizationTextId::mode_commander, "Командир");
		setText(LocalizationTextId::debug_mesh_generation_average_label, "Среднее время генерации меша (50)");
		setText(LocalizationTextId::debug_collecting, "Сбор данных");
		setText(LocalizationTextId::debug_build_size_label, "Размер объекта");
		setText(LocalizationTextId::debug_build_rotation_label, "Поворот объекта");
		setText(LocalizationTextId::debug_wheel_hint, "(Колёсико)");
		setText(LocalizationTextId::debug_size_axis_label, "Ось размера");
		setText(LocalizationTextId::debug_size_axis_hint, "(X/Y/Z, Shift+колёсико)");
		setText(LocalizationTextId::debug_human_group_label, "Группа людей");
		setText(LocalizationTextId::debug_human_type_label, "Тип человека");
		setText(LocalizationTextId::debug_camera_speed_label, "Скорость камеры");
		setText(LocalizationTextId::debug_planet_height_label, "Высота над планетой");
		setText(LocalizationTextId::debug_target_terrain_depth_label, "Целевая глубина LOD");
		setText(LocalizationTextId::debug_unavailable, "Недоступно");
		setText(LocalizationTextId::debug_camera_position_label, "Позиция камеры");
		setText(LocalizationTextId::selected_units_label, "Юниты");
		setText(LocalizationTextId::selected_average_health_label, "Среднее здоровье");
		setText(LocalizationTextId::selected_health_unavailable, "Нет данных о здоровье");
		setText(LocalizationTextId::category_all, "Все");
		setText(LocalizationTextId::category_tools, "Инструменты");
		setText(LocalizationTextId::category_parts, "Детали");
		setText(LocalizationTextId::category_human, "Люди");
		setText(LocalizationTextId::catalog_close_button, "X");
		setText(LocalizationTextId::action_none, "Нет");
		setText(LocalizationTextId::action_extrude_terrain, "Выдавить ландшафт");
		setText(LocalizationTextId::action_erase_terrain, "Удалить ландшафт");
		setText(LocalizationTextId::action_drag, "Переместить");
		setText(LocalizationTextId::action_cube, "Куб");
		setText(LocalizationTextId::action_slope, "Склон");
		setText(LocalizationTextId::action_create_human, "Создать человека");
		setText(LocalizationTextId::human_skin_usmc_marpat_woodland, "Лесной камуфляж USMC");
		setText(LocalizationTextId::human_skin_reimu_hakurei, "Рэйму Хакурэй");
		setText(LocalizationTextId::human_skin_marisa_kirisame, "Мариса Кирисаме");
		setText(LocalizationTextId::human_skin_tsumi_bukuro, "Цуми-букуро");
		setText(LocalizationTextId::hotbar_shift_modifier, "Shift+");
		setText(LocalizationTextId::hotbar_control_modifier, "Ctrl+");
		setText(LocalizationTextId::notice_hello_world, "Привет, мир!");
		setText(LocalizationTextId::notice_placement_occupied, "Место размещения занято");
		setText(LocalizationTextId::unit_state_pursuit, "ПРЕСЛЕДОВАНИЕ");
		setText(LocalizationTextId::unit_state_attack, "АТАКА");
		setText(LocalizationTextId::unit_state_reconnaissance, "РАЗВЕДКА");
		setText(LocalizationTextId::unit_state_war, "ВОЙНА");
		setText(LocalizationTextId::unit_state_to_work, "НА РАБОТУ");
		setText(LocalizationTextId::unit_state_corpses, "ТРУПЫ");
		setText(LocalizationTextId::unit_state_work, "РАБОТА");
		setText(LocalizationTextId::unit_state_sleep, "СОН");
		setText(LocalizationTextId::unit_state_idle, "БЕЗ ДЕЛА");
		setText(LocalizationTextId::unit_meters, "м");
		setText(LocalizationTextId::unit_meters_per_second, "м/с");
		setText(LocalizationTextId::unit_mebibytes, "МиБ");
		setText(LocalizationTextId::unit_milliseconds, "мс");
		setText(LocalizationTextId::unit_degrees, "град");
	}
}

#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/gui/view/gui_internal.h>
#include <danikk_space_engine/gui/view/world_info.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	namespace
	{
		void writeHotbarEntryName(const void* source, String& text)
		{
			if(source == nullptr) return;
			const WorldActionId entry_id = *static_cast<const WorldActionId*>(source);
			if(entry_id == no_world_action) return;
			const LocalizationTextId text_id = WorldActionSystem::getAction(entry_id).text_id;
			text.append(getLocalizationSystem().getText(text_id));
		}
	}

	void GUI::bind(World& world)
	{
		data->debug_overlay.source = gui_detail::TextSource{&world, writeWorldDebugInfo};
		data->selected_units.has_units = hasSelectedUnits;
		data->selected_units.visibility_source = &world;
		data->selected_units.label.bind(&world, writeSelectedUnits);
		data->hotbar.entry_ids_source = world.getControllerSystem().hotbar_action_ids;
		data->hotbar.selected_slot_source = &world.getControllerSystem().selected_hotbar_slot;
		data->hotbar.catalog_open_source = &world.getControllerSystem().world_action_catalog_open;
		for(uint32 index = 0; index < gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count; ++index)
			data->hotbar.item_labels[index].bind(data->hotbar.entry_ids_source == nullptr ? nullptr : data->hotbar.entry_ids_source + index,
				writeHotbarEntryName);
		data->world_action_catalog.preview_camera_source = &world.getCameraSystem();
		data->world_action_catalog.read_preview_camera = readPreviewCamera;
		if(data->world_action_catalog.read_preview_camera != nullptr)
			data->world_action_catalog.read_preview_camera(data->world_action_catalog.preview_camera_source,
				data->world_action_catalog.preview_camera_front, data->world_action_catalog.preview_camera_up,
				data->world_action_catalog.preview_vertical_fov_degrees);
	}
}

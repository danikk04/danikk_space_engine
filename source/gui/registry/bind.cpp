#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/gui/registry/registry_impl.h>
#include <danikk_space_engine/gui/registry/world_info.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/localization/system.h>

namespace danikk_space_engine
{
	void GUIRegistry::bind()
	{
		data->debug_overlay.source = gui_detail::TextSource{nullptr, writeWorldDebugInfo};
		data->selected_units.has_units = hasSelectedUnits;
		data->selected_units.visibility_source = nullptr;
		getGUISystem().getElement(data->selected_units.label).bind(nullptr, writeSelectedUnits);
		data->hotbar.entry_ids_source = getControllerSystem().hotbar_action_ids;
		data->hotbar.selected_slot_source = &getControllerSystem().selected_hotbar_slot;
		data->hotbar.catalog_open_source = &getControllerSystem().world_action_catalog_open;
		data->world_action_catalog.preview_camera_source = &getCameraSystem();
		data->world_action_catalog.read_preview_camera = readPreviewCamera;
		if(data->world_action_catalog.read_preview_camera != nullptr)
			data->world_action_catalog.read_preview_camera(data->world_action_catalog.preview_camera_source,
				data->world_action_catalog.preview_camera_front, data->world_action_catalog.preview_camera_up,
				data->world_action_catalog.preview_vertical_fov_degrees);
	}
}

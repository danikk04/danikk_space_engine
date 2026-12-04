#include <utility>

#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_framework/glm.h>
#include <danikk_space_engine/core/input.h>

#include <danikk_space_engine/gui/registry/registry_impl.h>

namespace danikk_space_engine
{
	GUIRegistry gui_registry;

	namespace
	{
		constexpr float world_action_info_padding = 0.010f;

	}

	GUIRegistry::GUIRegistry() : data(std::make_unique<GUIRegistryImpl>())
	{
	}

	GUIRegistry::~GUIRegistry() = default;

	void GUIRegistry::setWorldActionInfo(String text)
	{
		const bool in_modal = getGUISystem().getElement(data->help_overlay.panel).flags.get(GUIElementFlags::visible)
			|| (data->hotbar.catalog_open_source != nullptr && *data->hotbar.catalog_open_source);
		const bool is_visible = !text.empty() && !in_modal;
		getGUISystem().getElement(data->world_action_info_panel).flags.set(GUIElementFlags::visible, is_visible);
		if(!is_visible)
		{
			return;
		}

		unsigned line_count = 1;
		for(char character : text)
		{
			line_count += character == '\n';
		}
		const float text_height = line_count * getGUISystem().getText(data->world_action_info_label).style->absolute_char_height;
		const float panel_height = text_height + 2.0f * world_action_info_padding;
		if(getGUISystem().getElement(data->world_action_info_panel).relative_size.y != panel_height)
		{
			getGUISystem().getElement(data->world_action_info_panel).relative_size.y = panel_height;
			getGUISystem().getElement(data->world_action_info_panel).flags.set(GUIElementFlags::absolute_recalc, true);
			const float panel_width = getGUISystem().getElement(data->world_action_info_panel).relative_size.x;
			getGUISystem().getElement(data->world_action_info_label).relative_size = vec2(1.0f - 2.0f * world_action_info_padding / panel_width, text_height / panel_height);
			getGUISystem().getElement(data->world_action_info_label).flags.set(GUIElementFlags::absolute_recalc, true);
		}
		getGUISystem().getText(data->world_action_info_label).text = std::move(text);
	}

}

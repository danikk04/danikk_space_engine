#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/gui/registry/registry.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/geometry/build_part.h>
#include <danikk_space_engine/systems/localization/system.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/core/input.h>

#include <glad/glad.h>
#include <danikk_framework/glm.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/render/shader_layouts.h>

#include <danikk_space_engine/gui/registry/registry_impl.h>
#include <cstring>

namespace danikk_space_engine
{
	namespace
	{
		Mesh build_part_preview_meshes[static_cast<size_t>(BuildPartShape::count)];
		bool build_part_preview_meshes_initialized = false;

	/** @brief Builds cached GPU meshes used by the catalog's cube and slope thumbnails. */
	void initializeBuildPartPreviewMeshes()
	{
		if(build_part_preview_meshes_initialized)
		{
			return;
		}
		for(uint32 shape_index = 0; shape_index < static_cast<uint32>(BuildPartShape::count); ++shape_index)
		{
			const BuildPartGeometry& geometry = getBuildPartGeometry(static_cast<BuildPartShape>(shape_index));
			DynamicArray<DefaultVertex> vertices;
			DynamicArray<gl_point_index_t> indices;
			vertices.reserve(geometry.triangles.size() * 3);
			indices.reserve(geometry.triangles.size() * 3);
			for(const CubeTriangle& triangle : geometry.triangles)
			{
				const vec3 a = geometry.positions[triangle.points[0]];
				const vec3 b = geometry.positions[triangle.points[1]];
				const vec3 c = geometry.positions[triangle.points[2]];
				const vec3 normal = glm::normalize(glm::cross(b - a, c - a));
				for(const vec3& position : {a, b, c})
				{
					indices.push(static_cast<gl_point_index_t>(vertices.size()));
					vertices.pushCtor(position, normal, vec2(0.0f));
				}
			}
			Mesh& mesh = build_part_preview_meshes[shape_index];
			mesh.setData(reinterpret_cast<const float*>(vertices.data()),
				vertices.size() * sizeof(DefaultVertex) / sizeof(float), indices.data(), indices.size());
			DefaultVertex::setAttributes();
		}
		build_part_preview_meshes_initialized = true;
	}

	void drawBuildPartCatalogEffect(BuildPartShape shape, const vec3& camera_front,
		const vec3& camera_up, float vertical_fov_degrees,
		const vec2& cell_position, const vec2& cell_size)
	{
		const float depth = 1.0f;
		const float half_height = tan(glm::radians(vertical_fov_degrees) * 0.5f) * depth;
		const float half_width = half_height * getWindow().getRatio();
		const ivec2 window_size = getWindow().getWindowSize();
		if(window_size.x <= 0 || window_size.y <= 0)
		{
			return;
		}
		const vec2 screen_center = (cell_position + cell_size * 0.5f) / vec2(window_size);
		const vec2 screen_size = cell_size / vec2(window_size);
		const vec3 view_center(
			(2.0f * screen_center.x - 1.0f) * half_width,
			(1.0f - 2.0f * screen_center.y) * half_height,
			-depth);
		const mat4 view = glm::lookAt(vec3(0.0f), camera_front, camera_up);
		const mat4 camera_world = glm::inverse(view);
		const mat4 cell_transform = camera_world * glm::translate(mat4(1.0f), view_center);
		getStaticAssetCollection().base3d_shader.use();
		initializeBuildPartPreviewMeshes();
		const vec3 view_size(
			2.0f * half_width * screen_size.x * 0.76f,
			2.0f * half_height * screen_size.y * 0.76f,
			2.0f * half_height * screen_size.y * 0.76f);
		const mat4 rotation = glm::rotate(mat4(1.0f), glm::radians(24.0f), vec3(1.0f, 0.0f, 0.0f))
			* glm::rotate(mat4(1.0f), glm::radians(-32.0f), vec3(0.0f, 1.0f, 0.0f))
			* glm::rotate(mat4(1.0f), glm::radians(28.0f), vec3(0.0f, 0.0f, 1.0f));
		const mat4 world_matrix = cell_transform * glm::scale(mat4(1.0f), view_size) * rotation;
		glUniformMatrix4fv(shader_layouts::standard_uniform::world, 1, GL_FALSE, (float*)&world_matrix);
		getStaticAssetCollection().white_texture.bind();
		const vec4 draw_color(0.78f, 0.82f, 0.86f, 1.0f);
		glUniform4fv(shader_layouts::standard_uniform::color, 1, (float*)&draw_color);
		build_part_preview_meshes[static_cast<size_t>(shape)].draw();
	}
	}

	void drawCubeCatalogEffect(const vec3& camera_front, const vec3& camera_up,
		float vertical_fov_degrees, const vec2& cell_position, const vec2& cell_size)
	{
		drawBuildPartCatalogEffect(BuildPartShape::cube, camera_front, camera_up,
			vertical_fov_degrees, cell_position, cell_size);
	}

	void drawSlopeCatalogEffect(const vec3& camera_front, const vec3& camera_up,
		float vertical_fov_degrees, const vec2& cell_position, const vec2& cell_size)
	{
		drawBuildPartCatalogEffect(BuildPartShape::slope, camera_front, camera_up,
			vertical_fov_degrees, cell_position, cell_size);
	}

	/**
	 * @brief Draws a lit miniature of a build definition centered over its catalog cell.
	 * @param definition_id Build item represented by the cell.
	 * @param cell_position Top-left GUI position of the cell.
	 * @param cell_size GUI dimensions of the cell.
	 * The preview is placed one unit in front of the camera and uses the active camera
	 * projection, so it occupies the same screen rectangle as the cell without changing
	 * the projection or view uniforms used for the next world frame. BuildPart meshes
	 * use shared primitive geometry.
	 */
	void drawWorldActionCatalogPreview(const vec3& camera_front, const vec3& camera_up,
		float vertical_fov_degrees, WorldActionId entry_id,
		const vec2& cell_position, const vec2& cell_size)
	{
		const WorldActionDefinition& action = WorldActionSystem::getAction(entry_id);
		if(action.text_id == LocalizationTextId::action_cube)
		{
			getGUISystem().flushDrawCommands();
			drawCubeCatalogEffect(camera_front, camera_up, vertical_fov_degrees, cell_position, cell_size);
		}
		else if(action.text_id == LocalizationTextId::action_slope)
		{
			getGUISystem().flushDrawCommands();
			drawSlopeCatalogEffect(camera_front, camera_up, vertical_fov_degrees, cell_position, cell_size);
		}
	}

	/** @brief Refreshes visible world actions and category highlighting. */
	void GUIRegistry::refreshWorldActionCatalog()
	{
		GUIGridData& category_grid = getGUISystem().getGrid(data->world_action_catalog.category_grid);
		category_grid.selected_index = data->world_action_catalog.selected_category;
		GUIGridData& item_grid = getGUISystem().getGrid(data->world_action_catalog.item_grid);
		item_grid.item_count = WorldActionSystem::getActionCount(data->world_action_catalog.selected_category);
		const uint32 selected_slot = data->hotbar.selected_slot_source == nullptr
			? 0 : *data->hotbar.selected_slot_source;
		const WorldActionId selected_entry_id = data->hotbar.entry_ids_source == nullptr
			|| selected_slot >= gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count
			? no_world_action : data->hotbar.entry_ids_source[selected_slot];
		item_grid.selected_index = UINT32_MAX;
		for(uint32 index = 0; index < item_grid.item_count; ++index)
		{
			const WorldActionId entry_id = WorldActionSystem::getActionId(data->world_action_catalog.selected_category, index);
			if(entry_id == selected_entry_id)
			{
				item_grid.selected_index = index;
				break;
			}
		}
	}

	void GUIRegistry::drawHotbarCell(uint32 index, vec2 position, vec2 size)
	{
		const uint32 selected_slot = data->hotbar.selected_slot_source == nullptr ? 0 : *data->hotbar.selected_slot_source;
		const GUIRectangleData background{
			&data->hotbar.slot_fill_style,
			index == selected_slot ? &data->hotbar.selected_slot_border_style : &data->hotbar.slot_border_style};
		getGUISystem().drawRectangle(background, position, size);
		String shortcut;
		const uint32 row = index / gui_detail::Hotbar::column_count;
		if(row == 1)
		{
			shortcut.append(getLocalizationSystem().getText(LocalizationTextId::hotbar_shift_modifier));
			shortcut << '\n';
		}
		else if(row == 2)
		{
			shortcut.append(getLocalizationSystem().getText(LocalizationTextId::hotbar_control_modifier));
			shortcut << '\n';
		}
		shortcut << "1234567890-+"[index % gui_detail::Hotbar::column_count];
		getGUISystem().drawText(shortcut, position + vec2(5.0f), size, data->hotbar.slot_text_style);
		if(data->hotbar.entry_ids_source != nullptr)
		{
			const WorldActionId action_id = data->hotbar.entry_ids_source[index];
			if(action_id != no_world_action)
			{
				String label;
				label.append(getLocalizationSystem().getText(WorldActionSystem::getAction(action_id).text_id));
				getGUISystem().drawText(label, position + vec2(0.0f, glm::max(0.0f, size.y - 28.0f)), vec2(size.x, glm::min(size.y, 25.0f)), data->hotbar.item_text_style);
			}
		}
	}

	void GUIRegistry::selectHotbarCell(uint32 index)
	{
		if(data->hotbar.catalog_open_source != nullptr && *data->hotbar.catalog_open_source)
		{
			getControllerSystem().selectHotbarSlot(index);
			refreshWorldActionCatalog();
		}
	}

	void GUIRegistry::drawWorldActionCategoryCell(uint32 index, vec2 position, vec2 size)
	{
		const GUIGridData& grid = getGUISystem().getGrid(data->world_action_catalog.category_grid);
		const GUIRectangleData background{
			index == grid.selected_index ? &data->shared_styles.selected_button_fill : &data->shared_styles.button_fill,
			&data->shared_styles.border};
		getGUISystem().drawRectangle(background, position, size);
		String label;
		label.append(getLocalizationSystem().getText(WorldActionSystem::getCategory(index).text_id));
		getGUISystem().drawText(label, position, size, data->world_action_catalog.text_style);
	}

	void GUIRegistry::selectWorldActionCategory(uint32 index)
	{
		if(index < WorldActionSystem::getCategoryCount())
		{
			data->world_action_catalog.selected_category = index;
			refreshWorldActionCatalog();
		}
	}

	void GUIRegistry::drawWorldActionItemCell(uint32 index, vec2 position, vec2 size)
	{
		if(index >= WorldActionSystem::getActionCount(data->world_action_catalog.selected_category))
		{
			return;
		}
		const GUIGridData& grid = getGUISystem().getGrid(data->world_action_catalog.item_grid);
		const GUIRectangleData background{
			index == grid.selected_index ? &data->shared_styles.selected_button_fill : &data->shared_styles.button_fill,
			&data->shared_styles.border};
		getGUISystem().drawRectangle(background, position, size);
		const WorldActionId action_id = WorldActionSystem::getActionId(data->world_action_catalog.selected_category, index);
		drawWorldActionCatalogPreview(data->world_action_catalog.preview_camera_front,
			data->world_action_catalog.preview_camera_up, data->world_action_catalog.preview_vertical_fov_degrees,
			action_id, position, size);
		String label;
		label.append(getLocalizationSystem().getText(WorldActionSystem::getAction(action_id).text_id));
		getGUISystem().drawText(label, position + vec2(0.0f, glm::max(0.0f, size.y - 28.0f)), vec2(size.x, glm::min(size.y, 25.0f)), data->hotbar.item_text_style);
	}

	void GUIRegistry::selectWorldActionItem(uint32 index)
	{
		if(index >= WorldActionSystem::getActionCount(data->world_action_catalog.selected_category))
		{
			return;
		}
		getControllerSystem().selectWorldAction(
			WorldActionSystem::getActionId(data->world_action_catalog.selected_category, index));
		closeWorldActionCatalog();
		refreshWorldActionCatalog();
	}

	void GUIRegistry::closeWorldActionCatalog()
	{
		if(data->hotbar.catalog_open_source != nullptr)
		{
			*data->hotbar.catalog_open_source = false;
		}
		getGUISystem().getElement(data->world_action_catalog.panel).flags.set(GUIElementFlags::visible, false);
		getInputController().setCursorCaptured(true);
	}
}

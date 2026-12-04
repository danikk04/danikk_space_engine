#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/gui/view/gui.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/geometry/build_part.h>
#include <danikk_space_engine/systems/localization/system.h>

#include <glad/glad.h>
#include <danikk_framework/glm.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/render/shader_layouts.h>

#include <danikk_space_engine/gui/view/gui_internal.h>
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
		const vec3 view_center(
			(2.0f * (cell_position.x + cell_size.x * 0.5f) - 1.0f) * half_width,
			(2.0f * (cell_position.y + cell_size.y * 0.5f) - 1.0f) * half_height,
			-depth);
		const mat4 view = glm::lookAt(vec3(0.0f), camera_front, camera_up);
		const mat4 camera_world = glm::inverse(view);
		const mat4 cell_transform = camera_world * glm::translate(mat4(1.0f), view_center);
		getStaticAssetCollection().base3d_shader.use();
		initializeBuildPartPreviewMeshes();
		const vec3 view_size(
			2.0f * half_width * cell_size.x * 0.76f,
			2.0f * half_height * cell_size.y * 0.76f,
			2.0f * half_height * cell_size.y * 0.76f);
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
	 * @param cell_position Bottom-left GUI position of the cell.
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
			drawCubeCatalogEffect(camera_front, camera_up, vertical_fov_degrees, cell_position, cell_size);
		}
		else if(action.text_id == LocalizationTextId::action_slope)
		{
			drawSlopeCatalogEffect(camera_front, camera_up, vertical_fov_degrees, cell_position, cell_size);
		}
	}

	/** @brief Refreshes visible world actions and category highlighting. */
	void GUI::refreshWorldActionCatalog()
	{
		for(uint32 index = 0; index < data->world_action_catalog.category_buttons.size(); ++index)
		{
			guiRectangle(data->world_action_catalog.category_buttons[index]).draw_style =
				index == data->world_action_catalog.selected_category
					? &data->shared_styles.selected_button_fill : &data->shared_styles.button_fill;
		}
		const uint32 item_count = WorldActionSystem::getActionCount(data->world_action_catalog.selected_category);
		const uint32 selected_slot = data->hotbar.selected_slot_source == nullptr
			? 0 : *data->hotbar.selected_slot_source;
		const WorldActionId selected_entry_id = data->hotbar.entry_ids_source == nullptr
			|| selected_slot >= gui_detail::Hotbar::column_count * gui_detail::Hotbar::row_count
			? no_world_action : data->hotbar.entry_ids_source[selected_slot];
		for(uint32 index = 0; index < data->world_action_catalog.item_buttons.size(); ++index)
		{
			const bool has_item = index < item_count;
			guiElement(data->world_action_catalog.item_buttons[index]).flags.set(GUIElementFlags::visible, has_item);
			if(!has_item)
			{
				continue;
			}
			const WorldActionId entry_id = WorldActionSystem::getActionId(data->world_action_catalog.selected_category, index);
			guiText(data->world_action_catalog.item_labels[index]).text = getLocalizationSystem().getText(
				WorldActionSystem::getAction(entry_id).text_id);
			guiRectangle(data->world_action_catalog.item_buttons[index]).draw_style = entry_id == selected_entry_id
				? &data->shared_styles.selected_button_fill : &data->shared_styles.button_fill;
		}
	}
}

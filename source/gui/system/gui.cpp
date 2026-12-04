#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/window.h>
#include <glad/glad.h>

#include <danikk_space_engine/gui/system/gui.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/render/shader_layouts.h>
#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/render/matrix/uv.h>
#include <danikk_space_engine/render/matrix/pos.h>
#include <danikk_framework/assert.h>
#include <danikk_framework/log.h>
#include <danikk_framework/profiler.h>

namespace danikk_space_engine
{
	using namespace danikk_framework;
	using namespace internal;

	GUIElementData::GUIElementData() : GUIElementData(GUIElementType::container)
	{
	}

	GUIElementData::GUIElementData(GUIElementType element_type) : type(element_type)
	{
		if(type == GUIElementType::text)
		{
			new (&payload.text) GUITextData();
		}
		else if(type == GUIElementType::rectangle)
		{
			new (&payload.rectangle) GUIRectangleData();
		}
		else if(type == GUIElementType::grid)
		{
			new (&payload.grid) GUIGridData();
		}
	}

	GUIElementData::GUIElementData(GUIElementData&& other) noexcept
		: child_ids(move(other.child_ids)), parent_id(other.parent_id), type(other.type), payload(), flags(other.flags),
		  anchor(other.anchor), pos(other.pos), absolute_pos(other.absolute_pos), relative_size(other.relative_size),
		  pixel_size(other.pixel_size), absolute_size(other.absolute_size), name(other.name), text_source(other.text_source),
		  text_writer(other.text_writer), on_click(move(other.on_click)), draw_callback(move(other.draw_callback))
	{
		if(type == GUIElementType::text)
		{
			new (&payload.text) GUITextData(move(other.payload.text));
		}
		else if(type == GUIElementType::rectangle)
		{
			new (&payload.rectangle) GUIRectangleData(move(other.payload.rectangle));
		}
		else if(type == GUIElementType::grid)
		{
			new (&payload.grid) GUIGridData(move(other.payload.grid));
		}
	}

	GUIElementData::~GUIElementData()
	{
		if(type == GUIElementType::text)
		{
			payload.text.~GUITextData();
		}
		else if(type == GUIElementType::rectangle)
		{
			payload.rectangle.~GUIRectangleData();
		}
		else if(type == GUIElementType::grid)
		{
			payload.grid.~GUIGridData();
		}
	}

	void GUIElementData::bind(const void* source, TextWriter writer)
	{
		text_source = source;
		text_writer = writer;
	}

	void GUIElementData::unbind()
	{
		text_source = nullptr;
		text_writer = nullptr;
	}

	GUISystem::GUISystem()
	{
		init();
	}

	GUISystem& getGUISystem()
	{
		static GUISystem system;
		return system;
	}

	void GUISystem::init()
	{
		shutdown();
		elements.pushCtor(GUIElementType::container);
	}

	void GUISystem::shutdown()
	{
		elements.clear();
	}

	GUIElementId GUISystem::createElement(GUIElementType type)
	{
		const GUIElementId id = static_cast<GUIElementId>(elements.size());
		elements.pushCtor(type);
		return id;
	}

	GUIElementData& GUISystem::getElement(GUIElementId id)
	{
		assert(id < elements.size());
		return elements[id];
	}

	GUITextData& GUISystem::getText(GUIElementId id)
	{
		GUIElementData& element = getElement(id);
		assert(element.type == GUIElementType::text);
		return element.payload.text;
	}

	GUIRectangleData& GUISystem::getRectangle(GUIElementId id)
	{
		GUIElementData& element = getElement(id);
		assert(element.type == GUIElementType::rectangle);
		return element.payload.rectangle;
	}

	GUIGridData& GUISystem::getGrid(GUIElementId id)
	{
		GUIElementData& element = getElement(id);
		assert(element.type == GUIElementType::grid);
		return element.payload.grid;
	}

	void GUISystem::drawRectangle(const GUIRectangleData& rectangle, const vec2& position, const vec2& size)
	{
		if(rectangle.draw_style != nullptr)
		{
			rectangle.draw_style->shader->use();
			getStaticAssetCollection().white_texture.bind();
			const mat4 world_matrix = create_pos_matrix(position, size, 0);
			glUniformMatrix4fv(shader_layouts::standard_uniform::world, 1, 0, (float*)&world_matrix);
			glUniformMatrix2fv(shader_layouts::standard_uniform::uv, 1, 0, (float*)&fill_uv_matrix);
			glUniform4fv(shader_layouts::standard_uniform::color, 1, (float*)&rectangle.draw_style->color);
			getStaticAssetCollection().quad_mesh.draw();
		}
		if(rectangle.border_draw_style != nullptr)
		{
			rectangle.border_draw_style->draw(position, size);
		}
	}

	void GUISystem::addChild(GUIElementId parent_id, GUIElementId child_id)
	{
		assert(parent_id < elements.size());
		assert(child_id < elements.size());
		GUIElementData& parent = elements[parent_id];
		GUIElementData& child = elements[child_id];
		parent.child_ids.push(child_id);
		child.parent_id = parent_id;
	}

	void GUISystem::recalculateLayout(GUIElementId id)
	{
		GUIElementData& element = getElement(id);
		const bool should_log_recalc = element.flags.get(GUIElementFlags::absolute_recalc);
		if(element.parent_id != no_gui_element)
		{
			GUIElementData& parent = getElement(element.parent_id);
			element.absolute_size = parent.absolute_size * element.relative_size + getWindow().getPixelSize() * element.pixel_size;
			element.absolute_pos = parent.absolute_pos + applyAnchor(element.pos, element.absolute_size, parent.absolute_size, element.anchor);
			if(should_log_recalc)
			{
				formatLogDebug("gui recalc name:% pos:% % size:% % visible:%",
					element.name, element.absolute_pos.x, element.absolute_pos.y,
					element.absolute_size.x, element.absolute_size.y,
					static_cast<uint32>(element.flags.get(GUIElementFlags::visible)));
			}
		}
		element.flags.set(GUIElementFlags::absolute_recalc, false);
		for(GUIElementId child_id : element.child_ids)
		{
			recalculateLayout(child_id);
		}
	}

	void GUISystem::renderElement(GUIElementId id)
	{
		GUIElementData& element = getElement(id);
		if(!element.flags.get(GUIElementFlags::visible))
		{
			return;
		}
		switch(element.type)
		{
			case GUIElementType::container:
				break;
			case GUIElementType::text:
				renderText(id);
				break;
			case GUIElementType::rectangle:
				renderRectangle(id);
				break;
			case GUIElementType::grid:
				renderGrid(id);
				break;
		}
		if(element.draw_callback != nullptr)
		{
			element.draw_callback(element.absolute_pos, element.absolute_size);
		}
		for(GUIElementId child_id : element.child_ids)
		{
			renderElement(child_id);
		}
	}

	void GUISystem::renderText(GUIElementId id)
	{
		GUIElementData& element = getElement(id);
		GUITextData& text_data = getText(id);
		if(element.text_writer != nullptr)
		{
			text_data.text.clear();
			element.text_writer(element.text_source, text_data.text);
		}
		if(text_data.text.size() > 0 && text_data.style != nullptr)
		{
			text_data.style->draw(text_data.text, element.absolute_pos, element.absolute_size);
		}
	}

	void GUISystem::renderRectangle(GUIElementId id)
	{
		GUIElementData& element = getElement(id);
		drawRectangle(getRectangle(id), element.absolute_pos, element.absolute_size);
	}

	void GUISystem::renderGrid(GUIElementId id)
	{
		GUIElementData& element = getElement(id);
		GUIGridData& grid = getGrid(id);
		if(grid.draw_cell == nullptr || grid.column_count == 0)
		{
			return;
		}
		for(uint32 index = 0; index < grid.item_count; ++index)
		{
			const uint32 column = index % grid.column_count;
			const uint32 row = index / grid.column_count;
			const vec2 position = element.absolute_pos + vec2(
				column * (grid.cell_size.x + grid.cell_gap.x), row * (grid.cell_size.y + grid.cell_gap.y));
			grid.draw_cell(index, position, grid.cell_size);
		}
	}

	void GUISystem::handleClick(GUIElementId id, bool is_pushed)
	{
		GUIElementData& element = getElement(id);
		if(!element.flags.get(GUIElementFlags::visible))
		{
			return;
		}
		const vec2 cursor_pos = getInputController().getCursorPos();
		if(element.on_click != nullptr && cursor_pos.x > element.absolute_pos.x && cursor_pos.y > element.absolute_pos.y
			&& cursor_pos.x < element.absolute_pos.x + element.absolute_size.x
			&& cursor_pos.y < element.absolute_pos.y + element.absolute_size.y && !is_pushed)
		{
			element.on_click();
		}
		if(element.type == GUIElementType::grid && !is_pushed)
		{
			GUIGridData& grid = getGrid(id);
			const vec2 local_pos = cursor_pos - element.absolute_pos;
			const float step_x = grid.cell_size.x + grid.cell_gap.x;
			const float step_y = grid.cell_size.y + grid.cell_gap.y;
			if(grid.on_cell_click != nullptr && grid.column_count > 0 && step_x > 0.0f && step_y > 0.0f
				&& local_pos.x >= 0.0f && local_pos.y >= 0.0f)
			{
				const uint32 column = static_cast<uint32>(local_pos.x / step_x);
				const uint32 row = static_cast<uint32>(local_pos.y / step_y);
				const float cell_x = local_pos.x - column * step_x;
				const float cell_y = local_pos.y - row * step_y;
				const uint64 index = static_cast<uint64>(row) * grid.column_count + column;
				if(column < grid.column_count && cell_x < grid.cell_size.x && cell_y < grid.cell_size.y
					&& index < grid.item_count)
				{
					grid.on_cell_click(static_cast<uint32>(index));
				}
			}
		}
		for(GUIElementId child_id : element.child_ids)
		{
			handleClick(child_id, is_pushed);
		}
	}

	void GUISystem::processInput()
	{
		GUIElementData& root = getElement(gui_root_id);
		root.absolute_size = vec2(1.0f);
		recalculateLayout(gui_root_id);
		if(!getInputController().wasMouseButtonReleased(mouse_buttons::left))
		{
			return;
		}
		for(GUIElementId child_id : root.child_ids)
		{
			handleClick(child_id, false);
		}
	}

	void GUISystem::render()
	{
		GUIElementData& root = getElement(gui_root_id);
		root.absolute_size = vec2(1.0f);
		recalculateLayout(gui_root_id);
		glDisable(GL_DEPTH_TEST);
		for(GUIElementId child_id : root.child_ids)
		{
			renderElement(child_id);
		}
		glEnable(GL_DEPTH_TEST);
	}
}

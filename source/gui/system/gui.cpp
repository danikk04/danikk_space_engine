#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/verbose.h>
#include <danikk_space_engine/core/window.h>
#include <glad/glad.h>

#include <danikk_space_engine/gui/system/gui.h>
#include <danikk_space_engine/gui/system/font.h>
#include <new>
#include <danikk_space_engine/core/input.h>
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
		  anchor(other.anchor), offset_px(other.offset_px), screen_pos_px(other.screen_pos_px), size_px(other.size_px),
		  name(other.name), text_source(other.text_source),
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

	GUISystem& getGUISystem()
	{
		static GUISystem system;
		return system;
	}

	void GUISystem::init()
	{
		shutdown();
		elements.pushCtor(GUIElementType::container);
		renderer.init();
	}

	void GUISystem::shutdown()
	{
		renderer.shutdown();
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
			renderer.appendSolid(position, size, rectangle.draw_style->color);
		}
		if(rectangle.border_draw_style != nullptr && size.x > 0.0f && size.y > 0.0f)
		{
			const BorderDrawStyle& border = *rectangle.border_draw_style;
			const vec2 width = glm::clamp(border.width_px, vec2(0.0f), size * 0.5f);
			const float inner_height = size.y - width.y * 2.0f;
			renderer.appendSolid(position, vec2(size.x, width.y), border.color);
			renderer.appendSolid(position + vec2(0.0f, size.y - width.y), vec2(size.x, width.y), border.color);
			renderer.appendSolid(position + vec2(0.0f, width.y), vec2(width.x, inner_height), border.color);
			renderer.appendSolid(position + vec2(size.x - width.x, width.y), vec2(width.x, inner_height), border.color);
		}
	}

	void GUISystem::drawText(const String& text, vec2 position_px, vec2 size_px, const TextStyle& style)
	{
		if(style.font != nullptr)
		{
			style.font->appendGUIText(renderer, text, position_px, size_px, style);
		}
	}

	void GUISystem::flushDrawCommands()
	{
		renderer.flush();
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
		if(element.parent_id != no_gui_element)
		{
			GUIElementData& parent = getElement(element.parent_id);

			element.screen_pos_px = parent.screen_pos_px + applyAnchor(element.offset_px, element.size_px, parent.size_px, element.anchor);
			if constexpr(verbose::gui_layout)
			{
				if(element.flags.get(GUIElementFlags::absolute_recalc))
				{
					formatLogDebug("gui recalc name:% screen_pos_px:% % size_px:% % visible:%",
						element.name, element.screen_pos_px.x, element.screen_pos_px.y,
						element.size_px.x, element.size_px.y,
						static_cast<uint32>(element.flags.get(GUIElementFlags::visible)));
				}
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
			flushDrawCommands();
			element.draw_callback(element.screen_pos_px, element.size_px);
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
			drawText(text_data.text, element.screen_pos_px, element.size_px, *text_data.style);
		}
	}

	void GUISystem::renderRectangle(GUIElementId id)
	{
		GUIElementData& element = getElement(id);
		drawRectangle(getRectangle(id), element.screen_pos_px, element.size_px);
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
			const vec2 position = element.screen_pos_px + vec2(
				column * (grid.cell_size_px.x + grid.cell_gap_px.x), element.size_px.y - grid.cell_size_px.y - row * (grid.cell_size_px.y + grid.cell_gap_px.y));
			grid.draw_cell(index, position, grid.cell_size_px);
		}
	}

	void GUISystem::handleClick(GUIElementId id, bool is_pushed)
	{
		GUIElementData& element = getElement(id);
		if(!element.flags.get(GUIElementFlags::visible))
		{
			return;
		}
		const vec2 cursor_pos = getInputController().getCursorPosPx();
		if(element.on_click != nullptr && cursor_pos.x > element.screen_pos_px.x && cursor_pos.y > element.screen_pos_px.y
			&& cursor_pos.x < element.screen_pos_px.x + element.size_px.x
			&& cursor_pos.y < element.screen_pos_px.y + element.size_px.y && !is_pushed)
		{
			element.on_click();
		}
		if(element.type == GUIElementType::grid && !is_pushed)
		{
			GUIGridData& grid = getGrid(id);
			const vec2 local_pos = cursor_pos - element.screen_pos_px;
			const float bottom_offset = element.size_px.y - local_pos.y;
			const float step_x = grid.cell_size_px.x + grid.cell_gap_px.x;
			const float step_y = grid.cell_size_px.y + grid.cell_gap_px.y;
			if(grid.on_cell_click != nullptr && grid.column_count > 0 && step_x > 0.0f && step_y > 0.0f
				&& local_pos.x >= 0.0f && local_pos.x < element.size_px.x
				&& local_pos.y >= 0.0f && bottom_offset > 0.0f)
			{
				const uint32 column = static_cast<uint32>(local_pos.x / step_x);
				const uint32 row = static_cast<uint32>(bottom_offset / step_y);
				const float cell_x = local_pos.x - column * step_x;
				const float cell_y = bottom_offset - row * step_y;
				const uint64 index = static_cast<uint64>(row) * grid.column_count + column;
				if(column < grid.column_count && cell_x < grid.cell_size_px.x && cell_y > 0.0f && cell_y <= grid.cell_size_px.y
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
		root.size_px = vec2(getWindow().getWindowSize());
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
		root.size_px = vec2(getWindow().getWindowSize());
		recalculateLayout(gui_root_id);
		glDisable(GL_DEPTH_TEST);
		for(GUIElementId child_id : root.child_ids)
		{
			renderElement(child_id);
		}
		flushDrawCommands();
		glEnable(GL_DEPTH_TEST);
	}
}

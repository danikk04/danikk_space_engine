#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/window.h>
#include <glad/glad.h>

#include <danikk_space_engine/gui/engine/gui.h>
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

	void GUIElement::recursiveDraw()
	{
		static RecursionWatcher rec_watcher;
		RecursionWatcher::Watch watch(rec_watcher);
		if(flags.get(GUIElementFlags::absolute_recalc))
		{
			flags.set(GUIElementFlags::absolute_recalc, false);
			absolute_size = parent->absolute_size * relative_size + getWindow().getPixelSize() * pixel_size;
			absolute_pos = parent->absolute_pos + applyAnchor(pos, absolute_size, parent->absolute_size, anchor);
			danikk_framework::formatLogDebug("%% gui recalc pos:% % size:% %",
					danikk_framework::n_chars(' ', rec_watcher.get() - 1), name, absolute_pos.x, absolute_pos.y, absolute_size.x, absolute_size.y);
		}
		if(!flags.get(GUIElementFlags::visible))
		{
			return;
		}
		draw(absolute_pos, absolute_size);
		for(GUIElement* ch : childs)
		{
			ch->recursiveDraw();
		}
	}

	void GUIElement::draw(vec2 offset, vec2 scale)
	{
		if(text_writer != nullptr)
		{
			text.clear();
			text_writer(text_source, text);
		}
		if(text.size() > 0 && text_style != NULL)
		{
			text_style->draw(text, offset, scale);
		}
		if(draw_style != NULL)
		{
			draw_style->shader->use();
			getStaticAssetCollection().white_texture.bind();
			const mat4 world_matrix = create_pos_matrix(offset, scale, 0);
			glUniformMatrix4fv(shader_layouts::standard_uniform::world, 1, 0, (float*)&world_matrix);
			glUniformMatrix2fv(shader_layouts::standard_uniform::uv, 1, 0, (float*)&fill_uv_matrix);
			glUniform4fv(shader_layouts::standard_uniform::color, 1, (float*)&draw_style->color);
			getStaticAssetCollection().quad_mesh.draw();
		}
		if(border_draw_style != NULL)
		{
			border_draw_style->draw(offset, scale);
		}
		if(draw_callback != nullptr)
		{
			draw_callback(offset, scale);
		}
	}

	void GUIElement::handleClick(int32 is_pushed)
	{
		if(!flags.get(GUIElementFlags::visible))
		{
			return;
		}
		vec2 cursor_pos = getInputController().getCursorPos();
		if(	on_click != NULL &&
			cursor_pos.x > absolute_pos.x &&
			cursor_pos.y > absolute_pos.y &&
			cursor_pos.x < absolute_pos.x + absolute_size.x &&
			cursor_pos.y < absolute_pos.y + absolute_size.y &&
			!is_pushed)
		{
			on_click();
		}
		for(GUIElement* ch : childs)
		{
			ch->handleClick(is_pushed);
		}
	}

	void GUIElement::addChild(GUIElement& child)
	{
		childs.push(&child);
		child.parent = this;
	}

	GUIElement gui_root;

	static void recalculateGuiLayout(GUIElement& element)
	{
		const bool should_log_recalc = element.flags.get(GUIElementFlags::absolute_recalc);
		if(element.parent != nullptr)
		{
			element.absolute_size = element.parent->absolute_size * element.relative_size + getWindow().getPixelSize() * element.pixel_size;
			element.absolute_pos = element.parent->absolute_pos + applyAnchor(element.pos, element.absolute_size, element.parent->absolute_size, element.anchor);
			if(should_log_recalc)
			{
				formatLogDebug("gui recalc name:% pos:% % size:% % visible:%",
					element.name, element.absolute_pos.x, element.absolute_pos.y,
					element.absolute_size.x, element.absolute_size.y,
					static_cast<uint32>(element.flags.get(GUIElementFlags::visible)));
			}
		}
		element.flags.set(GUIElementFlags::absolute_recalc, false);
		for(GUIElement* child : element.childs)
		{
			recalculateGuiLayout(*child);
		}
	}

	void processGUIInput()
	{
		gui_root.absolute_size = vec2(1.0f);
		recalculateGuiLayout(gui_root);
		if(!getInputController().wasMouseButtonReleased(mouse_buttons::left))
		{
			return;
		}
		for(GUIElement* child : gui_root.childs)
		{
			child->handleClick(0);
		}
	}

	void renderGUI()
	{
		gui_root.absolute_size = vec2(1.0f);
		recalculateGuiLayout(gui_root);
		glDisable(GL_DEPTH_TEST);
		for(GUIElement* child : gui_root.childs)
		{
			child->recursiveDraw();
		}
		glEnable(GL_DEPTH_TEST);
	}
}

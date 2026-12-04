#include <danikk_space_engine/gui/system/renderer.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/render/internal/gl_object_manager.h>
#include <danikk_space_engine/render/internal/render_statistics.h>
#include <glad/glad.h>
#include <cstddef>

namespace danikk_space_engine
{
	void GUIRenderer::init()
	{
		shader = std::make_unique<Shader>();
		shader->load("gui");
		quad_mesh = getGlObjectManager().acquireVertexArray();
		instance_buffer = getGlObjectManager().acquireBuffer();
		glBindVertexArray(quad_mesh);
		glBindBuffer(GL_ARRAY_BUFFER, instance_buffer);
		constexpr size_t offsets[] = {
			offsetof(GUIQuadInstance, position_px), offsetof(GUIQuadInstance, size_px),
			offsetof(GUIQuadInstance, uv_rect), offsetof(GUIQuadInstance, color)
		};
		for(uint32 index = 0; index < 4; ++index)
		{
			glEnableVertexAttribArray(index);
			glVertexAttribPointer(index, index < 2 ? 2 : 4, GL_FLOAT, GL_FALSE, sizeof(GUIQuadInstance), reinterpret_cast<const void*>(offsets[index]));
			glVertexAttribDivisor(index, 1);
		}
		glBindVertexArray(0);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
	}

	void GUIRenderer::shutdown()
	{
		if(quad_mesh != 0)
		{
			getGlObjectManager().releaseVertexArray(quad_mesh);
			getGlObjectManager().releaseBuffer(instance_buffer);
			quad_mesh = 0;
			instance_buffer = 0;
		}
		shader.reset();
		instance_capacity = 0;
		instances.clear();
	}

	void GUIRenderer::append(vec2 position_px, vec2 size_px, vec4 uv_rect, vec4 color)
	{
		if(size_px.x > 0.0f && size_px.y > 0.0f)
		{
			instances.push(GUIQuadInstance{position_px, size_px, uv_rect, color});
		}
	}

	void GUIRenderer::appendSolid(vec2 position_px, vec2 size_px, vec4 color)
	{
		append(position_px, size_px, vec4(-1.0f), color);
	}

	void GUIRenderer::flush(uint32 texture)
	{
		if(instances.size() == 0)
		{
			return;
		}
		const ivec2 window_size = getWindow().getWindowSize();
		if(window_size.x <= 0 || window_size.y <= 0)
		{
			instances.clear();
			return;
		}
		const size_t count = instances.size();
		shader->use();
		glUniform2f(0, 1.0f / window_size.x, 1.0f / window_size.y);
		glBindVertexArray(quad_mesh);
		glBindBuffer(GL_ARRAY_BUFFER, instance_buffer);
		if(instance_capacity < count)
		{
			instance_capacity = glm::max(count, instance_capacity * 2);
			glBufferData(GL_ARRAY_BUFFER, instance_capacity * sizeof(GUIQuadInstance), nullptr, GL_STREAM_DRAW);
		}
		glBufferSubData(GL_ARRAY_BUFFER, 0, count * sizeof(GUIQuadInstance), instances.data());
		glActiveTexture(GL_TEXTURE0);
		if(texture == 0)
		{
			texture = getStaticAssetCollection().base_font.getGUIAtlasTexture();
		}
		glBindTexture(GL_TEXTURE_2D, texture);
		internal::recordDrawCall();
		glDrawArraysInstanced(GL_TRIANGLE_STRIP, 0, 4, static_cast<GLsizei>(count));
		glBindVertexArray(0);
		glBindBuffer(GL_ARRAY_BUFFER, 0);
		instances.clear();
	}
}

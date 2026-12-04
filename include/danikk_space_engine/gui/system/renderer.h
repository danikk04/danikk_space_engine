#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/render/shader.h>
#include <memory>

namespace danikk_space_engine
{
	struct GUIQuadInstance
	{
		vec2 position_px;
		vec2 size_px;
		vec4 uv_rect;
		vec4 color;
	};

	class GUIRenderer
	{
		std::unique_ptr<Shader> shader;
		uint32 quad_mesh = 0;
		uint32 instance_buffer = 0;
		size_t instance_capacity = 0;
		DynamicArray<GUIQuadInstance> instances;

	public:
		void init();
		void shutdown();
		void append(vec2 position_px, vec2 size_px, vec4 uv_rect, vec4 color);
		void appendSolid(vec2 position_px, vec2 size_px, vec4 color);
		void flush(uint32 texture = 0);
	};
}

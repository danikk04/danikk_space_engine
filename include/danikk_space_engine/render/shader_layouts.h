#pragma once

#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	namespace shader_layouts
	{
		namespace vertex_attribute
		{
			static constexpr uint position = 0;
			static constexpr uint normal = 1;
			static constexpr uint uv = 2;
		}

		namespace standard_uniform
		{
			static constexpr uint world = 3;
			static constexpr uint view = 4;
			static constexpr uint projection = 5;
			static constexpr uint uv = 6;
			static constexpr uint color = 7;
			static constexpr uint alpha_discard_enabled = 9;
		}
	}
}

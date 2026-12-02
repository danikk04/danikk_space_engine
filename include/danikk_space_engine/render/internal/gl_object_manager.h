#pragma once

#include<danikk_space_engine/default.h>

namespace danikk_space_engine
{
	void initGlObjectManager();

	namespace internal
	{
		uint32 glGenBuffer();

		void glDeleteBuffer(uint32 buffer);

		uint32 glGenTexture();

		void glDeletetexture(uint32 texture);

		uint32 glGenVertexArray();

		void  glDeleteVertexArray(uint32 vertex_array);

	}
}

#pragma once
#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	typedef mat2 uv_matrix;

	uv_matrix create_uv_matrix(
		uint x, uint y,
		uint width, uint height,
		uint texture_width, uint texture_height);

	uv_matrix create_uv_matrix(float x, float y, float scale);

	uv_matrix create_uv_matrix(float x, float y, float scale_x, float scale_y);

	extern uv_matrix fill_uv_matrix;

	namespace internal
	{
		void initUV();
	}

}

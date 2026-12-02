#include <danikk_space_engine/render/dynamic_mesh.h>
#include <danikk_framework/assert.h>
#include <danikk_framework/glm.h>

namespace danikk_space_engine
{

	uvec2 square_tex_coords[4]
	{
		uvec2(1, 0),
		uvec2(1, 1),
		uvec2(0, 1),
		uvec2(0, 0),
	};

	//в массиве из 4 элементов должны быть следующие индексы:
	//2, 3, 0
	//0, 1, 2
	gl_point_index_t square_end_indices[6]
	{
		2, 3, 0,
		0, 1, 2
	};

}

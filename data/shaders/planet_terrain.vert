#include<uniforms.glslh>
#include<vert.glslh>

layout(location = 10) uniform float terrain_transition_mask;
layout(location = 11) uniform float terrain_transition_face;
layout(location = 12) uniform float terrain_node_width;

vec3 terrainTransitionPosition(vec3 position)
{
	int active_faces = int(terrain_transition_mask);
	if(active_faces == 0)
	{
		return position;
	}
	int face = int(terrain_transition_face);
	if(face >= 0)
	{
		int axis = face / 2;
		float boundary = (face & 1) == 0 ? 0.0 : terrain_node_width;
		if(position[axis] == boundary)
		{
			return position;
		}
		position[axis] = boundary;
	}

	vec3 inward = vec3(0.0);
	for(int axis = 0; axis < 3; ++axis)
	{
		if(position[axis] == 0.0 || position[axis] == terrain_node_width)
		{
			bool high_face = position[axis] == terrain_node_width;
			int boundary_face = axis * 2 + (high_face ? 1 : 0);
			if((active_faces & (1 << boundary_face)) == 0)
			{
				return position;
			}
			inward[axis] = high_face ? -1.0 : 1.0;
		}
	}
	return position + inward * (terrain_node_width / 64.0);
}

void main()
{
	frag_uv = vertex_uv;
	frag_normal = mat3(transpose(inverse(view * world))) * vertex_normal;

	gl_Position = projection * view * world * vec4(terrainTransitionPosition(vertex_pos), 1.0f);
}

layout(location = 0) in vec3 vertex_pos;

out vec2 terrain_uv;

void main()
{
	terrain_uv = vertex_pos.xy * 0.5 + 0.5;
	gl_Position = vec4(vertex_pos, 1.0);
}

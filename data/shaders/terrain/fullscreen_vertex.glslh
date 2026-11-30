layout(location = 0) in vec3 vertex_pos;

out vec2 ray_ndc;

void main()
{
	ray_ndc = vertex_pos.xy;
	gl_Position = vec4(vertex_pos, 1.0);
}

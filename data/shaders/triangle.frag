#version 450

layout(location = 0) in vec2 fragment_uv;
layout(location = 0) out vec4 fragment_color;

void main()
{
	fragment_color = vec4(vec3(0.92, 0.58, 0.22) * (0.85 + fragment_uv.y * 0.15), 1.0);
}

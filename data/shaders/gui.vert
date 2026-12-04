#version 450

layout(location = 0) in vec3 position;
layout(location = 1) in vec2 uv;
layout(location = 2) in vec4 color;
layout(location = 0) out vec2 fragment_uv;
layout(location = 1) out vec4 fragment_color;

void main()
{
	gl_Position = vec4(position, 1.0);
	fragment_uv = uv;
	fragment_color = color;
}

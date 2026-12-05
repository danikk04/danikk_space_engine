#version 450

layout(set = 0, binding = 13) uniform sampler2D low_resolution_planet;
layout(location = 0) in vec2 texture_coordinate;
layout(location = 0) out vec4 output_color;

void main()
{
	output_color = texture(low_resolution_planet, texture_coordinate);
}

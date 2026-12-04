#version 450

layout(set = 0, binding = 0) uniform sampler2D font_atlas;
layout(location = 0) in vec2 fragment_uv;
layout(location = 1) in vec4 fragment_color;
layout(location = 0) out vec4 output_color;

void main()
{
	float glyph_coverage = fragment_uv.x < 0.0 ? 1.0 : 1.0 - texture(font_atlas, fragment_uv).r;
	output_color = vec4(fragment_color.rgb, fragment_color.a * glyph_coverage);
}

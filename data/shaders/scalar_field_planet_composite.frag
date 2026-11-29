in vec2 terrain_uv;
out vec4 out_color;

layout(binding = 0) uniform sampler2D terrain_color;
layout(binding = 1) uniform sampler2D terrain_depth;

void main()
{
	ivec2 size = textureSize(terrain_color, 0);
	ivec2 texel = clamp(ivec2(terrain_uv * vec2(size)), ivec2(0), size - 1);
	vec4 color = texelFetch(terrain_color, texel, 0);
	if(color.a == 0.0)
	{
		discard;
	}
	out_color = color;
	gl_FragDepth = texelFetch(terrain_depth, texel, 0).r;
}

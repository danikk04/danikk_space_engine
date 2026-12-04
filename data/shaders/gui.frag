layout(binding = 0) uniform sampler2D atlas;

in vec2 uv;
flat in vec4 color;
out vec4 out_color;

void main()
{
	out_color = uv.x < 0.0 ? color : color * texture(atlas, uv);
}

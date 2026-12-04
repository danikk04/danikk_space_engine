layout(location = 0) in vec2 instance_position;
layout(location = 1) in vec2 instance_size;
layout(location = 2) in vec4 instance_uv;
layout(location = 3) in vec4 instance_color;

layout(location = 0) uniform vec2 inverse_window_size;

out vec2 uv;
flat out vec4 color;

void main()
{
	const vec2 corners[4] = vec2[4](vec2(0, 0), vec2(0, 1), vec2(1, 0), vec2(1, 1));
	vec2 corner = corners[gl_VertexID];
	vec2 screen = (instance_position + corner * instance_size) * inverse_window_size;
	gl_Position = vec4(screen * vec2(2, -2) + vec2(-1, 1), 0, 1);
	uv = mix(instance_uv.xy, instance_uv.zw, corner);
	color = instance_color;
}

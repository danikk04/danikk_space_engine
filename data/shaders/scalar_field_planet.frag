#include "terrain/common.glslh"

layout(binding = 12) uniform sampler2D local_terrain_hit;

void main()
{
	vec3 direction = normalize(ray_forward + ray_ndc.x * ray_right + ray_ndc.y * ray_up);
	float forward_fraction = dot(direction, ray_forward);
	if(shouldRebaseRay(forward_fraction))
	{
		discard;
	}
	ivec2 hit_size = textureSize(local_terrain_hit, 0);
	ivec2 hit_texel = clamp(ivec2((ray_ndc * 0.5 + 0.5) * vec2(hit_size)), ivec2(0), hit_size - 1);
	vec4 local_hit = texelFetch(local_terrain_hit, hit_texel, 0);
	if(local_hit.a <= 0.0)
	{
		discard;
	}
	out_color = vec4(local_hit.rgb, 1.0);
	float view_depth = local_hit.a * forward_fraction;
	if(view_depth >= far_clip)
	{
		gl_FragDepth = 1.0;
		return;
	}
	vec4 clip = projection * vec4(0.0, 0.0, -view_depth, 1.0);
	gl_FragDepth = clamp(clip.z / clip.w * 0.5 + 0.5, 0.0, 1.0);
}

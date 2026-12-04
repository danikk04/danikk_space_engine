in vec2 ray_ndc;
out vec4 out_color;

#include "terrain/layout.glslh"
#include "uniforms/terrain_camera.glslh"
#include "uniforms/terrain_hit.glslh"
#include "uniforms/terrain_water.glslh"
#include "uniforms/terrain_water_composite.glslh"
#include "terrain/depth.glslh"

vec3 shadeWater(vec3 direction, float distance)
{
	vec3 normal = normalize(sea_sphere.xyz * (sea_sphere.w + camera_sea_altitude) + direction * distance);
	vec3 deep_color = vec3(0.025, 0.13, 0.28);
	float grazing = pow(1.0 - clamp(abs(dot(normal, direction)), 0.0, 1.0), 5.0);
	return mix(deep_color, vec3(0.29, 0.46, 0.65), grazing * 0.65);
}

void main()
{
	ivec2 hit_size = textureSize(water_hit_texture, 0);
	ivec2 hit_texel = clamp(ivec2((ray_ndc * 0.5 + 0.5) * vec2(hit_size)), ivec2(0), hit_size - 1);
	vec2 water_interval = texelFetch(water_hit_texture, hit_texel, 0).rg;
	float water_entry = water_interval.x;
	if(water_entry <= 0.0)
	{
		discard;
	}
	vec2 terrain_ray_ndc = ((vec2(hit_texel) + 0.5) / vec2(hit_size)) * 2.0 - 1.0;
	vec3 direction = normalize(ray_forward + terrain_ray_ndc.x * ray_right + terrain_ray_ndc.y * ray_up);
	float forward_fraction = dot(direction, ray_forward);
	float start = near_clip / forward_fraction;
	float water_end = water_interval.y;
	float ground_hit = texelFetch(local_terrain_hit, hit_texel, 0).a;
	float ground_depth = ground_hit > 0.0 ? terrainFragmentDepth(ground_hit * forward_fraction) : 1.0;
	float scene_depth = texelFetch(scene_depth_texture, hit_texel, 0).r;
	// Terrain depth already capped the recorded interval. Use scene depth for nearer objects.
	const float depth_tolerance = 2.0 / 16777215.0;
	if(scene_depth < ground_depth - depth_tolerance)
	{
		float scene_view_depth = near_clip * far_clip / (near_clip + (1.0 - scene_depth) * (far_clip - near_clip));
		float scene_distance = scene_view_depth / forward_fraction;
		if(scene_distance <= water_entry)
		{
			discard;
		}
		water_end = min(water_end, scene_distance);
	}
	float water_transparency = 1.0 - smoothstep(100.0, 200.0, camera_sea_altitude);
	float path_length = max(0.0, water_end - water_entry);
	bool underwater = water_entry <= start;
	vec3 water_color = underwater ? vec3(0.025, 0.13, 0.20) : shadeWater(direction, water_entry);
	float opacity = 1.0 - 0.5 * clamp(1.0 - path_length / water_trace_distance, 0.0, 1.0) * water_transparency;
	out_color = vec4(water_color, opacity);
	gl_FragDepth = underwater ? 0.0 : terrainFragmentDepth(water_entry * forward_fraction);
}

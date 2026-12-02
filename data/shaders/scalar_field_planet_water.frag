in vec2 ray_ndc;
out vec4 out_color;

#include "terrain/layout.glslh"
#include "uniforms/terrain_camera.glslh"
#include "uniforms/terrain_hit.glslh"
#include "uniforms/terrain_water.glslh"

const float water_trace_distance = 5.0;

bool intersectSeaSphere(vec3 direction, out vec2 interval)
{
	// Fluid density is sea radius minus radial distance, so its zero surface is this sphere.
	float half_b = (sea_sphere.w + camera_sea_altitude) * dot(sea_sphere.xyz, direction);
	float c = camera_sea_altitude * (2.0 * sea_sphere.w + camera_sea_altitude);
	float discriminant = half_b * half_b - c;
	if(discriminant <= 0.0)
	{
		return false;
	}
	float root = sqrt(discriminant);
	interval = vec2(-half_b - root, -half_b + root);
	return true;
}

vec3 shadeWater(vec3 direction, float distance)
{
	vec3 normal = normalize(sea_sphere.xyz * (sea_sphere.w + camera_sea_altitude) + direction * distance);
	vec3 deep_color = vec3(0.025, 0.13, 0.28);
	float grazing = pow(1.0 - clamp(abs(dot(normal, direction)), 0.0, 1.0), 5.0);
	return mix(deep_color, vec3(0.29, 0.46, 0.65), grazing * 0.65);
}

void main()
{
	if(camera_inside_terrain != 0)
	{
		discard;
	}
	ivec2 hit_size = textureSize(local_terrain_hit, 0);
	ivec2 hit_texel = clamp(ivec2((ray_ndc * 0.5 + 0.5) * vec2(hit_size)), ivec2(0), hit_size - 1);
	vec2 terrain_ray_ndc = ((vec2(hit_texel) + 0.5) / vec2(hit_size)) * 2.0 - 1.0;
	vec3 direction = normalize(ray_forward + terrain_ray_ndc.x * ray_right + terrain_ray_ndc.y * ray_up);
	vec3 pixel_direction = normalize(ray_forward + ray_ndc.x * ray_right + ray_ndc.y * ray_up);
	float ray_forward_fraction = dot(direction, ray_forward);
	float pixel_forward_fraction = dot(pixel_direction, ray_forward);
	float start = near_clip / ray_forward_fraction;
	float maximum_distance = max(far_clip / ray_forward_fraction, terrain_ray_distance);
	vec2 sea_interval;
	if(!intersectSeaSphere(direction, sea_interval) || sea_interval.y <= start || sea_interval.x > maximum_distance)
	{
		discard;
	}
	float water_entry = max(sea_interval.x, start);
	vec4 ground_hit = texelFetch(local_terrain_hit, hit_texel, 0);
	ivec2 depth_size = textureSize(scene_depth_texture, 0);
	ivec2 depth_texel = clamp(ivec2((ray_ndc * 0.5 + 0.5) * vec2(depth_size)), ivec2(0), depth_size - 1);
	float scene_depth = texelFetch(scene_depth_texture, depth_texel, 0).r;
	float scene_distance = maximum_distance;
	float scene_view_depth = far_clip;
	bool has_scene_hit = scene_depth < 1.0;
	if(has_scene_hit)
	{
		scene_view_depth = near_clip * far_clip / (far_clip - scene_depth * (far_clip - near_clip));
		scene_distance = scene_view_depth / pixel_forward_fraction;
	}
	float water_view_depth = water_entry * pixel_forward_fraction;
	if(has_scene_hit && water_view_depth > scene_view_depth)
	{
		discard;
	}
	float water_end = min(sea_interval.y, min(water_entry + water_trace_distance, scene_distance));
	if(ground_hit.a > 0.0)
	{
		if(water_entry > ground_hit.a)
		{
			discard;
		}
		water_end = min(water_end, ground_hit.a);
	}
	float path_length = max(0.0, water_end - water_entry);
	bool underwater = sea_interval.x <= start;
	vec3 water_color = underwater ? vec3(0.025, 0.13, 0.20) : shadeWater(direction, water_entry);
	float water_transparency = 1.0 - smoothstep(100.0, 200.0, camera_sea_altitude);
	float opacity = 1.0 - 0.5 * clamp(1.0 - path_length / water_trace_distance, 0.0, 1.0) * water_transparency;
	out_color = vec4(water_color, opacity);
	float hit_distance = underwater ? near_clip / pixel_forward_fraction : water_entry;
	float view_depth = hit_distance * pixel_forward_fraction;
	if(view_depth >= far_clip)
	{
		gl_FragDepth = 1.0;
		return;
	}
	vec4 clip = projection * vec4(0.0, 0.0, -view_depth, 1.0);
	gl_FragDepth = clamp(clip.z / clip.w * 0.5 + 0.5, 0.0, 1.0);
}

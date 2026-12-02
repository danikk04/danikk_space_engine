in vec2 ray_ndc;
out vec4 out_color;

#include "terrain/layout.glslh"
#include "uniforms/terrain_camera.glslh"
#include "uniforms/terrain_hit.glslh"
#include "uniforms/terrain_water.glslh"
#include "terrain/depth.glslh"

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
	// Compute the smaller root without subtracting nearly equal distances.
	float root = sqrt(discriminant);
	float large_root = half_b <= 0.0 ? -half_b + root : -half_b - root;
	float small_root = c / large_root;
	interval = vec2(min(large_root, small_root), max(large_root, small_root));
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
	float ray_forward_fraction = dot(direction, ray_forward);
	float start = near_clip / ray_forward_fraction;
	float maximum_distance = max(far_clip / ray_forward_fraction, terrain_ray_distance);
	vec2 sea_interval;
	if(!intersectSeaSphere(direction, sea_interval) || sea_interval.y <= start || sea_interval.x > maximum_distance)
	{
		discard;
	}
	float water_entry = max(sea_interval.x, start);
	vec4 ground_hit = texelFetch(local_terrain_hit, hit_texel, 0);
	bool has_ground_hit = ground_hit.a > 0.0;
	if(has_ground_hit && ground_hit.a <= water_entry)
	{
		discard;
	}
	float water_end = min(sea_interval.y, water_entry + water_trace_distance);
	if(has_ground_hit)
	{
		water_end = min(water_end, ground_hit.a);
	}
	float scene_depth = texelFetch(scene_depth_texture, hit_texel, 0).r;
	float ground_depth = has_ground_hit ? terrainFragmentDepth(ground_hit.a * ray_forward_fraction) : 1.0;
	// Use the depth buffer for objects in front of the terrain. The terrain hit already has a linear distance.
	const float depth_tolerance = 2.0 / 16777215.0;
	if(scene_depth < ground_depth - depth_tolerance)
	{
		float scene_view_depth = near_clip * far_clip / (near_clip + (1.0 - scene_depth) * (far_clip - near_clip));
		water_end = min(water_end, scene_view_depth / ray_forward_fraction);
	}
	float path_length = max(0.0, water_end - water_entry);
	bool underwater = sea_interval.x <= start;
	vec3 water_color = underwater ? vec3(0.025, 0.13, 0.20) : shadeWater(direction, water_entry);
	float water_transparency = 1.0 - smoothstep(100.0, 200.0, camera_sea_altitude);
	float opacity = 1.0 - 0.5 * clamp(1.0 - path_length / water_trace_distance, 0.0, 1.0) * water_transparency;
	out_color = vec4(water_color, opacity);
	gl_FragDepth = underwater ? 0.0 : terrainFragmentDepth(water_entry * ray_forward_fraction);
}

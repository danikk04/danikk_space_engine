#include "terrain/common.glslh"

layout(location = 160) uniform dvec3 global_camera_position;
layout(location = 153) uniform int water_only_pass;
layout(binding = 12) uniform sampler2D local_terrain_hit;
layout(binding = 14) uniform sampler2D scene_depth_texture;

float traceDensity(int lod, int parent, vec3 ray_offset)
{
	return globalDensity(ray_offset);
}

#include "terrain/traverse.glslh"

bool findGlobalSurface(vec3 direction, float start, float end, out float hit_distance)
{
	float reference_radius = global_shell.x;
	float shell_half_width = global_shell.y;
	float altitude = ray_global_altitude;
	vec2 outer;
	if(!intersectSphere(direction, reference_radius + shell_half_width, altitude - shell_half_width, outer))
	{
		return false;
	}
	start = max(start, outer.x);
	end = min(end, outer.y);
	if(start >= end)
	{
		return false;
	}

	// The shell includes the procedural relief and the interpolation footprint.
	// Every sample inside its inner sphere is solid.
	vec2 inner;
	if(reference_radius > shell_half_width && intersectSphere(direction, reference_radius - shell_half_width, altitude + shell_half_width, inner))
	{
		float first_end = min(end, inner.x);
		if(start < first_end && findSurface(lod_count, lod_count, direction, start, first_end, global_window.w * 0.5, maximum_global_steps, hit_distance))
		{
			return true;
		}
		start = max(start, inner.y);
	}
	return start < end && findSurface(lod_count, lod_count, direction, start, end, global_window.w * 0.5, maximum_global_steps, hit_distance);
}

bool preparePlanetRay(out vec3 direction, out float forward_fraction, out float start, out float maximum_distance,
	out double ray_base_distance, out bool distant)
{
	direction = normalize(ray_forward + ray_ndc.x * ray_right + ray_ndc.y * ray_up);
	forward_fraction = dot(direction, ray_forward);
	start = near_clip / forward_fraction;
	maximum_distance = max(far_clip / forward_fraction, terrain_ray_distance);
	setupTerrainRay();
	ray_base_distance = 0.0;
	distant = shouldRebaseRay(forward_fraction);
	if(distant)
	{
		// Rebase once before marching to keep far-field sampling precise.
		dvec3 precise_direction = normalize(dvec3(direction));
		double closest_distance = -dot(global_camera_position, precise_direction);
		double outer_radius = double(global_shell.x) + double(global_shell.y);
		dvec3 closest_position = global_camera_position + precise_direction * closest_distance;
		if(closest_distance <= 0.0 || dot(closest_position, closest_position) > outer_radius * outer_radius)
		{
			return false;
		}
		ray_base_distance = closest_distance - outer_radius;
		dvec3 ray_origin = closest_position - precise_direction * outer_radius;
		double origin_radius = length(ray_origin);
		ray_radial_up = vec3(ray_origin / origin_radius);
		ray_global_altitude = float(origin_radius - double(global_shell.x));
		ray_sea_altitude = float(origin_radius - double(sea_sphere.w));
		global_sample_origin = vec3(ray_origin / double(global_window.w) + (dvec3(textureSize(global_relief, 0)) - 1.0) * 0.5);
		start = max(0.0, float(double(start) - ray_base_distance));
		maximum_distance = float(2.0 * outer_radius);
	}
	return true;
}

bool findRayGround(vec3 direction, float start, float maximum_distance, bool distant,
	out float ground_distance, out vec3 ground_color)
{
	vec4 local_hit = vec4(0.0);
	if(!distant && first_raycast_lod < lod_count)
	{
		ivec2 hit_size = textureSize(local_terrain_hit, 0);
		ivec2 hit_texel = clamp(ivec2((ray_ndc * 0.5 + 0.5) * vec2(hit_size)), ivec2(0), hit_size - 1);
		local_hit = texelFetch(local_terrain_hit, hit_texel, 0);
	}
	ground_distance = local_hit.a;
	ground_color = local_hit.rgb;
	if(ground_distance > 0.0)
	{
		return true;
	}
	float global_start = distant ? start : max(start, localWindowExit(direction));
	if(!findGlobalSurface(direction, global_start, maximum_distance, ground_distance))
	{
		return false;
	}
	vec3 position = direction * ground_distance;
	vec3 normal = surfaceNormal(lod_count, lod_count, position, direction, global_window.w * 0.5);
	ground_color = globalTerrainColor(position) * terrainBrightness(normal);
	return true;
}

bool traceWaterSurface(vec3 direction, float forward_fraction, float start, float maximum_distance,
	double ray_base_distance, bool distant,
	out vec3 color, out float opacity, out float hit_distance)
{
	if(camera_inside_terrain != 0)
	{
		return false;
	}
	vec3 water = traceThroughWater(direction, start, maximum_distance);
	float water_entry = water.x;
	if(water_entry < 0.0)
	{
		return false;
	}
	float ground_distance;
	vec3 ground_color;
	bool ground_hit = findRayGround(direction, start, maximum_distance, distant, ground_distance, ground_color);
	if(ground_hit && ground_distance < water_entry - 1.0)
	{
		return false;
	}
	ivec2 depth_size = textureSize(scene_depth_texture, 0);
	ivec2 depth_texel = clamp(ivec2((ray_ndc * 0.5 + 0.5) * vec2(depth_size)), ivec2(0), depth_size - 1);
	float scene_depth = texelFetch(scene_depth_texture, depth_texel, 0).r;
	float scene_distance = maximum_distance;
	if(scene_depth < 1.0)
	{
		float scene_view_depth = near_clip * far_clip / (far_clip - scene_depth * (far_clip - near_clip));
		scene_distance = scene_view_depth / forward_fraction - float(ray_base_distance);
	}
	float water_end = min(water.y, min(water.z, scene_distance));
	if(ground_hit)
	{
		water_end = min(water_end, ground_distance);
	}
	float path_length = max(0.0, water_end - water_entry);
	bool underwater = water_entry <= start;
	color = underwater ? vec3(0.025, 0.13, 0.20) : shadeWater(direction, water_entry);
	opacity = 1.0 - waterTransmission(path_length);
	hit_distance = underwater ? start : water_entry;
	return true;
}

void writeRayDepth(double ray_base_distance, float hit_distance, float forward_fraction)
{
	float view_depth = float(ray_base_distance + double(hit_distance)) * forward_fraction;
	if(view_depth >= far_clip)
	{
		gl_FragDepth = 1.0;
		return;
	}
	vec4 clip = projection * vec4(0.0, 0.0, -view_depth, 1.0);
	gl_FragDepth = clamp(clip.z / clip.w * 0.5 + 0.5, 0.0, 1.0);
}

void main()
{
	vec3 direction;
	float forward_fraction;
	float start;
	float maximum_distance;
	double ray_base_distance;
	bool distant;
	if(!preparePlanetRay(direction, forward_fraction, start, maximum_distance, ray_base_distance, distant))
	{
		discard;
	}
	vec3 color;
	float opacity;
	float hit_distance;
	if(water_only_pass != 0)
	{
		if(!traceWaterSurface(direction, forward_fraction, start, maximum_distance, ray_base_distance, distant,
			color, opacity, hit_distance))
		{
			discard;
		}
	}
	else
	{
		float ground_distance;
		vec3 ground_color;
		if(!findRayGround(direction, start, maximum_distance, distant, ground_distance, ground_color))
		{
			discard;
		}
		color = ground_color;
		opacity = 1.0;
		hit_distance = ground_distance;
	}
	out_color = vec4(color, opacity);
	writeRayDepth(ray_base_distance, hit_distance, forward_fraction);
}

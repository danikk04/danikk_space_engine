in vec2 ray_ndc;
out vec4 out_color;

layout(location = 5) uniform mat4 projection;
layout(location = 11) uniform vec3 ray_forward;
layout(location = 12) uniform vec3 ray_right;
layout(location = 13) uniform vec3 ray_up;
layout(location = 15) uniform float near_clip;
layout(location = 16) uniform float far_clip;
layout(location = 57) uniform int lod_states[16];
layout(location = 89) uniform int first_raycast_lod;
layout(location = 90) uniform int lod_count;
layout(location = 154) uniform int camera_inside_terrain;
layout(location = 155) uniform float terrain_ray_distance;
layout(location = 156) uniform vec4 sea_sphere;
layout(location = 157) uniform float camera_sea_altitude;
layout(binding = 12) uniform sampler2D local_terrain_hit;
layout(binding = 14) uniform sampler2D scene_depth_texture;

const int cells_per_lod = 32;
const int empty_density = 1;
const float water_trace_distance = 5.0;

float ray_sea_altitude;
vec3 ray_radial_up;

bool shouldSkipWaterRay(float forward_fraction)
{
	float local_reach = sqrt(3.0) * float(cells_per_lod) * exp2(float(lod_count - 1));
	if(camera_sea_altitude <= max(local_reach, far_clip / forward_fraction))
	{
		return false;
	}
	for(int lod = first_raycast_lod; lod < lod_count; )
	{
		if(lod_states[lod] != empty_density)
		{
			return false;
		}
		int next = lod + 1;
		while(next < lod_count && lod_states[next] == 0)
		{
			++next;
		}
		lod = next;
	}
	return true;
}

bool intersectSeaSphere(vec3 direction, out vec2 interval)
{
	float radius = sea_sphere.w;
	float b = (radius + ray_sea_altitude) * dot(ray_radial_up, direction);
	float c = ray_sea_altitude * (2.0 * radius + ray_sea_altitude);
	float discriminant = b * b - c;
	if(discriminant <= 0.0)
	{
		return false;
	}
	float root = sqrt(discriminant);
	float distance = -b - (b >= 0.0 ? root : -root);
	float other_distance = c / distance;
	interval = vec2(min(distance, other_distance), max(distance, other_distance));
	return true;
}

vec3 waterInterval(vec3 direction, float start, float maximum_distance)
{
	vec2 interval;
	if(!intersectSeaSphere(direction, interval) || interval.y <= start || interval.x > maximum_distance)
	{
		return vec3(-1.0, -1.0, maximum_distance);
	}
	float entry = max(0.0, interval.x);
	float cutoff = entry + water_trace_distance;
	float limit = cutoff <= interval.y ? min(maximum_distance, cutoff) : maximum_distance;
	return vec3(entry, interval.y, limit);
}

vec3 shadeWater(vec3 direction, float distance)
{
	vec3 normal = normalize(ray_radial_up * (sea_sphere.w + ray_sea_altitude) + direction * distance);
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
	vec3 direction = normalize(ray_forward + ray_ndc.x * ray_right + ray_ndc.y * ray_up);
	float forward_fraction = dot(direction, ray_forward);
	if(shouldSkipWaterRay(forward_fraction))
	{
		discard;
	}
	ray_radial_up = sea_sphere.xyz;
	ray_sea_altitude = camera_sea_altitude;
	float start = near_clip / forward_fraction;
	float maximum_distance = max(far_clip / forward_fraction, terrain_ray_distance);
	vec3 water = waterInterval(direction, start, maximum_distance);
	float water_entry = water.x;
	if(water_entry < 0.0)
	{
		discard;
	}
	ivec2 hit_size = textureSize(local_terrain_hit, 0);
	ivec2 hit_texel = clamp(ivec2((ray_ndc * 0.5 + 0.5) * vec2(hit_size)), ivec2(0), hit_size - 1);
	vec4 ground_hit = texelFetch(local_terrain_hit, hit_texel, 0);
	if(ground_hit.a > 0.0 && ground_hit.a < water_entry - 1.0)
	{
		discard;
	}
	ivec2 depth_size = textureSize(scene_depth_texture, 0);
	ivec2 depth_texel = clamp(ivec2((ray_ndc * 0.5 + 0.5) * vec2(depth_size)), ivec2(0), depth_size - 1);
	float scene_depth = texelFetch(scene_depth_texture, depth_texel, 0).r;
	float scene_distance = maximum_distance;
	if(scene_depth < 1.0)
	{
		float scene_view_depth = near_clip * far_clip / (far_clip - scene_depth * (far_clip - near_clip));
		scene_distance = scene_view_depth / forward_fraction;
	}
	float water_end = min(water.y, min(water.z, scene_distance));
	if(ground_hit.a > 0.0)
	{
		water_end = min(water_end, ground_hit.a);
	}
	float path_length = max(0.0, water_end - water_entry);
	bool underwater = water_entry <= start;
	vec3 color = underwater ? vec3(0.025, 0.13, 0.20) : shadeWater(direction, water_entry);
	float water_transparency = 1.0 - smoothstep(100.0, 200.0, camera_sea_altitude);
	float opacity = 1.0 - 0.5 * clamp(1.0 - path_length / water_trace_distance, 0.0, 1.0) * water_transparency;
	out_color = vec4(color, opacity);
	float hit_distance = underwater ? start : water_entry;
	float view_depth = hit_distance * forward_fraction;
	if(view_depth >= far_clip)
	{
		gl_FragDepth = 1.0;
		return;
	}
	vec4 clip = projection * vec4(0.0, 0.0, -view_depth, 1.0);
	gl_FragDepth = clamp(clip.z / clip.w * 0.5 + 0.5, 0.0, 1.0);
}

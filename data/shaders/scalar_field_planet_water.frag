#include "terrain/common.glslh"
#include "terrain/lod_grid.glslh"
#include "uniforms/terrain_hit.glslh"
#include "uniforms/terrain_water.glslh"
#include "terrain/depth.glslh"

const float water_trace_distance = 5.0;

bool intersectSeaSphere(vec3 direction, out vec2 interval)
{
	// The sea sphere bounds the search interval for the baked ocean volume.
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

float rawOceanFloorDepth(int lod, vec3 position)
{
	vec3 texel = clamp(position, vec3(0.0), vec3(cells_per_lod));
	texel.z += float(lod * samples_per_lod);
	return textureLod(ocean_floor_depth_atlas, (texel + 0.5) / vec3(textureSize(ocean_floor_depth_atlas, 0)), 0.0).r
		* lod_windows[lod].w;
}

bool isWater(int lod, int parent, vec3 ray_offset)
{
	vec3 position = lodPosition(lod, ray_offset);
	float floor_depth = rawOceanFloorDepth(lod, position);
	if(parent < lod_count)
	{
		float weight = transitionWeight(lod, parent, position, ray_offset);
		if(weight > 0.0)
		{
			floor_depth = mix(floor_depth, rawOceanFloorDepth(parent, lodPosition(parent, ray_offset)), weight);
		}
	}
	// The ray is already inside the sea sphere. Reconstruct radial depth without large subtractions.
	float camera_radius = sea_sphere.w + camera_sea_altitude;
	vec3 camera_position = sea_sphere.xyz * camera_radius;
	float radius_sum = length(camera_position + ray_offset) + camera_radius;
	float radial_delta = dot(ray_offset, 2.0 * camera_position + ray_offset) / max(radius_sum, 1e-6);
	float sea_depth = max(0.0, -camera_sea_altitude - radial_delta);
	return sea_depth < floor_depth;
}

float refineWaterBoundary(int lod, int parent, vec3 direction, float low, float high, bool low_is_water)
{
	for(int refinement = 0; refinement < 16 && high - low > 0.005; ++refinement)
	{
		float middle = low + (high - low) * 0.5;
		if(middle == low || middle == high)
		{
			break;
		}
		if(isWater(lod, parent, direction * middle) == low_is_water)
		{
			low = middle;
		}
		else
		{
			high = middle;
		}
	}
	return low + (high - low) * 0.5;
}

bool findWater(vec3 direction, float start, float limit, bool entry_only, out vec2 interval)
{
	interval = vec2(0.0);
	bool found = false;
	for(int lod = first_raycast_lod; lod < lod_count && start < limit; )
	{
		int parent = nextReadyLod(lod);
		float entry = start;
		float end = limit;
		if(intersectLodWindow(lod, direction, entry, end))
		{
			bool wet_at_entry = isWater(lod, parent, direction * entry);
			if(found && (!wet_at_entry || entry > start))
			{
				return true;
			}
			if(!found && wet_at_entry)
			{
				found = true;
				interval = vec2(entry);
				if(entry_only)
				{
					return true;
				}
				limit = min(limit, entry + water_trace_distance);
				end = min(end, limit);
			}

			float previous = entry;
			float step = lod_windows[lod].w * 0.5;
			for(int index = 1; index <= maximum_steps && previous < end; ++index)
			{
				float distance = min(entry + float(index) * step, end);
				bool wet = isWater(lod, parent, direction * distance);
				if(wet != found)
				{
					float boundary = refineWaterBoundary(lod, parent, direction, previous, distance, found);
					if(found)
					{
						interval.y = boundary;
						return true;
					}
					found = true;
					interval = vec2(boundary);
					if(entry_only)
					{
						return true;
					}
					limit = min(limit, boundary + water_trace_distance);
					end = min(end, limit);
				}
				previous = min(distance, end);
			}
			if(found)
			{
				interval.y = end;
			}
			start = end;
		}
		lod = parent;
	}
	return found;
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
	float search_start = max(sea_interval.x, start);
	float search_end = min(sea_interval.y, maximum_distance);
	vec4 ground_hit = texelFetch(local_terrain_hit, hit_texel, 0);
	bool has_ground_hit = ground_hit.a > 0.0;
	if(has_ground_hit)
	{
		search_end = min(search_end, ground_hit.a);
	}
	float scene_depth = texelFetch(scene_depth_texture, hit_texel, 0).r;
	float ground_depth = has_ground_hit ? terrainFragmentDepth(ground_hit.a * ray_forward_fraction) : 1.0;
	// Use the depth buffer for objects in front of the terrain. The terrain hit already has a linear distance.
	const float depth_tolerance = 2.0 / 16777215.0;
	if(scene_depth < ground_depth - depth_tolerance)
	{
		float scene_view_depth = near_clip * far_clip / (near_clip + (1.0 - scene_depth) * (far_clip - near_clip));
		search_end = min(search_end, scene_view_depth / ray_forward_fraction);
	}
	float water_transparency = 1.0 - smoothstep(100.0, 200.0, camera_sea_altitude);
	vec2 water_interval;
	if(search_end <= search_start || !findWater(direction, search_start, search_end, water_transparency <= 0.0, water_interval))
	{
		discard;
	}
	float water_entry = water_interval.x;
	float path_length = max(0.0, water_interval.y - water_entry);
	bool underwater = water_entry <= start;
	vec3 water_color = underwater ? vec3(0.025, 0.13, 0.20) : shadeWater(direction, water_entry);
	float opacity = 1.0 - 0.5 * clamp(1.0 - path_length / water_trace_distance, 0.0, 1.0) * water_transparency;
	out_color = vec4(water_color, opacity);
	gl_FragDepth = underwater ? 0.0 : terrainFragmentDepth(water_entry * ray_forward_fraction);
}

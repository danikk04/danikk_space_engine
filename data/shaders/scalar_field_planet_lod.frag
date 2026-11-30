#include "terrain/common.glslh"

layout(location = 17) uniform vec3 material_colors[8];
layout(binding = 0) uniform sampler3D density_atlas;
layout(binding = 1) uniform usampler3D material_atlas;
layout(binding = 2) uniform sampler2D material_textures[8];

const float detail_fade_start = 256.0;
const float detail_fade_end = 2048.0;

vec3 lodPosition(int lod, vec3 ray_offset)
{
	return lod_windows[lod].xyz + ray_offset / lod_windows[lod].w;
}

float rawDensity(int lod, vec3 position)
{
	vec3 texel = clamp(position, vec3(0.0), vec3(cells_per_lod));
	texel.z += float(lod * samples_per_lod);
	return textureLod(density_atlas, (texel + 0.5) / vec3(textureSize(density_atlas, 0)), 0.0).r * lod_windows[lod].w;
}

float transitionWeight(int lod, vec3 position)
{
	vec3 edge_distance = min(position - lod_minimums[lod], lod_maximums[lod] - position);
	float distance = min(edge_distance.x, min(edge_distance.y, edge_distance.z));
	return 1.0 - smoothstep(0.0, transition_cells, distance);
}

float traceDensity(int lod, int parent, vec3 ray_offset)
{
	vec3 position = lodPosition(lod, ray_offset);
	float density = rawDensity(lod, position);
	float weight = transitionWeight(lod, position);
	if(weight > 0.0)
	{
		float parent_density = parent == lod_count ? globalDensity(ray_offset) : rawDensity(parent, lodPosition(parent, ray_offset));
		density = mix(density, parent_density, weight);
	}
	return density;
}

#include "terrain/traverse.glslh"

uint surfaceMaterial(int lod, vec3 position)
{
	position = clamp(position, vec3(0.0), vec3(cells_per_lod));
	ivec3 cell = min(ivec3(position), ivec3(cells_per_lod - 1));
	ivec3 first_texel = cell + ivec3(0, 0, lod * samples_per_lod);
	uint nearest_material = 0u;
	float nearest_distance = 4.0;
	for(int corner = 0; corner < 8; ++corner)
	{
		ivec3 offset = ivec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
		uint id = texelFetch(material_atlas, first_texel + offset, 0).r;
		vec3 delta = position - vec3(cell + offset);
		float distance = dot(delta, delta);
		if(id != 0u && distance < nearest_distance)
		{
			nearest_material = id;
			nearest_distance = distance;
		}
	}
	return nearest_material;
}

vec3 sampleMaterialTexture(uint material, vec2 coordinates)
{
	// Sampler-array indices must be uniform. Each branch selects a constant index.
	switch(material)
	{
		case 1u: return textureLod(material_textures[1], coordinates, 0.0).rgb;
		case 2u: return textureLod(material_textures[2], coordinates, 0.0).rgb;
		case 3u: return textureLod(material_textures[3], coordinates, 0.0).rgb;
		case 4u: return textureLod(material_textures[4], coordinates, 0.0).rgb;
		case 5u: return textureLod(material_textures[5], coordinates, 0.0).rgb;
		case 7u: return textureLod(material_textures[7], coordinates, 0.0).rgb;
		default: return vec3(1.0);
	}
}

vec2 textureCoordinates(vec3 position, vec3 normal)
{
	vec3 weights = abs(normal);
	if(weights.x >= weights.y && weights.x >= weights.z)
	{
		return position.zy;
	}
	if(weights.y >= weights.z)
	{
		return position.xz;
	}
	return position.xy;
}

bool findLocalTerrain(vec3 direction, float start, float maximum_distance, out float hit_distance, out int hit_lod, out int hit_parent)
{
	for(int lod = first_raycast_lod; lod < lod_count && start < maximum_distance; )
	{
		int parent = nextReadyLod(lod);
		float end = min(exitDistance(lod, direction, 0.0), maximum_distance);
		float trace_start = start;
		if(lod_states[lod] != mixed_density)
		{
			if(parent < lod_count && lod_states[lod] == lod_states[parent])
			{
				start = max(start, end);
				lod = parent;
				continue;
			}
			vec3 origin = lod_windows[lod].xyz;
			if(all(greaterThanEqual(origin, lod_minimums[lod] + transition_cells))
				&& all(lessThanEqual(origin, lod_maximums[lod] - transition_cells)))
			{
				trace_start = max(trace_start, exitDistance(lod, direction, transition_cells));
			}
		}
		if(trace_start < end && findSurface(lod, parent, direction, trace_start, end, lod_windows[lod].w * 0.5, maximum_steps, hit_distance))
		{
			hit_lod = lod;
			hit_parent = parent;
			return true;
		}
		start = max(start, end);
		lod = parent;
	}
	return false;
}

vec3 localTerrainColor(int hit_lod, int hit_parent, vec3 position, vec3 normal)
{
	float distance = length(position);
	float global_fade_start = max(detail_fade_end, global_window.w);
	float global_weight = smoothstep(global_fade_start, 2.0 * global_fade_start, distance);
	if(global_weight >= 1.0)
	{
		return globalTerrainColor(position);
	}
	vec3 local_position = lodPosition(hit_lod, position);
	uint material = surfaceMaterial(hit_lod, local_position);
	float transition = transitionWeight(hit_lod, local_position);
	if(hit_parent < lod_count && (material == 0u || transition > 0.5))
	{
		uint coarse_material = surfaceMaterial(hit_parent, lodPosition(hit_parent, position));
		material = coarse_material != 0u ? coarse_material : material;
	}
	material = material != 0u ? material : 2u;
	vec3 surface_color = distant_material_colors[material];
	float detail_weight = 1.0 - smoothstep(detail_fade_start, detail_fade_end, distance);
	if(detail_weight > 0.0)
	{
		vec2 uv = textureCoordinates(local_position * lod_windows[hit_lod].w, normal);
		vec3 detailed_color = sampleMaterialTexture(material, uv) * material_colors[material];
		surface_color = mix(surface_color, detailed_color, detail_weight);
	}
	if(hit_parent == lod_count)
	{
		global_weight = max(global_weight, transition);
	}
	if(global_weight > 0.0)
	{
		surface_color = mix(surface_color, globalTerrainColor(position), global_weight);
	}
	return surface_color;
}

void main()
{
	vec3 direction = normalize(ray_forward + ray_ndc.x * ray_right + ray_ndc.y * ray_up);
	float forward_fraction = dot(direction, ray_forward);
	if(shouldRebaseRay(forward_fraction))
	{
		discard;
	}
	setupTerrainRay();
	float start = near_clip / forward_fraction;
	float maximum_distance = max(far_clip / forward_fraction, terrain_ray_distance);
	vec3 water = camera_inside_terrain != 0 ? vec3(-1.0, -1.0, maximum_distance)
		: traceThroughWater(direction, start, maximum_distance);
	float distance;
	int lod;
	int parent;
	if(!findLocalTerrain(direction, start, water.z, distance, lod, parent))
	{
		discard;
	}
	vec3 position = direction * distance;
	vec3 normal = surfaceNormal(lod, parent, position, direction, lod_windows[lod].w * 0.5);
	out_color = vec4(localTerrainColor(lod, parent, position, normal) * terrainBrightness(normal), distance);
}

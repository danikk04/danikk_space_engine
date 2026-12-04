#include "terrain/common.glslh"
#include "terrain/debug.glslh"

#include "uniforms/terrain_lod_material.glslh"
#include "terrain/lod_grid.glslh"
#include "uniforms/terrain_water.glslh"
#include "uniforms/terrain_water_raycast.glslh"

layout(location = 1) out vec2 out_water_interval;

const float detail_fade_start = 256.0;
const float detail_fade_end = 2048.0;

float rawTerrainDensity(int lod, vec3 position, vec3 ray_offset)
{
	vec3 texel = lod == 0 ? detailTexel(position, detailEntry(position)) : clamp(position, vec3(0.0), vec3(cells_per_lod));
	float step = lod_windows[lod].w;
	float density = textureLod(density_atlas, (texel + 0.5) / vec3(textureSize(density_atlas, 0)), 0.0).r * step;
	if(step >= radial_density_step)
	{
		// Reconstruct the curvature analytically so it matches the sea sphere between samples.
		vec3 camera_radius = radial_density_origin.xyz * radial_density_origin.w;
		float radius_sum = length(camera_radius + ray_offset) + radial_density_origin.w;
		float radius_delta = dot(ray_offset, 2.0 * camera_radius + ray_offset) / max(radius_sum, 1e-6);
		density -= camera_sea_altitude + radius_delta;
	}
	return density;
}

vec3 rawGradient(int lod, vec3 position)
{
	vec3 texel = lod == 0 ? detailTexel(position, detailEntry(position)) : clamp(position, vec3(0.0), vec3(cells_per_lod));
	return textureLod(gradient_atlas, (texel + 0.5) / vec3(textureSize(gradient_atlas, 0)), 0.0).rgb;
}

float traceDensity(int lod, int parent, vec3 ray_offset)
{
	vec3 position = lodPosition(lod, ray_offset);
	if(lod == 0)
	{
		uint state = detailEntry(position) & 3u;
		if(state == detail_pending)
		{
			return parent < lod_count ? rawTerrainDensity(parent, lodPosition(parent, ray_offset), ray_offset) : -1.0;
		}
		if(state == detail_empty || state == detail_solid)
		{
			float density = state == detail_empty ? -1.0 : 1.0;
			if(parent < lod_count)
			{
				float weight = transitionWeight(lod, parent, position, ray_offset);
				if(weight > 0.0)
				{
					return mix(density, rawTerrainDensity(parent, lodPosition(parent, ray_offset), ray_offset), weight);
				}
			}
			return density;
		}
	}
	float density = rawTerrainDensity(lod, position, ray_offset);
	float weight = transitionWeight(lod, parent, position, ray_offset);
	if(weight > 0.0)
	{
		if(parent < lod_count)
		{
			density = mix(density, rawTerrainDensity(parent, lodPosition(parent, ray_offset), ray_offset), weight);
		}
	}
	return density;
}

#include "terrain/traverse.glslh"

struct SurfaceMaterialBlend
{
	uint first;
	uint second;
	float second_weight;
};

SurfaceMaterialBlend surfaceMaterials(int lod, vec3 position)
{
	ivec3 atlas_origin = ivec3(0);
	int side = cells_per_lod;
	if(lod == 0)
	{
		atlas_origin = detailSlotOrigin(detailEntry(position));
		position -= vec3(detailBlock(position) * samples_per_block);
		side = samples_per_block;
	}
	position = clamp(position, vec3(0.0), vec3(side));
	ivec3 cell = min(ivec3(position), ivec3(side - 1));
	ivec3 first_texel = cell + atlas_origin;
	vec3 fraction = position - vec3(cell);
	float material_weights[9];
	for(int material = 0; material < 9; ++material)
	{
		material_weights[material] = 0.0;
	}
	for(int corner = 0; corner < 8; ++corner)
	{
		ivec3 offset = ivec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
		uint id = texelFetch(material_atlas, first_texel + offset, 0).r;
		if(id == 0u || id == 4u || id >= 9u)
		{
			continue;
		}
		vec3 axis_weight = mix(vec3(1.0) - fraction, fraction, vec3(offset));
		material_weights[id] += axis_weight.x * axis_weight.y * axis_weight.z;
	}
	uint first = 0u;
	uint second = 0u;
	float first_weight = 0.0;
	float second_weight = 0.0;
	for(uint material = 1u; material < 9u; ++material)
	{
		float weight = material_weights[material];
		if(weight > first_weight)
		{
			second = first;
			second_weight = first_weight;
			first = material;
			first_weight = weight;
		}
		else if(weight > second_weight)
		{
			second = material;
			second_weight = weight;
		}
	}
	float blend = first_weight + second_weight > 0.0 ? second_weight / (first_weight + second_weight) : 0.0;
	return SurfaceMaterialBlend(first, second, blend);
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
		case 8u: return textureLod(material_textures[8], coordinates, 0.0).rgb;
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

vec3 materialColor(SurfaceMaterialBlend materials, vec2 uv, bool detailed)
{
	if(materials.first == 0u)
	{
		return distant_material_colors[2];
	}
	vec3 first_color = detailed
		? sampleMaterialTexture(materials.first, uv) * material_colors[materials.first]
		: distant_material_colors[materials.first];
	if(materials.second == 0u)
	{
		return first_color;
	}
	vec3 second_color = detailed
		? sampleMaterialTexture(materials.second, uv) * material_colors[materials.second]
		: distant_material_colors[materials.second];
	return mix(first_color, second_color, materials.second_weight);
}

vec3 localTerrainColor(int hit_lod, int hit_parent, vec3 position, vec3 normal)
{
	float distance = length(position);
	vec3 local_position = lodPosition(hit_lod, position);
	SurfaceMaterialBlend materials = surfaceMaterials(hit_lod, local_position);
	float transition = transitionWeight(hit_lod, hit_parent, local_position, position);
	vec3 grid_normal = transpose(lodBasis(hit_lod)) * normal;
	vec2 uv = textureCoordinates(local_position * lod_windows[hit_lod].w, grid_normal);
	float detail_weight = 1.0 - smoothstep(detail_fade_start, detail_fade_end, distance);
	vec3 surface_color = materialColor(materials, uv, detail_weight > 0.0);
	if(hit_parent < lod_count && transition > 0.0)
	{
		vec3 parent_position = lodPosition(hit_parent, position);
		SurfaceMaterialBlend parent_materials = surfaceMaterials(hit_parent, parent_position);
		vec2 parent_uv = textureCoordinates(parent_position * lod_windows[hit_parent].w, transpose(lodBasis(hit_parent)) * normal);
		vec3 parent_color = materialColor(parent_materials, parent_uv, detail_weight > 0.0);
		surface_color = mix(surface_color, parent_color, transition);
	}
	if(detail_weight > 0.0)
	{
		vec3 distant_color = materialColor(materials, uv, false);
		surface_color = mix(distant_color, surface_color, detail_weight);
	}
	return surface_color;
}

void main()
{
	vec3 direction = normalize(ray_forward + ray_ndc.x * ray_right + ray_ndc.y * ray_up);
	float forward_fraction = dot(direction, ray_forward);
	float start = near_clip / forward_fraction;
	float maximum_distance = max(far_clip / forward_fraction, terrain_ray_distance);
	SurfaceHits hits = raycastSurfaces(direction, start, maximum_distance);
#if PLANET_RAYCAST_HEATMAP
	float march = 1.0 - exp2(-float(ray_march_steps) / 16.0);
	float miss = hits.terrain_distance > 0.0 ? 0.0 : 0.15;
	out_color = vec4(0.0, march, miss, hits.terrain_distance);
	out_water_interval = vec2(0.0);
#else
	out_water_interval = hits.water;
	// A negative entry distance marks rays already in water at the near plane.
	if(hits.water.x > 0.0 && hits.water.x <= start)
	{
		out_water_interval.x = -hits.water.x;
	}
	out_color = vec4(0.0);
	if(hits.terrain_lod < lod_count)
	{
		vec3 position = direction * hits.terrain_distance;
		vec3 normal = surfaceNormal(hits.terrain_lod, hits.terrain_parent, position, direction);
		out_color = vec4(localTerrainColor(hits.terrain_lod, hits.terrain_parent, position, normal) * terrainBrightness(normal),
			hits.terrain_distance);
	}
#endif
}

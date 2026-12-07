#version 450

layout(set = 0, binding = 0) uniform sampler3D terrain_density_atlas;
layout(set = 0, binding = 1) uniform usampler3D material_atlas;
layout(set = 0, binding = 2) uniform sampler3D gradient_atlas;
layout(set = 0, binding = 3) uniform sampler3D fluid_density_atlas;
struct PlanetLodUniform
{
	vec3 origin;
	float voxel_step;
};
layout(std140, set = 0, binding = 4) uniform PlanetRenderData
{
	vec3 camera_right;
	float camera_tan_half_vertical_fov;
	vec3 camera_up;
	float camera_aspect_ratio;
	vec3 camera_front;
	float ray_max_distance;
	vec3 planet_local_camera_position;
	float planet_outer_radius;
	vec3 camera_radial_up;
	float camera_height_above_outer_radius;
	vec3 material_texture_origin;
	float camera_height_above_surface;
	PlanetLodUniform lod[8];
	int active_lod_mask;
	int minimum_active_lod;
	int raycast_width;
	int raycast_height;
} render_data;
layout(std430, set = 0, binding = 6) readonly buffer TextureLodInput
{
	vec4 value;
} texture_lod_input;
layout(std430, set = 0, binding = 8) readonly buffer LodChunkCache
{
	int lod_chunk_cache_slots[216];
} lod_chunk_cache;

layout(location = 0) out vec4 output_color;

#include "include/color.glslh"
#include "include/procedural_texture.glslh"

#include "include/raycast/raycast.glslh"

vec3 sampleTerrainMaterialColor(int lod, vec3 ray_offset, vec3 point, float texture_lod,
	uint fallback_material)
{
	uint first_material;
	uint second_material;
	float second_material_weight;
	sampleFieldMaterialBlend(lod, ray_offset, first_material, second_material, second_material_weight);
	if(first_material == 0u)
	{
		first_material = fallback_material;
	}
	vec3 color = terrainSurfaceColor(first_material, point, texture_lod);
	if(second_material != 0u)
	{
		color = mix(color, terrainSurfaceColor(second_material, point, texture_lod), second_material_weight);
	}
	return color;
}

void main()
{
	if(render_data.minimum_active_lod < 0)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	vec2 ndc = gl_FragCoord.xy / vec2(render_data.raycast_width, render_data.raycast_height) * 2.0 - 1.0;
	vec3 direction = normalize(render_data.camera_front
		+ render_data.camera_right * ndc.x * render_data.camera_tan_half_vertical_fov * render_data.camera_aspect_ratio
		- render_data.camera_up * ndc.y * render_data.camera_tan_half_vertical_fov);
	RaycastHit hit = raycastPlanetSurface(direction);
	if(!hit.hit)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	float texture_lod = texture_lod_input.value.x;
	vec3 hit_position = render_data.material_texture_origin + direction * hit.distance;
	vec3 ray_offset = direction * hit.distance;
	vec3 hit_color = sampleTerrainMaterialColor(hit.lod, ray_offset, hit_position,
		texture_lod, hit.material);
#if !defined(PLANET_DISABLE_CHUNK_GRADIENTS)
	if(hit.material != 4u && hit.lod + 1 < 8
		&& (render_data.active_lod_mask & (1 << (hit.lod + 1))) != 0)
	{
		float step = render_data.lod[hit.lod].voxel_step;
		float transition = smoothstep(step * 12.0, step * 24.0, hit.distance);
		if(transition > 0.0)
		{
			vec3 parent_color = sampleTerrainMaterialColor(hit.lod + 1, ray_offset, hit_position,
				texture_lod, hit.material);
			hit_color = mix(hit_color, parent_color, transition);
		}
	}
#endif
	if(hit.underwater)
	{
		vec3 water_color = terrainSurfaceColor(4u, hit_position, texture_lod);
		if(hit.material == 4u)
		{
			output_color = vec4(water_color, 1.0);
			return;
		}
		float transparency = 1.0 - smoothstep(100.0, 200.0, render_data.camera_height_above_surface);
		float water_blend = (0.5 + 0.1 * hit.water_distance) * transparency;
		output_color = vec4(mix(hit_color, water_color, water_blend), 1.0);
		return;
	}
	output_color = vec4(hit_color, 1.0);
}

#version 450

layout(set = 0, binding = 0) uniform sampler3D terrain_density_atlas;
layout(set = 0, binding = 1) uniform usampler3D material_atlas;
layout(set = 0, binding = 2) uniform sampler3D gradient_atlas;
layout(set = 0, binding = 3) uniform sampler3D fluid_density_atlas;
layout(std140, set = 0, binding = 4) uniform PlanetRenderData
{
	vec4 camera_right_tan_fov;
	vec4 camera_up_aspect;
	vec4 camera_front_max_distance;
	vec4 camera_position_radius;
	vec4 camera_radial_height;
	vec4 camera_altitude;
	vec4 lod_origin_step[8];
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

void main()
{
	if(render_data.minimum_active_lod < 0)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	vec2 ndc = gl_FragCoord.xy / vec2(render_data.raycast_width, render_data.raycast_height) * 2.0 - 1.0;
	vec3 direction = normalize(render_data.camera_front_max_distance.xyz
		+ render_data.camera_right_tan_fov.xyz * ndc.x * render_data.camera_right_tan_fov.w * render_data.camera_up_aspect.w
		- render_data.camera_up_aspect.xyz * ndc.y * render_data.camera_right_tan_fov.w);
	RaycastHit hit = raycastPlanetSurface(direction);
	if(!hit.hit)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	float texture_lod = texture_lod_input.value.x;
	vec3 hit_position = render_data.camera_altitude.yzw + direction * hit.distance;
	vec3 hit_color = terrainSurfaceColor(hit.material, hit_position, texture_lod);
	if(hit.underwater)
	{
		vec3 water_color = linearColorFromHex(0x2468C8u);
		if(hit.material == 4u)
		{
			output_color = vec4(water_color, 1.0);
			return;
		}
		float transparency = 1.0 - smoothstep(100.0, 200.0, render_data.camera_altitude.x);
		float water_blend = (0.5 + 0.1 * hit.water_distance) * transparency;
		output_color = vec4(mix(hit_color, water_color, water_blend), 1.0);
		return;
	}
	output_color = vec4(hit_color, 1.0);
}

#version 450

layout(set = 0, binding = 0) uniform sampler3D density_atlas;
layout(set = 0, binding = 1) uniform usampler3D material_atlas;
layout(set = 0, binding = 2) uniform sampler3D gradient_atlas;
layout(std140, set = 0, binding = 3) uniform PlanetRenderData
{
	vec4 camera_right_tan_fov;
	vec4 camera_up_aspect;
	vec4 camera_front_max_distance;
	vec4 camera_position_radius;
	vec4 camera_altitude;
	vec4 lod_origin_step[8];
	ivec4 lod_state;
} render_data;

layout(location = 0) out vec4 output_color;

ivec3 wrapNoiseCell(ivec3 cell, ivec3 period)
{
	return ((cell % period) + period) % period;
}

float stoneLatticeHash(ivec3 cell)
{
	uvec3 value = uvec3(cell);
	uint hash = value.x * 1597334677u ^ value.y * 3812015801u ^ value.z * 2798796415u;
	hash ^= hash >> 16;
	hash *= 2246822519u;
	hash ^= hash >> 13;
	hash *= 3266489917u;
	hash ^= hash >> 16;
	return float(hash & 0x00ffffffu) / 16777215.0;
}

float periodicStoneNoise(vec3 point, float frequency)
{
	vec3 grid = point * frequency;
	ivec3 cell = ivec3(floor(grid));
	ivec3 period = ivec3(round(vec3(32.0 * frequency)));
	vec3 fraction = fract(grid);
	vec3 blend = fraction * fraction * (3.0 - 2.0 * fraction);
	float corners[8];
	for(int corner = 0; corner < 8; ++corner)
	{
		ivec3 offset = ivec3(corner & 1, (corner >> 1) & 1, (corner >> 2) & 1);
		corners[corner] = stoneLatticeHash(wrapNoiseCell(cell + offset, period));
	}
	float x00 = mix(corners[0], corners[1], blend.x);
	float x10 = mix(corners[2], corners[3], blend.x);
	float x01 = mix(corners[4], corners[5], blend.x);
	float x11 = mix(corners[6], corners[7], blend.x);
	return mix(mix(x00, x10, blend.y), mix(x01, x11, blend.y), blend.z);
}

vec3 proceduralStoneTexture(vec3 point, float lod_step)
{
	float broad = periodicStoneNoise(point, 0.125);
	float aggregate = broad * 0.42;
	float total_weight = 0.42;
	float grain = 0.5;
	if(lod_step < 8.0)
	{
		float medium = periodicStoneNoise(point, 0.5);
		aggregate += medium * 0.25;
		total_weight += 0.25;
	}
	if(lod_step < 4.0)
	{
		float fine = periodicStoneNoise(point, 2.0);
		aggregate += fine * 0.20;
		total_weight += 0.20;
	}
	if(lod_step < 2.0)
	{
		grain = periodicStoneNoise(point, 8.0);
		aggregate += grain * 0.13;
		total_weight += 0.13;
	}
	aggregate /= total_weight;
	float strata = smoothstep(0.42, 0.68, aggregate + (broad - 0.5) * 0.2);
	vec3 dark_stone = vec3(0.19, 0.20, 0.21);
	vec3 light_stone = vec3(0.49, 0.47, 0.43);
	vec3 color = mix(dark_stone, light_stone, strata);
	float mineral_grain = smoothstep(0.76, 0.94, grain) * 0.16;
	return color + vec3(mineral_grain);
}

vec3 proceduralStoneColor(vec3 point, float lod_step)
{
	return proceduralStoneTexture(point, lod_step);
}

vec3 terrainSurfaceColor(int lod, vec3 point)
{
	vec4 lod_data = render_data.lod_origin_step[lod];
	return proceduralStoneTexture(point, lod_data.w);
}

#include "raycast/raycast.glslh"

void main()
{
	if(render_data.lod_state.y <= 0)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	vec2 ndc = gl_FragCoord.xy / vec2(render_data.lod_state.zw) * 2.0 - 1.0;
	vec3 direction = normalize(render_data.camera_front_max_distance.xyz
		+ render_data.camera_right_tan_fov.xyz * ndc.x * render_data.camera_right_tan_fov.w * render_data.camera_up_aspect.w
		- render_data.camera_up_aspect.xyz * ndc.y * render_data.camera_right_tan_fov.w);
	if(!raycastPlanetSurface(direction, output_color))
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
	}
}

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

#include "procedural_texture.glslh"

#include "raycast/raycast.glslh"

void main()
{
	if(render_data.lod_state.y < 0)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	vec2 ndc = gl_FragCoord.xy / vec2(render_data.lod_state.zw) * 2.0 - 1.0;
	vec3 direction = normalize(render_data.camera_front_max_distance.xyz
		+ render_data.camera_right_tan_fov.xyz * ndc.x * render_data.camera_right_tan_fov.w * render_data.camera_up_aspect.w
		- render_data.camera_up_aspect.xyz * ndc.y * render_data.camera_right_tan_fov.w);
	RaycastHit hit = raycastPlanetSurface(direction);
	if(!hit.hit)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	float lod_step = render_data.lod_origin_step[hit.lod].w;
	vec3 hit_color = proceduralStoneTexture(hit.position, lod_step);
	if(hit.underwater)
	{
		float water_lod_step = render_data.lod_origin_step[hit.water_entry_lod].w;
		vec3 water_color = proceduralStoneColor(hit.water_entry_position, water_lod_step);
		if(hit.material == 4u)
		{
			output_color = vec4(water_color, 1.0);
			return;
		}
		float light = 0.32 + 0.68 * max(dot(normalize(-hit.normal), normalize(vec3(0.3, 0.8, 0.4))), 0.0);
		hit_color *= light;
		float transparency = 1.0 - smoothstep(100.0, 200.0, render_data.camera_altitude.x);
		float water_blend = mix(1.0, 0.5 + 0.1 * hit.water_distance, transparency);
		output_color = vec4(mix(hit_color, water_color, water_blend), 1.0);
		return;
	}
	float light = 0.32 + 0.68 * max(dot(normalize(-hit.normal), normalize(vec3(0.3, 0.8, 0.4))), 0.0);
	output_color = vec4(hit_color * light, 1.0);
}

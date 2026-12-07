#version 450

#include "include/uniforms/planet_raycast_layout.glslh"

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
	vec3 color = sampleTextureNoise(first_material, point, texture_lod);
	if(second_material != 0u)
	{
		color = mix(color, sampleTextureNoise(second_material, point, texture_lod), second_material_weight);
	}
	return color;
}

vec4 backgroundColor()
{
	return vec4(0.01, 0.02, 0.04, 1.0);
}

vec3 makeCameraRay()
{
	vec2 ndc = gl_FragCoord.xy / vec2(render_data.raycast_width, render_data.raycast_height) * 2.0 - 1.0;
	return normalize(render_data.camera_front
		+ render_data.camera_right * ndc.x * render_data.camera_tan_half_vertical_fov * render_data.camera_aspect_ratio
		- render_data.camera_up * ndc.y * render_data.camera_tan_half_vertical_fov);
}

vec3 sampleHitColor(RaycastHit hit, vec3 ray_direction, float texture_lod)
{
	vec3 hit_position = render_data.material_texture_origin + ray_direction * hit.distance;
	vec3 ray_offset = ray_direction * hit.distance;
	vec3 hit_color = sampleTerrainMaterialColor(hit.lod, ray_offset, hit_position,
		texture_lod, hit.material);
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
	return hit_color;
}

vec3 composeWaterColor(RaycastHit hit, vec3 ray_direction, float texture_lod, vec3 surface_color)
{
	if(!hit.underwater)
	{
		return surface_color;
	}
	vec3 hit_position = render_data.material_texture_origin + ray_direction * hit.distance;
	vec3 water_color = sampleTextureNoise(4u, hit_position, texture_lod);
	if(hit.material == 4u)
	{
		return water_color;
	}
	float transparency = 1.0 - smoothstep(100.0, 200.0, render_data.camera_height_above_surface);
	float water_blend = (0.5 + 0.1 * hit.water_distance) * transparency;
	return mix(surface_color, water_color, water_blend);
}

void main()
{
	if(render_data.minimum_active_lod < 0)
	{
		output_color = backgroundColor();
		return;
	}
	vec3 ray_direction = makeCameraRay();
	RaycastHit hit = raycastPlanetSurface(ray_direction);
	if(!hit.hit)
	{
		output_color = backgroundColor();
		return;
	}
	float texture_lod = texture_lod_input.value.x;
	vec3 surface_color = sampleHitColor(hit, ray_direction, texture_lod);
	vec3 final_color = composeWaterColor(hit, ray_direction, texture_lod, surface_color);
	output_color = vec4(final_color, 1.0);
}

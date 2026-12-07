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

vec3 sampleSurfaceColor(RayCastContext context, vec3 ray_direction, float texture_lod)
{
	if(context.terrain_material == raycast_invalid_material)
	{
		return backgroundColor().rgb;
	}
	vec3 hit_position = render_data.material_texture_origin + ray_direction * context.terrain_distance;
	vec3 ray_offset = ray_direction * context.terrain_distance;
	vec3 hit_color = sampleTerrainMaterialColor(context.terrain_lod, ray_offset, hit_position,
		texture_lod, context.terrain_material);
	return hit_color;
}

vec3 mixSurfaceAndFluidColor(vec3 surface_color, vec3 fluid_color,
	float fluid_depth, float camera_height_above_surface)
{
	float transparency = 1.0 - smoothstep(100.0, 200.0, camera_height_above_surface);
	float fluid_blend = min(fluid_depth / raycast_max_fluid_travel_distance, 1.0) * transparency;
	return mix(surface_color, fluid_color, fluid_blend);
}

void main()
{
	if(render_data.minimum_active_lod < 0)
	{
		output_color = backgroundColor();
		return;
	}
	vec3 ray_direction = makeCameraRay();
	RayCastContext context = raycastPlanetSurface(ray_direction);
	if(!hasRaycastHit(context))
	{
		output_color = backgroundColor();
		return;
	}
	float texture_lod = texture_lod_input.value.x;
	vec3 surface_color = sampleSurfaceColor(context, ray_direction, texture_lod);
	if(context.fluid_material == raycast_invalid_material)
	{
		output_color = vec4(surface_color, 1.0);
		return;
	}
	vec3 fluid_position = render_data.material_texture_origin + ray_direction * context.fluid_distance;
	vec3 fluid_color = sampleTextureNoise(context.fluid_material, fluid_position, texture_lod);
	if(context.terrain_material == raycast_invalid_material)
	{
		output_color = vec4(fluid_color, 1.0);
		return;
	}
	float fluid_depth = max(context.terrain_distance - context.fluid_distance, 0.0);
	vec3 final_color = mixSurfaceAndFluidColor(surface_color, fluid_color, fluid_depth,
		render_data.camera_height_above_surface);
	output_color = vec4(final_color, 1.0);
}

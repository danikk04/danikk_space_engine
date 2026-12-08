#version 450

#include "include/uniforms/planet_raycast_layout.glslh"

layout(location = 0) out vec4 output_color;

#include "include/color.glslh"
#include "include/procedural_texture.glslh"

#include "include/raycast/raycast.glslh"

vec3 sampleTerrainMaterialColor(uint material, vec3 point, float texture_lod)
{
	return sampleTextureNoise(material, point, texture_lod);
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
	return sampleTerrainMaterialColor(context.terrain_material, hit_position, texture_lod);
}

float fluidBlend(RayCastContext context)
{
	if(context.fluid_material == raycast_invalid_material)
	{
		return 0.0;
	}
	if(context.terrain_material == raycast_invalid_material)
	{
		return 1.0;
	}
	float fluid_depth = max(context.terrain_distance - context.fluid_distance, 0.0);
	float transparency = 1.0 - smoothstep(100.0, 200.0, render_data.camera_height_above_surface);
	return min(fluid_depth / raycast_max_fluid_travel_distance, 1.0) * transparency;
}

void main()
{
	if(render_data.bvh_root_index < 0)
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
	float blend = fluidBlend(context);
	if(blend == 0.0)
	{
		output_color = vec4(sampleSurfaceColor(context, ray_direction, texture_lod), 1.0);
		return;
	}
	vec3 fluid_position = render_data.material_texture_origin + ray_direction * context.fluid_distance;
	vec3 fluid_color = sampleTextureNoise(context.fluid_material, fluid_position, texture_lod);
	if(blend == 1.0)
	{
		output_color = vec4(fluid_color, 1.0);
		return;
	}
	vec3 surface_color = sampleSurfaceColor(context, ray_direction, texture_lod);
	output_color = vec4(mix(surface_color, fluid_color, blend), 1.0);
}

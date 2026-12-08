#version 450

#include "include/uniforms/planet_raycast_layout.glslh"

layout(location = 0) out vec4 output_color;

#include "include/color.glslh"
#include "include/procedural_texture.glslh"

#include "include/raycast/raycast.glslh"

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
	vec3 hit_position = render_data.material_texture_origin + ray_direction * context.terrain_distance;
	output_color = vec4(sampleTextureNoise(context.terrain_material, hit_position, texture_lod_input.value.x), 1.0);
}

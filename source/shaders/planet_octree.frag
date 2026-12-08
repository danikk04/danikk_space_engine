#version 450

#include "include/uniforms/planet_octree_layout.glslh"
#include "include/raycast/planet_octree.glslh"
#include "include/color.glslh"
#include "include/procedural_texture.glslh"

layout(location = 0) out vec4 output_color;

void main()
{
	if(render_data.framebuffer_width <= 0 || render_data.framebuffer_height <= 0)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	vec2 ndc = gl_FragCoord.xy / vec2(render_data.framebuffer_width, render_data.framebuffer_height) * 2.0 - 1.0;
	vec3 ray_direction = normalize(render_data.camera_front
		+ render_data.camera_right * ndc.x * render_data.camera_tan_half_vertical_fov * render_data.camera_aspect_ratio
		- render_data.camera_up * ndc.y * render_data.camera_tan_half_vertical_fov);
	float hit_distance;
	vec3 hit_normal;
	uint hit_material;
	if(!tracePlanetOctree(ray_direction, hit_distance, hit_normal, hit_material))
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	vec3 hit_position = render_data.camera_position_relative_anchor + ray_direction * hit_distance
		+ render_data.texture_local_origin;
	float pixel_world_size = hit_distance * 2.0 * render_data.camera_tan_half_vertical_fov
		/ float(max(render_data.framebuffer_height, 1));
	float texture_lod = max(0.0, log2(max(pixel_world_size / render_data.base_node_size, 1.0)));
	output_color = vec4(sampleTextureNoise(hit_material, hit_position, texture_lod), 1.0);
}

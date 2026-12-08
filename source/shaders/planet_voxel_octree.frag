#version 450

#include "include/color.glslh"
#include "include/noise.glslh"
#include "include/uniforms/planet_voxel_octree_layout.glslh"
#include "include/raycast/planet_voxel_octree.glslh"

layout(location = 0) out vec4 output_color;

void main()
{
	if(render_data.framebuffer_width <= 0 || render_data.framebuffer_height <= 0)
	{
		output_color = vec4(0.01, 0.02, 0.04, 1.0);
		return;
	}
	vec2 ndc = gl_FragCoord.xy / vec2(render_data.framebuffer_width, render_data.framebuffer_height) * 2.0 - 1.0;
	vec3 direction = normalize(render_data.camera_front
		+ render_data.camera_right * ndc.x * render_data.camera_tan_half_vertical_fov * render_data.camera_aspect_ratio
		- render_data.camera_up * ndc.y * render_data.camera_tan_half_vertical_fov);
	vec4 hit_color;
	if(tracePlanetVoxelOctree(direction, hit_color))
	{
		output_color = hit_color;
		return;
	}
	output_color = vec4(0.01, 0.02, 0.04, 1.0);
}

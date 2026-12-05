sh = find_program('sh')
copy_spirv_script = files('copy_spirv.sh')

gui_vertex_spirv = custom_target(
	'gui_vertex_spirv',
	input: 'gui.vert',
	output: 'gui.vert.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

gui_fragment_spirv = custom_target(
	'gui_fragment_spirv',
	input: 'gui.frag',
	output: 'gui.frag.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

planet_surface_vertex_spirv = custom_target(
	'planet_surface_vertex_spirv',
	input: 'planet_surface.vert',
	output: 'planet_surface.vert.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

planet_surface_fragment_spirv = custom_target(
	'planet_surface_fragment_spirv',
	input: 'planet_surface.frag',
	output: 'planet_surface.frag.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

planet_upscale_fragment_spirv = custom_target(
	'planet_upscale_fragment_spirv',
	input: 'planet_upscale.frag',
	output: 'planet_upscale.frag.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

custom_target(
	'gui_vertex_spirv_data',
	input: gui_vertex_spirv,
	output: 'gui.vert.spv.copy',
	command: [sh, copy_spirv_script, '@INPUT@', join_paths(meson.project_build_root(), 'data', 'shaders', 'gui.vert.spv'), '@OUTPUT@'],
	build_by_default: true,
	build_always_stale: true,
)

custom_target(
	'gui_fragment_spirv_data',
	input: gui_fragment_spirv,
	output: 'gui.frag.spv.copy',
	command: [sh, copy_spirv_script, '@INPUT@', join_paths(meson.project_build_root(), 'data', 'shaders', 'gui.frag.spv'), '@OUTPUT@'],
	build_by_default: true,
	build_always_stale: true,
)

custom_target(
	'planet_surface_vertex_spirv_data',
	input: planet_surface_vertex_spirv,
	output: 'planet_surface.vert.spv.copy',
	command: [sh, copy_spirv_script, '@INPUT@', join_paths(meson.project_build_root(), 'data', 'shaders', 'planet_surface.vert.spv'), '@OUTPUT@'],
	build_by_default: true,
	build_always_stale: true,
)

custom_target(
	'planet_surface_fragment_spirv_data',
	input: planet_surface_fragment_spirv,
	output: 'planet_surface.frag.spv.copy',
	command: [sh, copy_spirv_script, '@INPUT@', join_paths(meson.project_build_root(), 'data', 'shaders', 'planet_surface.frag.spv'), '@OUTPUT@'],
	build_by_default: true,
	build_always_stale: true,
)

custom_target(
	'planet_upscale_fragment_spirv_data',
	input: planet_upscale_fragment_spirv,
	output: 'planet_upscale.frag.spv.copy',
	command: [sh, copy_spirv_script, '@INPUT@', join_paths(meson.project_build_root(), 'data', 'shaders', 'planet_upscale.frag.spv'), '@OUTPUT@'],
	build_by_default: true,
	build_always_stale: true,
)

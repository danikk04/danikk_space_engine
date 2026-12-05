custom_target(
	'gui_vertex_spirv',
	input: 'gui.vert',
	output: 'gui.vert.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

custom_target(
	'gui_fragment_spirv',
	input: 'gui.frag',
	output: 'gui.frag.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

custom_target(
	'planet_surface_vertex_spirv',
	input: 'planet_surface.vert',
	output: 'planet_surface.vert.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

custom_target(
	'planet_surface_fragment_spirv',
	input: 'planet_surface.frag',
	output: 'planet_surface.frag.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

custom_target(
	'planet_upscale_fragment_spirv',
	input: 'planet_upscale.frag',
	output: 'planet_upscale.frag.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

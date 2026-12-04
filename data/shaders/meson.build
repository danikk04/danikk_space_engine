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

custom_target(
	'triangle_vertex_spirv',
	input: 'triangle.vert',
	output: 'triangle.vert.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

custom_target(
	'triangle_fragment_spirv',
	input: 'triangle.frag',
	output: 'triangle.frag.spv',
	command: [glslc, '@INPUT@', '-o', '@OUTPUT@'],
	build_by_default: true,
)

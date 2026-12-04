project(
	'danikk_space_engine', 
	'cpp',
    default_options: [
        'cpp_std=c++20',
    ]
)

glslc = find_program('glslc')
framework = subproject('danikk_framework').get_variable('dep')
glfw = dependency('glfw3')
vulkan = dependency('vulkan')
assimp = dependency('assimp')
libzip = dependency('libzip')
threads = dependency('threads')

include = include_directories('include', 'third_party/include')

subdir('source')
subdir('data/shaders')

executable(
    'dse', 
    sources,
    dependencies : [framework, glfw, vulkan, assimp, libzip, threads],
    include_directories : include,
    link_args : ['-rdynamic'],
)

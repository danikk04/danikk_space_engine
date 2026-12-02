project(
	'danikk_space_engine', 
	'cpp',
    default_options: [
        'cpp_std=c++20',
    ]
)

framework = subproject('danikk_framework').get_variable('dep')
glfw = dependency('glfw3')
assimp = dependency('assimp')
libzip = dependency('libzip')
threads = dependency('threads')

include = include_directories('include', 'third_party/include')

subdir('source')

executable(
    'dse', 
    sources,
    dependencies : [framework, glfw, assimp, libzip, threads],
    include_directories : include,
    link_args : ['-rdynamic'],
)

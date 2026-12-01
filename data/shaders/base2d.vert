#include "uniforms/mesh.glslh"
#include "io/mesh_vertex.glslh"
#include "includes/screen_space_transform.glslh"

void main()
{
	frag_uv = apply_uv(uv, vertex_uv);
    gl_Position = apply_pos(world, vertex_pos);
}

#include "uniforms/mesh.glslh"
#include "io/mesh_fragment.glslh"

void main()
{
	out_color = color * texture(diffuse_texture, frag_uv);
}

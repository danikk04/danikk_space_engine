#include "uniforms/mesh.glslh"
#include "io/mesh_fragment.glslh"

/** @brief Outputs the tracer tint without applying scene lighting. */
void main()
{
	out_color = color * texture(diffuse_texture, frag_uv);
}

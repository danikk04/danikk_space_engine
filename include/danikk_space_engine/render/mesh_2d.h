#pragma once

#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine::render
{
	/** @brief One 2D-rendering vertex containing a 3D position and texture coordinates. */
	struct Mesh2DVertex
	{
		vec3 position;
		vec2 uv;
	};

	/** @brief Owns a host-visible Vulkan vertex buffer for 2D geometry. */
	class Mesh2D
	{
	public:
		Mesh2D();
		~Mesh2D();
		Mesh2D(const Mesh2D&) = delete;
		Mesh2D& operator=(const Mesh2D&) = delete;

		void init(const Mesh2DVertex* vertices, uint32 vertex_count);
		void shutdown();
		void render(VkCommandBuffer command_buffer) const;

	private:
		VkDevice device; 					/** Logical device used to create and release the vertex buffer. */
		VkBuffer vertex_buffer; 				/** GPU buffer containing interleaved position and UV attributes. */
		VkDeviceMemory vertex_memory; 			/** Memory bound to the vertex buffer. */
		uint32 vertex_count; 				/** Number of vertices submitted by the mesh draw. */
	};
}

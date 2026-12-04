#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/render/graphics_pipeline.h>
#include <danikk_space_engine/render/shader.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine::render
{
	class TriangleRenderer;
	TriangleRenderer& getTriangleRenderer();

	/** @brief Records the first graphics draw using a vertex-index-generated triangle. */
	class TriangleRenderer
	{
	public:
		void init(VkDevice device, VkRenderPass render_pass);
		void shutdown();
		void releasePipeline();
		void rebuildPipeline(VkDevice device, VkRenderPass render_pass);
		void render(VkCommandBuffer command_buffer, const VkExtent2D& extent) const;

	private:
		friend TriangleRenderer& getTriangleRenderer();

		TriangleRenderer();
		TriangleRenderer(const TriangleRenderer&) = delete;
		TriangleRenderer& operator=(const TriangleRenderer&) = delete;

		Shader vertex_shader;					/** Vertex-stage module that generates triangle positions from gl_VertexIndex. */
		Shader fragment_shader;				/** Fragment-stage module that writes the triangle color. */
		GraphicsPipeline graphics_pipeline;			/** Pipeline shared by the triangle's draw calls. */
	};
}

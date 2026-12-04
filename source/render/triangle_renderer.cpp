#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/triangle_renderer.h>

namespace danikk_space_engine::render
{
	TriangleRenderer::TriangleRenderer()
	{
	}

	TriangleRenderer& getTriangleRenderer()
	{
		static TriangleRenderer renderer;
		return renderer;
	}

	void TriangleRenderer::init(VkDevice device, VkRenderPass render_pass)
	{
		if(graphics_pipeline.isInitialized())
		{
			formatFatalError("TriangleRenderer is already initialized");
		}
		vertex_shader.init(device, "shaders/triangle.vert.spv");
		fragment_shader.init(device, "shaders/triangle.frag.spv");
		graphics_pipeline.init(device, render_pass, vertex_shader, fragment_shader);
	}

	void TriangleRenderer::shutdown()
	{
		graphics_pipeline.shutdown();
		fragment_shader.shutdown();
		vertex_shader.shutdown();
	}

	void TriangleRenderer::releasePipeline()
	{
		graphics_pipeline.shutdown();
	}

	void TriangleRenderer::rebuildPipeline(VkDevice device, VkRenderPass render_pass)
	{
		graphics_pipeline.init(device, render_pass, vertex_shader, fragment_shader);
	}

	void TriangleRenderer::render(VkCommandBuffer command_buffer, const VkExtent2D& extent) const
	{
		if(!graphics_pipeline.isInitialized())
		{
			formatFatalError("TriangleRenderer::render called before initialization");
		}
		VkViewport viewport{};
		viewport.x = 0.0f;
		viewport.y = 0.0f;
		viewport.width = static_cast<float>(extent.width);
		viewport.height = static_cast<float>(extent.height);
		viewport.minDepth = 0.0f;
		viewport.maxDepth = 1.0f;
		vkCmdSetViewport(command_buffer, 0, 1, &viewport);
		VkRect2D scissor{};
		scissor.offset = {0, 0};
		scissor.extent = extent;
		vkCmdSetScissor(command_buffer, 0, 1, &scissor);
		graphics_pipeline.bind(command_buffer);
		vkCmdDraw(command_buffer, 3, 1, 0, 0);
	}
}

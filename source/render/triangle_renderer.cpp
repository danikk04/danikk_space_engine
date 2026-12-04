#include <cstddef>

#include <danikk_space_engine/assets/static_asset_collection.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/mesh_2d.h>
#include <danikk_space_engine/render/triangle_renderer.h>

namespace danikk_space_engine::render
{
	namespace
	{
		void initializeTrianglePipeline(GraphicsPipeline& graphics_pipeline, const Shader& vertex_shader,
			const Shader& fragment_shader)
		{
			VkVertexInputBindingDescription vertex_binding{};
			vertex_binding.binding = 0;
			vertex_binding.stride = sizeof(Mesh2DVertex);
			vertex_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
			VkVertexInputAttributeDescription vertex_attributes[2]{};
			vertex_attributes[0].location = 0;
			vertex_attributes[0].binding = 0;
			vertex_attributes[0].format = VK_FORMAT_R32G32B32_SFLOAT;
			vertex_attributes[0].offset = offsetof(Mesh2DVertex, position);
			vertex_attributes[1].location = 1;
			vertex_attributes[1].binding = 0;
			vertex_attributes[1].format = VK_FORMAT_R32G32_SFLOAT;
			vertex_attributes[1].offset = offsetof(Mesh2DVertex, uv);
			graphics_pipeline.init(vertex_shader, fragment_shader, vertex_binding, vertex_attributes, 2);
		}
	}

	TriangleRenderer::TriangleRenderer()
	{
	}

	TriangleRenderer& getTriangleRenderer()
	{
		static TriangleRenderer renderer;
		return renderer;
	}

	void TriangleRenderer::init()
	{
		if(graphics_pipeline.isInitialized())
		{
			formatFatalError("TriangleRenderer is already initialized");
		}
		vertex_shader.init("shaders/triangle.vert.spv");
		fragment_shader.init("shaders/triangle.frag.spv");
		initializeTrianglePipeline(graphics_pipeline, vertex_shader, fragment_shader);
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

	void TriangleRenderer::rebuildPipeline()
	{
		initializeTrianglePipeline(graphics_pipeline, vertex_shader, fragment_shader);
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
		getStaticAssetCollection().triangle_mesh.render(command_buffer);
	}
}

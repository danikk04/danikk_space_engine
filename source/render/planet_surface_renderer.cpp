#include <danikk_space_engine/render/planet_surface_renderer.h>
#include <danikk_space_engine/render/raycast_renderer.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>

namespace danikk_space_engine
{
	PlanetSurfaceRenderer& getPlanetSurfaceRenderer()
	{
		static PlanetSurfaceRenderer renderer;
		return renderer;
	}

	void PlanetSurfaceRenderer::init()
	{
		if(graphics_pipeline.isInitialized())
		{
			formatFatalError("PlanetSurfaceRenderer is already initialized");
		}
		fragment_shader.init("shaders/planet_upscale.frag.spv");
		initializePipeline();
	}

	void PlanetSurfaceRenderer::shutdown()
	{
		graphics_pipeline.shutdown();
		fragment_shader.shutdown();
	}

	void PlanetSurfaceRenderer::initializePipeline()
	{
		VkVertexInputBindingDescription vertex_binding{};
		vertex_binding.binding = 0;
		vertex_binding.stride = 0;
		vertex_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
		const VkDescriptorSetLayout descriptor_layout = getRaycastRenderer().getDescriptorLayout();
		graphics_pipeline.init(getRaycastRenderer().getVertexShader(), fragment_shader, vertex_binding,
			nullptr, 0, &descriptor_layout, 1, false);
	}

	void PlanetSurfaceRenderer::render(VkCommandBuffer command_buffer, const VkExtent2D& extent)
	{
		if(!graphics_pipeline.isInitialized() || getRaycastRenderer().getTargetView() == VK_NULL_HANDLE
			|| extent.width == 0 || extent.height == 0)
		{
			return;
		}
		const VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width),
			static_cast<float>(extent.height), 0.0f, 1.0f};
		const VkRect2D scissor{{0, 0}, extent};
		vkCmdSetViewport(command_buffer, 0, 1, &viewport);
		vkCmdSetScissor(command_buffer, 0, 1, &scissor);
		const uint32 frame_index = getVulkanContext().getCurrentFrameIndex();
		graphics_pipeline.bind(command_buffer, getRaycastRenderer().getFrameDescriptorSet(frame_index));
		vkCmdDraw(command_buffer, 3, 1, 0, 0);
	}

	void PlanetSurfaceRenderer::releasePipeline()
	{
		graphics_pipeline.shutdown();
	}

	void PlanetSurfaceRenderer::rebuildPipeline()
	{
		initializePipeline();
	}
}

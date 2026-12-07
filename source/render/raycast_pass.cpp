#include <danikk_space_engine/render/raycast_pass.h>

namespace danikk_space_engine
{
	void RaycastPass::init(VkDescriptorSetLayout descriptor_layout)
	{
		vertex_shader.init("shaders/planet_surface.vert.spv");
		fragment_shader.init("shaders/planet_surface.frag.spv");
		render_target.init(VK_FORMAT_R8G8B8A8_UNORM);
		initializePipeline(descriptor_layout);
	}

	void RaycastPass::shutdown()
	{
		graphics_pipeline.shutdown();
		vertex_shader.shutdown();
		fragment_shader.shutdown();
		render_target.shutdown();
	}

	bool RaycastPass::ensureTarget(const VkExtent2D& framebuffer_extent)
	{
		const VkExtent2D target_extent{
			glm::max(1u, framebuffer_extent.width / framebuffer_scale
				+ (framebuffer_extent.width % framebuffer_scale != 0)),
			glm::max(1u, framebuffer_extent.height / framebuffer_scale
				+ (framebuffer_extent.height % framebuffer_scale != 0))
		};
		return render_target.ensureExtent(target_extent, VK_FORMAT_R8G8B8A8_UNORM, VK_FILTER_LINEAR);
	}

	void RaycastPass::record(VkCommandBuffer command_buffer, VkDescriptorSet descriptor_set, bool should_raycast) const
	{
		VkClearValue clear_value{};
		clear_value.color.float32[0] = 0.01f;
		clear_value.color.float32[1] = 0.02f;
		clear_value.color.float32[2] = 0.04f;
		clear_value.color.float32[3] = 1.0f;
		VkRenderPassBeginInfo render_pass_info{};
		render_pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
		render_pass_info.renderPass = render_target.getRenderPass();
		render_pass_info.framebuffer = render_target.getFramebuffer();
		render_pass_info.renderArea.offset = {0, 0};
		render_pass_info.renderArea.extent = render_target.getExtent();
		render_pass_info.clearValueCount = 1;
		render_pass_info.pClearValues = &clear_value;
		vkCmdBeginRenderPass(command_buffer, &render_pass_info, VK_SUBPASS_CONTENTS_INLINE);
		if(graphics_pipeline.isInitialized() && should_raycast)
		{
			const VkExtent2D& extent = render_target.getExtent();
			const VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width),
				static_cast<float>(extent.height), 0.0f, 1.0f};
			const VkRect2D scissor{{0, 0}, extent};
			vkCmdSetViewport(command_buffer, 0, 1, &viewport);
			vkCmdSetScissor(command_buffer, 0, 1, &scissor);
			graphics_pipeline.bind(command_buffer, descriptor_set);
			vkCmdDraw(command_buffer, 3, 1, 0, 0);
		}
		vkCmdEndRenderPass(command_buffer);
	}

	void RaycastPass::initializePipeline(VkDescriptorSetLayout descriptor_layout)
	{
		VkVertexInputBindingDescription vertex_binding{};
		vertex_binding.binding = 0;
		vertex_binding.stride = 0;
		vertex_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
		graphics_pipeline.init(vertex_shader, fragment_shader, vertex_binding, nullptr, 0,
			&descriptor_layout, 1, false, render_target.getRenderPass());
	}

	void RaycastPass::releasePipeline()
	{
		graphics_pipeline.shutdown();
	}

	void RaycastPass::rebuildPipeline(VkDescriptorSetLayout descriptor_layout)
	{
		initializePipeline(descriptor_layout);
	}

	bool RaycastPass::isInitialized() const
	{
		return graphics_pipeline.isInitialized();
	}

	VkImageView RaycastPass::getTargetView() const
	{
		return render_target.getView();
	}

	VkSampler RaycastPass::getTargetSampler() const
	{
		return render_target.getSampler();
	}

	const VkExtent2D& RaycastPass::getTargetExtent() const
	{
		return render_target.getExtent();
	}

	const Shader& RaycastPass::getVertexShader() const
	{
		return vertex_shader;
	}
}

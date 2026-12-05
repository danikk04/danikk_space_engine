#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/vulkan_context.h>
#include <danikk_space_engine/render/graphics_pipeline.h>

namespace danikk_space_engine::render
{
	GraphicsPipeline::GraphicsPipeline() : device(VK_NULL_HANDLE), layout(VK_NULL_HANDLE), pipeline(VK_NULL_HANDLE)
	{
	}

	GraphicsPipeline::~GraphicsPipeline()
	{
		shutdown();
	}

	void GraphicsPipeline::init(const Shader& vertex_shader, const Shader& fragment_shader,
		const VkVertexInputBindingDescription& vertex_binding,
		const VkVertexInputAttributeDescription* vertex_attributes, uint32 vertex_attribute_count,
		const VkDescriptorSetLayout* descriptor_set_layouts, uint32 descriptor_set_layout_count, bool alpha_blending_enabled,
		VkRenderPass requested_render_pass)
	{
		shutdown();
		VkDevice device = getVulkanContext().getDevice();
		VkRenderPass render_pass = requested_render_pass == VK_NULL_HANDLE
			? getVulkanContext().getClearRenderPass() : requested_render_pass;
		this->device = device;

		VkPipelineLayoutCreateInfo layout_info{};
		layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
		layout_info.setLayoutCount = descriptor_set_layout_count;
		layout_info.pSetLayouts = descriptor_set_layouts;
		VkResult result = vkCreatePipelineLayout(device, &layout_info, nullptr, &layout);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create graphics pipeline layout: VkResult %", static_cast<int32>(result));
		}

		VkPipelineShaderStageCreateInfo shader_stages[2]{};
		shader_stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		shader_stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
		shader_stages[0].module = vertex_shader.getModule();
		shader_stages[0].pName = "main";
		shader_stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		shader_stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
		shader_stages[1].module = fragment_shader.getModule();
		shader_stages[1].pName = "main";

		VkPipelineVertexInputStateCreateInfo vertex_input{};
		vertex_input.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
		vertex_input.vertexBindingDescriptionCount = vertex_attribute_count == 0 ? 0 : 1;
		vertex_input.pVertexBindingDescriptions = vertex_attribute_count == 0 ? nullptr : &vertex_binding;
		vertex_input.vertexAttributeDescriptionCount = vertex_attribute_count;
		vertex_input.pVertexAttributeDescriptions = vertex_attributes;
		VkPipelineInputAssemblyStateCreateInfo input_assembly{};
		input_assembly.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
		input_assembly.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;
		input_assembly.primitiveRestartEnable = VK_FALSE;

		VkPipelineViewportStateCreateInfo viewport_state{};
		viewport_state.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
		viewport_state.viewportCount = 1;
		viewport_state.scissorCount = 1;

		VkPipelineRasterizationStateCreateInfo rasterization{};
		rasterization.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
		rasterization.depthClampEnable = VK_FALSE;
		rasterization.rasterizerDiscardEnable = VK_FALSE;
		rasterization.polygonMode = VK_POLYGON_MODE_FILL;
		rasterization.cullMode = VK_CULL_MODE_NONE;
		rasterization.frontFace = VK_FRONT_FACE_COUNTER_CLOCKWISE;
		rasterization.depthBiasEnable = VK_FALSE;
		rasterization.lineWidth = 1.0f;

		VkPipelineMultisampleStateCreateInfo multisampling{};
		multisampling.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
		multisampling.sampleShadingEnable = VK_FALSE;
		multisampling.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

		VkPipelineColorBlendAttachmentState color_attachment{};
		color_attachment.blendEnable = alpha_blending_enabled ? VK_TRUE : VK_FALSE;
		color_attachment.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
		color_attachment.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		color_attachment.colorBlendOp = VK_BLEND_OP_ADD;
		color_attachment.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
		color_attachment.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
		color_attachment.alphaBlendOp = VK_BLEND_OP_ADD;
		color_attachment.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT
			| VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
		VkPipelineColorBlendStateCreateInfo color_blending{};
		color_blending.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
		color_blending.logicOpEnable = VK_FALSE;
		color_blending.attachmentCount = 1;
		color_blending.pAttachments = &color_attachment;

		const VkDynamicState dynamic_states[] = {VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR};
		VkPipelineDynamicStateCreateInfo dynamic_state{};
		dynamic_state.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
		dynamic_state.dynamicStateCount = 2;
		dynamic_state.pDynamicStates = dynamic_states;

		VkGraphicsPipelineCreateInfo pipeline_info{};
		pipeline_info.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
		pipeline_info.stageCount = 2;
		pipeline_info.pStages = shader_stages;
		pipeline_info.pVertexInputState = &vertex_input;
		pipeline_info.pInputAssemblyState = &input_assembly;
		pipeline_info.pViewportState = &viewport_state;
		pipeline_info.pRasterizationState = &rasterization;
		pipeline_info.pMultisampleState = &multisampling;
		pipeline_info.pColorBlendState = &color_blending;
		pipeline_info.pDynamicState = &dynamic_state;
		pipeline_info.layout = layout;
		pipeline_info.renderPass = render_pass;
		pipeline_info.subpass = 0;
		result = vkCreateGraphicsPipelines(device, VK_NULL_HANDLE, 1, &pipeline_info, nullptr, &pipeline);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create graphics pipeline: VkResult %", static_cast<int32>(result));
		}
	}

	void GraphicsPipeline::shutdown()
	{
		if(device != VK_NULL_HANDLE)
		{
			if(pipeline != VK_NULL_HANDLE)
			{
				vkDestroyPipeline(device, pipeline, nullptr);
			}
			if(layout != VK_NULL_HANDLE)
			{
				vkDestroyPipelineLayout(device, layout, nullptr);
			}
		}
		pipeline = VK_NULL_HANDLE;
		layout = VK_NULL_HANDLE;
		device = VK_NULL_HANDLE;
	}

	void GraphicsPipeline::bind(VkCommandBuffer command_buffer) const
	{
		vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline);
	}

	void GraphicsPipeline::bind(VkCommandBuffer command_buffer, VkDescriptorSet descriptor_set) const
	{
		bind(command_buffer);
		vkCmdBindDescriptorSets(command_buffer, VK_PIPELINE_BIND_POINT_GRAPHICS, layout, 0, 1, &descriptor_set, 0, nullptr);
	}

	bool GraphicsPipeline::isInitialized() const
	{
		return pipeline != VK_NULL_HANDLE;
	}
}

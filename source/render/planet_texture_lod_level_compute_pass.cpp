#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_texture_lod_level_compute_pass.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>

namespace danikk_space_engine
{
	PlanetTextureLodLevelComputePass::~PlanetTextureLodLevelComputePass()
	{
		shutdown();
	}

	void PlanetTextureLodLevelComputePass::init(VkDescriptorSetLayout descriptor_layout)
	{
		compute_shader.init("shaders/planet_texture_lod_level.comp.spv");
		rebuildPipeline(descriptor_layout);
	}

	void PlanetTextureLodLevelComputePass::shutdown()
	{
		releasePipeline();
		compute_shader.shutdown();
	}

	void PlanetTextureLodLevelComputePass::releasePipeline()
	{
		const VkDevice device = getVulkanContext().getDevice();
		if(device != VK_NULL_HANDLE)
		{
			if(compute_pipeline != VK_NULL_HANDLE)
			{
				vkDestroyPipeline(device, compute_pipeline, nullptr);
			}
			if(pipeline_layout != VK_NULL_HANDLE)
			{
				vkDestroyPipelineLayout(device, pipeline_layout, nullptr);
			}
		}
		compute_pipeline = VK_NULL_HANDLE;
		pipeline_layout = VK_NULL_HANDLE;
	}

	void PlanetTextureLodLevelComputePass::rebuildPipeline(VkDescriptorSetLayout descriptor_layout)
	{
		releasePipeline();
		const VkDevice device = getVulkanContext().getDevice();
		VkPipelineLayoutCreateInfo layout_info{};
		layout_info.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
		layout_info.setLayoutCount = 1;
		layout_info.pSetLayouts = &descriptor_layout;
		VkResult result = vkCreatePipelineLayout(device, &layout_info, nullptr, &pipeline_layout);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create planet texture LOD compute pipeline layout: VkResult %", static_cast<int32>(result));
		}
		VkPipelineShaderStageCreateInfo shader_stage{};
		shader_stage.sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
		shader_stage.stage = VK_SHADER_STAGE_COMPUTE_BIT;
		shader_stage.module = compute_shader.getModule();
		shader_stage.pName = "main";
		VkComputePipelineCreateInfo pipeline_info{};
		pipeline_info.sType = VK_STRUCTURE_TYPE_COMPUTE_PIPELINE_CREATE_INFO;
		pipeline_info.stage = shader_stage;
		pipeline_info.layout = pipeline_layout;
		result = vkCreateComputePipelines(device, VK_NULL_HANDLE, 1, &pipeline_info, nullptr, &compute_pipeline);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create planet texture LOD compute pipeline: VkResult %", static_cast<int32>(result));
		}
	}

	void PlanetTextureLodLevelComputePass::record(VkCommandBuffer command_buffer, VkDescriptorSet descriptor_set,
		VkBuffer lod_result_buffer) const
	{
		if(compute_pipeline == VK_NULL_HANDLE)
		{
			return;
		}
		vkCmdBindPipeline(command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, compute_pipeline);
		vkCmdBindDescriptorSets(command_buffer, VK_PIPELINE_BIND_POINT_COMPUTE, pipeline_layout,
			0, 1, &descriptor_set, 0, nullptr);
		vkCmdDispatch(command_buffer, 1, 1, 1);
		VkBufferMemoryBarrier lod_result_barrier{};
		lod_result_barrier.sType = VK_STRUCTURE_TYPE_BUFFER_MEMORY_BARRIER;
		lod_result_barrier.srcAccessMask = VK_ACCESS_SHADER_WRITE_BIT;
		lod_result_barrier.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
		lod_result_barrier.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		lod_result_barrier.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
		lod_result_barrier.buffer = lod_result_buffer;
		lod_result_barrier.offset = 0;
		lod_result_barrier.size = VK_WHOLE_SIZE;
		vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
			VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
			0, 0, nullptr, 1, &lod_result_barrier, 0, nullptr);
	}
}

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/raycast_frame_resources.h>
#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/systems/material/system.h>

namespace danikk_space_engine
{
	void RaycastFrameResources::init()
	{
		createFrameBuffers();
		createDescriptors();
		uniform_buffer.init(sizeof(PlanetRenderUniforms));
	}

	void RaycastFrameResources::shutdown()
	{
		uniform_buffer.shutdown();
		descriptor_sets.shutdown();
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			frame_data[index].bvh_node_buffer.shutdown();
			frame_data[index].texture_lod_level_buffer.shutdown();
			frame_data[index].bvh_node_bytes = 0;
			frame_data[index].bvh_revision = ~uint64(0);
		}
	}

	void RaycastFrameResources::createDescriptors()
	{
		if(!getMaterialSystem().isLoaded() || getMaterialSystem().getMaterialCount() != default_materials::count)
		{
			formatFatalError("RaycastFrameResources requires a loaded material catalog");
		}
		VkDescriptorSetLayoutBinding bindings[descriptor_binding_count]{};
		bindings[bvh_node_binding].binding = bvh_node_binding;
		bindings[bvh_node_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[bvh_node_binding].descriptorCount = 1;
		bindings[bvh_node_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
		bindings[uniform_binding].binding = uniform_binding;
		bindings[uniform_binding].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		bindings[uniform_binding].descriptorCount = 1;
		bindings[uniform_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
		bindings[upscale_texture_binding].binding = upscale_texture_binding;
		bindings[upscale_texture_binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		bindings[upscale_texture_binding].descriptorCount = 1;
		bindings[upscale_texture_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		bindings[texture_lod_input_binding].binding = texture_lod_input_binding;
		bindings[texture_lod_input_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[texture_lod_input_binding].descriptorCount = 1;
		bindings[texture_lod_input_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
		bindings[texture_lod_output_binding].binding = texture_lod_output_binding;
		bindings[texture_lod_output_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[texture_lod_output_binding].descriptorCount = 1;
		bindings[texture_lod_output_binding].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
		VkDescriptorPoolSize pool_sizes[3]{};
		pool_sizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		pool_sizes[0].descriptorCount = frames_in_flight;
		pool_sizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		pool_sizes[1].descriptorCount = frames_in_flight;
		pool_sizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		pool_sizes[2].descriptorCount = frames_in_flight * 3;
		descriptor_sets.init(bindings, descriptor_binding_count, pool_sizes, 3);
	}

	void RaycastFrameResources::createFrameBuffers()
	{
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			frame_data[index].texture_lod_level_buffer.init(sizeof(float) * 4);
			const float initial_values[4] = {};
			frame_data[index].texture_lod_level_buffer.upload(initial_values, sizeof(initial_values));
			frame_data[index].bvh_node_buffer.init(bvh_node_buffer_size_bytes);
		}
	}

	void RaycastFrameResources::updateTargetDescriptors(VkSampler sampler, VkImageView view)
	{
		const VkDescriptorImageInfo image_info{sampler, view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		VkWriteDescriptorSet writes[frames_in_flight]{};
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[index].dstSet = descriptor_sets.getSet(index);
			writes[index].dstBinding = upscale_texture_binding;
			writes[index].descriptorCount = 1;
			writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[index].pImageInfo = &image_info;
		}
		descriptor_sets.update(writes, frames_in_flight);
	}

	void RaycastFrameResources::uploadFrameData(uint32 frame_index, const PlanetRenderUniforms& uniforms,
		std::span<const PlanetBvhNode> nodes, uint64 bvh_revision)
	{
		uniform_buffer.upload(frame_index, &uniforms, sizeof(PlanetRenderUniforms));
		FrameData& frame = frame_data[frame_index];
		if(frame.bvh_revision != bvh_revision)
		{
			if(nodes.size_bytes() > bvh_node_buffer_size_bytes)
			{
				formatFatalError("Unified planet BVH exceeds the fixed 128 MiB storage buffer capacity");
			}
			frame.bvh_node_buffer.upload(nodes.data(), nodes.size_bytes());
			frame.bvh_node_bytes = nodes.size_bytes();
			frame.bvh_revision = bvh_revision;
		}
	}

	void RaycastFrameResources::updateFrameDescriptors(uint32 frame_index, VkSampler target_sampler,
		VkImageView target_view)
	{
		const VkDescriptorImageInfo image_info{target_sampler, target_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		const FrameData& frame = frame_data[frame_index];
		const VkDescriptorBufferInfo node_info{frame.bvh_node_buffer.getBuffer(), 0, frame.bvh_node_bytes};
		const VkDescriptorBufferInfo uniform_info{uniform_buffer.getBuffer(frame_index), 0,
			sizeof(PlanetRenderUniforms)};
		const uint32 previous_frame_index = (frame_index + frames_in_flight - 1) % frames_in_flight;
		const VkDescriptorBufferInfo texture_lod_input_info{
			frame_data[previous_frame_index].texture_lod_level_buffer.getBuffer(), 0, sizeof(float) * 4};
		const VkDescriptorBufferInfo texture_lod_output_info{
			frame_data[frame_index].texture_lod_level_buffer.getBuffer(), 0, sizeof(float) * 4};
		VkWriteDescriptorSet writes[descriptor_binding_count]{};
		writes[bvh_node_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[bvh_node_binding].dstBinding = bvh_node_binding;
		writes[bvh_node_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		writes[bvh_node_binding].pBufferInfo = &node_info;
		writes[uniform_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[uniform_binding].dstBinding = uniform_binding;
		writes[uniform_binding].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		writes[uniform_binding].pBufferInfo = &uniform_info;
		writes[upscale_texture_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[upscale_texture_binding].dstBinding = upscale_texture_binding;
		writes[upscale_texture_binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		writes[upscale_texture_binding].pImageInfo = &image_info;
		writes[texture_lod_input_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[texture_lod_input_binding].dstBinding = texture_lod_input_binding;
		writes[texture_lod_input_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		writes[texture_lod_input_binding].pBufferInfo = &texture_lod_input_info;
		writes[texture_lod_output_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[texture_lod_output_binding].dstBinding = texture_lod_output_binding;
		writes[texture_lod_output_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		writes[texture_lod_output_binding].pBufferInfo = &texture_lod_output_info;
		for(uint32 index = 0; index < descriptor_binding_count; ++index)
		{
			writes[index].dstSet = descriptor_sets.getSet(frame_index);
			writes[index].descriptorCount = 1;
		}
		descriptor_sets.update(writes, descriptor_binding_count);
	}

	VkDescriptorSetLayout RaycastFrameResources::getLayout() const
	{
		return descriptor_sets.getLayout();
	}

	VkDescriptorSet RaycastFrameResources::getSet(uint32 frame_index) const
	{
		return descriptor_sets.getSet(frame_index);
	}

	VkBuffer RaycastFrameResources::getTextureLodLevelBuffer(uint32 frame_index) const
	{
		return frame_data[frame_index].texture_lod_level_buffer.getBuffer();
	}
}

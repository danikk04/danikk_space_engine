#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_lod_window_manager.h>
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
			frame_data[index].chunk_collision_mask_buffer.shutdown();
			frame_data[index].lod_chunk_cache_buffer.shutdown();
			frame_data[index].texture_lod_level_buffer.shutdown();
		}
	}

	void RaycastFrameResources::createDescriptors()
	{
		if(!getMaterialSystem().isLoaded() || getMaterialSystem().getMaterialCount() != default_materials::count)
		{
			formatFatalError("RaycastFrameResources requires a loaded material catalog");
		}
		VkDescriptorSetLayoutBinding bindings[descriptor_binding_count]{};
		for(uint32 index = 0; index < uniform_binding; ++index)
		{
			bindings[index].binding = index;
			bindings[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			bindings[index].descriptorCount = 1;
			bindings[index].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
		}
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
		bindings[lod_chunk_cache_binding].binding = lod_chunk_cache_binding;
		bindings[lod_chunk_cache_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[lod_chunk_cache_binding].descriptorCount = 1;
		bindings[lod_chunk_cache_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
		bindings[chunk_collision_mask_binding].binding = chunk_collision_mask_binding;
		bindings[chunk_collision_mask_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[chunk_collision_mask_binding].descriptorCount = 1;
		bindings[chunk_collision_mask_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
		VkDescriptorPoolSize pool_sizes[3]{};
		pool_sizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		pool_sizes[0].descriptorCount = frames_in_flight * sampled_image_binding_count;
		pool_sizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		pool_sizes[1].descriptorCount = frames_in_flight;
		pool_sizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		pool_sizes[2].descriptorCount = frames_in_flight * 4;
		descriptor_sets.init(bindings, descriptor_binding_count, pool_sizes, 3);
	}

	void RaycastFrameResources::createFrameBuffers()
	{
		const size_t cache_map_size = sizeof(int32) * PlanetLodWindowManager::lod_count * 27;
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			frame_data[index].texture_lod_level_buffer.init(sizeof(float) * 4);
			const float initial_values[4] = {};
			frame_data[index].texture_lod_level_buffer.upload(initial_values, sizeof(initial_values));
			frame_data[index].lod_chunk_cache_buffer.init(cache_map_size);
			const size_t collision_mask_size = PlanetLodChunkCache::capacity
				* PlanetLodChunkCache::CollisionMask::word_count * sizeof(uint32);
			frame_data[index].chunk_collision_mask_buffer.init(collision_mask_size);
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
		std::span<const int32> chunk_cache_slots, std::span<const uint32> collision_mask_words)
	{
		uniform_buffer.upload(frame_index, &uniforms, sizeof(PlanetRenderUniforms));
		frame_data[frame_index].lod_chunk_cache_buffer.upload(chunk_cache_slots.data(), chunk_cache_slots.size_bytes());
		frame_data[frame_index].chunk_collision_mask_buffer.upload(collision_mask_words.data(),
			collision_mask_words.size_bytes());
	}

	void RaycastFrameResources::updateFrameDescriptors(uint32 frame_index, const PlanetLodTextureAtlas& atlas,
		VkSampler target_sampler, VkImageView target_view)
	{
		VkDescriptorImageInfo image_infos[sampled_image_binding_count]{};
		image_infos[0] = {atlas.getTerrainDensityTexture().getSampler(),
			atlas.getTerrainDensityTexture().getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[1] = {atlas.getMaterialTexture().getSampler(),
			atlas.getMaterialTexture().getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[2] = {atlas.getGradientTexture().getSampler(),
			atlas.getGradientTexture().getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[3] = {atlas.getFluidDensityTexture().getSampler(),
			atlas.getFluidDensityTexture().getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[uniform_binding] = {target_sampler, target_view, VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		VkDescriptorBufferInfo uniform_info{uniform_buffer.getBuffer(frame_index), 0, sizeof(PlanetRenderUniforms)};
		const uint32 previous_frame_index = (frame_index + frames_in_flight - 1) % frames_in_flight;
		VkDescriptorBufferInfo texture_lod_input_info{
			frame_data[previous_frame_index].texture_lod_level_buffer.getBuffer(), 0, sizeof(float) * 4};
		VkDescriptorBufferInfo texture_lod_output_info{
			frame_data[frame_index].texture_lod_level_buffer.getBuffer(), 0, sizeof(float) * 4};
		const VkDeviceSize cache_map_size = sizeof(int32) * PlanetLodWindowManager::lod_count * 27;
		VkDescriptorBufferInfo lod_chunk_cache_info{
			frame_data[frame_index].lod_chunk_cache_buffer.getBuffer(), 0, cache_map_size};
		const VkDeviceSize collision_mask_size = PlanetLodChunkCache::capacity
			* PlanetLodChunkCache::CollisionMask::word_count * sizeof(uint32);
		VkDescriptorBufferInfo collision_mask_info{
			frame_data[frame_index].chunk_collision_mask_buffer.getBuffer(), 0, collision_mask_size};
		VkWriteDescriptorSet writes[descriptor_binding_count]{};
		for(uint32 index = 0; index < uniform_binding; ++index)
		{
			writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[index].dstSet = descriptor_sets.getSet(frame_index);
			writes[index].dstBinding = index;
			writes[index].descriptorCount = 1;
			writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[index].pImageInfo = &image_infos[index];
		}
		writes[uniform_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[uniform_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[uniform_binding].dstBinding = uniform_binding;
		writes[uniform_binding].descriptorCount = 1;
		writes[uniform_binding].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		writes[uniform_binding].pBufferInfo = &uniform_info;
		writes[upscale_texture_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[upscale_texture_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[upscale_texture_binding].dstBinding = upscale_texture_binding;
		writes[upscale_texture_binding].descriptorCount = 1;
		writes[upscale_texture_binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		writes[upscale_texture_binding].pImageInfo = &image_infos[uniform_binding];
		writes[texture_lod_input_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[texture_lod_input_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[texture_lod_input_binding].dstBinding = texture_lod_input_binding;
		writes[texture_lod_input_binding].descriptorCount = 1;
		writes[texture_lod_input_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		writes[texture_lod_input_binding].pBufferInfo = &texture_lod_input_info;
		writes[texture_lod_output_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[texture_lod_output_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[texture_lod_output_binding].dstBinding = texture_lod_output_binding;
		writes[texture_lod_output_binding].descriptorCount = 1;
		writes[texture_lod_output_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		writes[texture_lod_output_binding].pBufferInfo = &texture_lod_output_info;
		writes[lod_chunk_cache_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[lod_chunk_cache_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[lod_chunk_cache_binding].dstBinding = lod_chunk_cache_binding;
		writes[lod_chunk_cache_binding].descriptorCount = 1;
		writes[lod_chunk_cache_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		writes[lod_chunk_cache_binding].pBufferInfo = &lod_chunk_cache_info;
		writes[chunk_collision_mask_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[chunk_collision_mask_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[chunk_collision_mask_binding].dstBinding = chunk_collision_mask_binding;
		writes[chunk_collision_mask_binding].descriptorCount = 1;
		writes[chunk_collision_mask_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		writes[chunk_collision_mask_binding].pBufferInfo = &collision_mask_info;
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

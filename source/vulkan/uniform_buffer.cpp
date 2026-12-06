#include <cstring>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/vulkan/uniform_buffer.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>

namespace danikk_space_engine
{
	UniformBuffer::~UniformBuffer()
	{
		shutdown();
	}

	void UniformBuffer::init(VkDeviceSize byte_size)
	{
		shutdown();
		VkDevice device = getVulkanContext().getDevice();
		for(uint32 index = 0; index < 2; ++index)
		{
			VkBufferCreateInfo buffer_info{};
			buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
			buffer_info.size = byte_size;
			buffer_info.usage = VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT;
			buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
			VkResult result = vkCreateBuffer(device, &buffer_info, nullptr, &buffers[index]);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot create uniform buffer: VkResult %", static_cast<int32>(result));
			}
			VkMemoryRequirements requirements{};
			vkGetBufferMemoryRequirements(device, buffers[index], &requirements);
			VkMemoryAllocateInfo allocation_info{};
			allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
			allocation_info.allocationSize = requirements.size;
			allocation_info.memoryTypeIndex = getVulkanContext().findMemoryType(requirements.memoryTypeBits,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
			result = vkAllocateMemory(device, &allocation_info, nullptr, &memories[index]);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot allocate uniform buffer memory: VkResult %", static_cast<int32>(result));
			}
			result = vkBindBufferMemory(device, buffers[index], memories[index], 0);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot bind uniform buffer memory: VkResult %", static_cast<int32>(result));
			}
		}
	}

	void UniformBuffer::upload(uint32 frame_index, const void* data, VkDeviceSize byte_size)
	{
		if(frame_index >= 2 || memories[frame_index] == VK_NULL_HANDLE)
		{
			formatFatalError("Cannot upload to an uninitialized uniform buffer frame");
		}
		void* mapped_data = nullptr;
		const VkResult result = vkMapMemory(getVulkanContext().getDevice(), memories[frame_index], 0, byte_size, 0, &mapped_data);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot map uniform buffer memory: VkResult %", static_cast<int32>(result));
		}
		std::memcpy(mapped_data, data, static_cast<size_t>(byte_size));
		vkUnmapMemory(getVulkanContext().getDevice(), memories[frame_index]);
	}

	VkBuffer UniformBuffer::getBuffer(uint32 frame_index) const
	{
		if(frame_index >= 2)
		{
			formatFatalError("Uniform buffer frame index is out of range");
		}
		return buffers[frame_index];
	}

	void UniformBuffer::shutdown()
	{
		const VkDevice device = getVulkanContext().getDevice();
		for(uint32 index = 0; index < 2; ++index)
		{
			if(buffers[index] != VK_NULL_HANDLE && device != VK_NULL_HANDLE)
			{
				vkDestroyBuffer(device, buffers[index], nullptr);
			}
			if(memories[index] != VK_NULL_HANDLE && device != VK_NULL_HANDLE)
			{
				vkFreeMemory(device, memories[index], nullptr);
			}
			buffers[index] = VK_NULL_HANDLE;
			memories[index] = VK_NULL_HANDLE;
		}
	}
}

#include <cstring>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/vulkan/storage_buffer.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>

namespace danikk_space_engine
{
	StorageBuffer::~StorageBuffer()
	{
		shutdown();
	}

	void StorageBuffer::init(VkDeviceSize byte_size)
	{
		shutdown();
		byte_size = glm::max<VkDeviceSize>(byte_size, 16);
		const VkDevice device = getVulkanContext().getDevice();
		VkBufferCreateInfo buffer_info{};
		buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
		buffer_info.size = byte_size;
		buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
		buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		VkResult result = vkCreateBuffer(device, &buffer_info, nullptr, &buffer);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create storage buffer: VkResult %", static_cast<int32>(result));
		}
		VkMemoryRequirements requirements{};
		vkGetBufferMemoryRequirements(device, buffer, &requirements);
		VkMemoryAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		allocation_info.allocationSize = requirements.size;
		allocation_info.memoryTypeIndex = getVulkanContext().findMemoryType(requirements.memoryTypeBits,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
		result = vkAllocateMemory(device, &allocation_info, nullptr, &memory);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot allocate storage buffer memory: VkResult %", static_cast<int32>(result));
		}
		result = vkBindBufferMemory(device, buffer, memory, 0);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot bind storage buffer memory: VkResult %", static_cast<int32>(result));
		}
	}

	void StorageBuffer::upload(const void* data, VkDeviceSize byte_size)
	{
		if(buffer == VK_NULL_HANDLE || memory == VK_NULL_HANDLE)
		{
			formatFatalError("Cannot upload to an uninitialized storage buffer");
		}
		void* mapped_data = nullptr;
		const VkResult result = vkMapMemory(getVulkanContext().getDevice(), memory, 0, byte_size, 0, &mapped_data);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot map storage buffer memory: VkResult %", static_cast<int32>(result));
		}
		std::memcpy(mapped_data, data, static_cast<size_t>(byte_size));
		vkUnmapMemory(getVulkanContext().getDevice(), memory);
	}

	VkBuffer StorageBuffer::getBuffer() const
	{
		return buffer;
	}

	void StorageBuffer::shutdown()
	{
		const VkDevice device = getVulkanContext().getDevice();
		if(buffer != VK_NULL_HANDLE && device != VK_NULL_HANDLE)
		{
			vkDestroyBuffer(device, buffer, nullptr);
		}
		if(memory != VK_NULL_HANDLE && device != VK_NULL_HANDLE)
		{
			vkFreeMemory(device, memory, nullptr);
		}
		buffer = VK_NULL_HANDLE;
		memory = VK_NULL_HANDLE;
	}
}

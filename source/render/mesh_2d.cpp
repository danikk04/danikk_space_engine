#include <cstring>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/vulkan_context.h>
#include <danikk_space_engine/render/mesh_2d.h>

namespace danikk_space_engine::render
{
	Mesh2D::Mesh2D() : device(VK_NULL_HANDLE), vertex_buffer(VK_NULL_HANDLE), vertex_memory(VK_NULL_HANDLE), vertex_count(0)
	{
	}

	Mesh2D::~Mesh2D()
	{
		shutdown();
	}

	void Mesh2D::init(const Mesh2DVertex* vertices, uint32 vertex_count)
	{
		shutdown();
		if(vertices == nullptr || vertex_count == 0)
		{
			formatFatalError("Mesh2D::init requires at least one vertex");
		}
		VkPhysicalDevice physical_device = getVulkanContext().getPhysicalDevice();
		device = getVulkanContext().getDevice();
		this->vertex_count = vertex_count;
		const VkDeviceSize buffer_size = sizeof(Mesh2DVertex) * vertex_count;
		VkBufferCreateInfo buffer_info{};
		buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
		buffer_info.size = buffer_size;
		buffer_info.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
		buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		VkResult result = vkCreateBuffer(device, &buffer_info, nullptr, &vertex_buffer);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create Mesh2D vertex buffer: VkResult %", static_cast<int32>(result));
		}

		VkMemoryRequirements memory_requirements{};
		vkGetBufferMemoryRequirements(device, vertex_buffer, &memory_requirements);
		VkPhysicalDeviceMemoryProperties memory_properties{};
		vkGetPhysicalDeviceMemoryProperties(physical_device, &memory_properties);
		uint32 memory_type_index = memory_properties.memoryTypeCount;
		for(uint32 index = 0; index < memory_properties.memoryTypeCount; ++index)
		{
			const bool type_is_allowed = (memory_requirements.memoryTypeBits & (1u << index)) != 0;
			const VkMemoryPropertyFlags properties = memory_properties.memoryTypes[index].propertyFlags;
			const VkMemoryPropertyFlags required_properties = VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT;
			if(type_is_allowed && (properties & required_properties) == required_properties)
			{
				memory_type_index = index;
				break;
			}
		}
		if(memory_type_index == memory_properties.memoryTypeCount)
		{
			formatFatalError("Cannot find host-visible coherent memory for Mesh2D vertex buffer");
		}

		VkMemoryAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		allocation_info.allocationSize = memory_requirements.size;
		allocation_info.memoryTypeIndex = memory_type_index;
		result = vkAllocateMemory(device, &allocation_info, nullptr, &vertex_memory);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot allocate Mesh2D vertex buffer memory: VkResult %", static_cast<int32>(result));
		}
		result = vkBindBufferMemory(device, vertex_buffer, vertex_memory, 0);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot bind Mesh2D vertex buffer memory: VkResult %", static_cast<int32>(result));
		}

		void* mapped_data = nullptr;
		result = vkMapMemory(device, vertex_memory, 0, buffer_size, 0, &mapped_data);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot map Mesh2D vertex buffer memory: VkResult %", static_cast<int32>(result));
		}
		memcpy(mapped_data, vertices, static_cast<size_t>(buffer_size));
		vkUnmapMemory(device, vertex_memory);
	}

	void Mesh2D::shutdown()
	{
		if(device != VK_NULL_HANDLE)
		{
			if(vertex_buffer != VK_NULL_HANDLE)
			{
				vkDestroyBuffer(device, vertex_buffer, nullptr);
			}
			if(vertex_memory != VK_NULL_HANDLE)
			{
				vkFreeMemory(device, vertex_memory, nullptr);
			}
		}
		vertex_count = 0;
		vertex_buffer = VK_NULL_HANDLE;
		vertex_memory = VK_NULL_HANDLE;
		device = VK_NULL_HANDLE;
	}

	void Mesh2D::render(VkCommandBuffer command_buffer) const
	{
		const VkDeviceSize offset = 0;
		vkCmdBindVertexBuffers(command_buffer, 0, 1, &vertex_buffer, &offset);
		vkCmdDraw(command_buffer, vertex_count, 1, 0, 0);
	}
}

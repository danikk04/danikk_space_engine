#include <cstring>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/vulkan_context.h>
#include <danikk_space_engine/render/texture_2d.h>

namespace danikk_space_engine::render
{
	namespace
	{
		struct TextureUploadData
		{
			VkImage image;
			VkBuffer staging_buffer;
			VkExtent2D extent;
		};

		uint32 findMemoryType(VkPhysicalDevice physical_device, uint32 allowed_types, VkMemoryPropertyFlags required_properties)
		{
			VkPhysicalDeviceMemoryProperties memory_properties{};
			vkGetPhysicalDeviceMemoryProperties(physical_device, &memory_properties);
			for(uint32 index = 0; index < memory_properties.memoryTypeCount; ++index)
			{
				const bool type_is_allowed = (allowed_types & (1u << index)) != 0;
				const VkMemoryPropertyFlags properties = memory_properties.memoryTypes[index].propertyFlags;
				if(type_is_allowed && (properties & required_properties) == required_properties)
				{
					return index;
				}
			}
			formatFatalError("Cannot find a compatible Vulkan memory type for a 2D texture");
			return 0;
		}

		void createBuffer(VkPhysicalDevice physical_device, VkDevice device, VkDeviceSize size, VkBufferUsageFlags usage,
			VkMemoryPropertyFlags memory_properties, VkBuffer& buffer, VkDeviceMemory& memory)
		{
			VkBufferCreateInfo buffer_info{};
			buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
			buffer_info.size = size;
			buffer_info.usage = usage;
			buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
			VkResult result = vkCreateBuffer(device, &buffer_info, nullptr, &buffer);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot create a 2D texture staging buffer: VkResult %", static_cast<int32>(result));
			}
			VkMemoryRequirements requirements{};
			vkGetBufferMemoryRequirements(device, buffer, &requirements);
			VkMemoryAllocateInfo allocation_info{};
			allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
			allocation_info.allocationSize = requirements.size;
			allocation_info.memoryTypeIndex = findMemoryType(physical_device, requirements.memoryTypeBits, memory_properties);
			result = vkAllocateMemory(device, &allocation_info, nullptr, &memory);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot allocate 2D texture staging memory: VkResult %", static_cast<int32>(result));
			}
			result = vkBindBufferMemory(device, buffer, memory, 0);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot bind 2D texture staging memory: VkResult %", static_cast<int32>(result));
			}
		}

		void recordTextureUpload(VkCommandBuffer command_buffer, void* user_data)
		{
			const TextureUploadData& upload = *static_cast<const TextureUploadData*>(user_data);
			VkImageMemoryBarrier to_transfer{};
			to_transfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
			to_transfer.srcAccessMask = 0;
			to_transfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
			to_transfer.oldLayout = VK_IMAGE_LAYOUT_UNDEFINED;
			to_transfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
			to_transfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			to_transfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			to_transfer.image = upload.image;
			to_transfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			to_transfer.subresourceRange.baseMipLevel = 0;
			to_transfer.subresourceRange.levelCount = 1;
			to_transfer.subresourceRange.baseArrayLayer = 0;
			to_transfer.subresourceRange.layerCount = 1;
			vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT, VK_PIPELINE_STAGE_TRANSFER_BIT,
				0, 0, nullptr, 0, nullptr, 1, &to_transfer);

			VkBufferImageCopy copy_region{};
			copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			copy_region.imageSubresource.mipLevel = 0;
			copy_region.imageSubresource.baseArrayLayer = 0;
			copy_region.imageSubresource.layerCount = 1;
			copy_region.imageExtent = {upload.extent.width, upload.extent.height, 1};
			vkCmdCopyBufferToImage(command_buffer, upload.staging_buffer, upload.image,
				VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy_region);

			VkImageMemoryBarrier to_shader{};
			to_shader.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
			to_shader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
			to_shader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
			to_shader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
			to_shader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
			to_shader.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			to_shader.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			to_shader.image = upload.image;
			to_shader.subresourceRange = to_transfer.subresourceRange;
			vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT, VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT,
				0, 0, nullptr, 0, nullptr, 1, &to_shader);
		}
	}

	Texture2D::Texture2D() : device(VK_NULL_HANDLE), image(VK_NULL_HANDLE), memory(VK_NULL_HANDLE), view(VK_NULL_HANDLE),
		sampler(VK_NULL_HANDLE), width(0), height(0), format(VK_FORMAT_UNDEFINED)
	{
	}

	Texture2D::~Texture2D()
	{
		shutdown();
	}

	Texture2D::Texture2D(Texture2D&& other) noexcept
		: device(other.device), image(other.image), memory(other.memory), view(other.view), sampler(other.sampler),
		  width(other.width), height(other.height), format(other.format)
	{
		other.device = VK_NULL_HANDLE;
		other.image = VK_NULL_HANDLE;
		other.memory = VK_NULL_HANDLE;
		other.view = VK_NULL_HANDLE;
		other.sampler = VK_NULL_HANDLE;
		other.width = 0;
		other.height = 0;
		other.format = VK_FORMAT_UNDEFINED;
	}

	Texture2D& Texture2D::operator=(Texture2D&& other) noexcept
	{
		if(this != &other)
		{
			shutdown();
			device = other.device;
			image = other.image;
			memory = other.memory;
			view = other.view;
			sampler = other.sampler;
			width = other.width;
			height = other.height;
			format = other.format;
			other.device = VK_NULL_HANDLE;
			other.image = VK_NULL_HANDLE;
			other.memory = VK_NULL_HANDLE;
			other.view = VK_NULL_HANDLE;
			other.sampler = VK_NULL_HANDLE;
			other.width = 0;
			other.height = 0;
			other.format = VK_FORMAT_UNDEFINED;
		}
		return *this;
	}

	void Texture2D::init(uint32 texture_width, uint32 texture_height, VkFormat texture_format, const void* pixels,
		size_t byte_count, VkFilter filter)
	{
		shutdown();
		if(texture_width == 0 || texture_height == 0 || pixels == nullptr || byte_count == 0)
		{
			formatFatalError("Texture2D::init requires non-empty pixel data and dimensions");
		}
		VkPhysicalDevice physical_device = getVulkanContext().getPhysicalDevice();
		device = getVulkanContext().getDevice();
		width = texture_width;
		height = texture_height;
		format = texture_format;
		VkBuffer staging_buffer = VK_NULL_HANDLE;
		VkDeviceMemory staging_memory = VK_NULL_HANDLE;
		createBuffer(physical_device, device, byte_count, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, staging_buffer, staging_memory);
		void* mapped_data = nullptr;
		VkResult result = vkMapMemory(device, staging_memory, 0, byte_count, 0, &mapped_data);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot map 2D texture staging memory: VkResult %", static_cast<int32>(result));
		}
		memcpy(mapped_data, pixels, byte_count);
		vkUnmapMemory(device, staging_memory);

		VkImageCreateInfo image_info{};
		image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		image_info.imageType = VK_IMAGE_TYPE_2D;
		image_info.format = format;
		image_info.extent = {width, height, 1};
		image_info.mipLevels = 1;
		image_info.arrayLayers = 1;
		image_info.samples = VK_SAMPLE_COUNT_1_BIT;
		image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
		image_info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		result = vkCreateImage(device, &image_info, nullptr, &image);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create a 2D texture image: VkResult %", static_cast<int32>(result));
		}
		VkMemoryRequirements image_requirements{};
		vkGetImageMemoryRequirements(device, image, &image_requirements);
		VkMemoryAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		allocation_info.allocationSize = image_requirements.size;
		allocation_info.memoryTypeIndex = findMemoryType(physical_device, image_requirements.memoryTypeBits,
			VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		result = vkAllocateMemory(device, &allocation_info, nullptr, &memory);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot allocate 2D texture memory: VkResult %", static_cast<int32>(result));
		}
		result = vkBindImageMemory(device, image, memory, 0);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot bind 2D texture memory: VkResult %", static_cast<int32>(result));
		}

		VkImageViewCreateInfo view_info{};
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.image = image;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = format;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.baseMipLevel = 0;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.baseArrayLayer = 0;
		view_info.subresourceRange.layerCount = 1;
		result = vkCreateImageView(device, &view_info, nullptr, &view);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create a 2D texture view: VkResult %", static_cast<int32>(result));
		}

		VkSamplerCreateInfo sampler_info{};
		sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
		sampler_info.magFilter = filter;
		sampler_info.minFilter = filter;
		sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler_info.maxAnisotropy = 1.0f;
		sampler_info.maxLod = 0.0f;
		result = vkCreateSampler(device, &sampler_info, nullptr, &sampler);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create a 2D texture sampler: VkResult %", static_cast<int32>(result));
		}

		TextureUploadData upload_data{image, staging_buffer, VkExtent2D{width, height}};
		getVulkanContext().executeImmediateCommands(recordTextureUpload, &upload_data);
		vkDestroyBuffer(device, staging_buffer, nullptr);
		vkFreeMemory(device, staging_memory, nullptr);
	}

	void Texture2D::shutdown()
	{
		if(device != VK_NULL_HANDLE)
		{
			if(sampler != VK_NULL_HANDLE)
			{
				vkDestroySampler(device, sampler, nullptr);
			}
			if(view != VK_NULL_HANDLE)
			{
				vkDestroyImageView(device, view, nullptr);
			}
			if(image != VK_NULL_HANDLE)
			{
				vkDestroyImage(device, image, nullptr);
			}
			if(memory != VK_NULL_HANDLE)
			{
				vkFreeMemory(device, memory, nullptr);
			}
		}
		device = VK_NULL_HANDLE;
		image = VK_NULL_HANDLE;
		memory = VK_NULL_HANDLE;
		view = VK_NULL_HANDLE;
		sampler = VK_NULL_HANDLE;
		width = 0;
		height = 0;
		format = VK_FORMAT_UNDEFINED;
	}

	VkImageView Texture2D::getView() const { return view; }
	VkSampler Texture2D::getSampler() const { return sampler; }
	uint32 Texture2D::getWidth() const { return width; }
	uint32 Texture2D::getHeight() const { return height; }
	VkFormat Texture2D::getFormat() const { return format; }
}

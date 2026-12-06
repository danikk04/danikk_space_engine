#include <cstring>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>
#include <danikk_space_engine/vulkan/texture_3d.h>

namespace danikk_space_engine
{
	namespace
	{
		struct TextureUploadData
		{
			VkImage image;
			VkBuffer staging_buffer;
			VkOffset3D offset;
			VkExtent3D extent;
			bool was_initialized;
		};

		uint32 findMemoryType(VkPhysicalDevice physical_device, uint32 allowed_types, VkMemoryPropertyFlags required_properties)
		{
			VkPhysicalDeviceMemoryProperties memory_properties{};
			vkGetPhysicalDeviceMemoryProperties(physical_device, &memory_properties);
			for(uint32 index = 0; index < memory_properties.memoryTypeCount; ++index)
			{
				const bool allowed = (allowed_types & (1u << index)) != 0;
				const VkMemoryPropertyFlags properties = memory_properties.memoryTypes[index].propertyFlags;
				if(allowed && (properties & required_properties) == required_properties)
				{
					return index;
				}
			}
			formatFatalError("Cannot find a compatible Vulkan memory type for a 3D texture");
			return 0;
		}

		void createBuffer(VkPhysicalDevice physical_device, VkDevice device, VkDeviceSize size,
			VkBuffer& buffer, VkDeviceMemory& memory)
		{
			VkBufferCreateInfo buffer_info{};
			buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
			buffer_info.size = size;
			buffer_info.usage = VK_BUFFER_USAGE_TRANSFER_SRC_BIT;
			buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
			VkResult result = vkCreateBuffer(device, &buffer_info, nullptr, &buffer);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot create a 3D texture staging buffer: VkResult %", static_cast<int32>(result));
			}
			VkMemoryRequirements requirements{};
			vkGetBufferMemoryRequirements(device, buffer, &requirements);
			VkMemoryAllocateInfo allocation_info{};
			allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
			allocation_info.allocationSize = requirements.size;
			allocation_info.memoryTypeIndex = findMemoryType(physical_device, requirements.memoryTypeBits,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
			result = vkAllocateMemory(device, &allocation_info, nullptr, &memory);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot allocate 3D texture staging memory: VkResult %", static_cast<int32>(result));
			}
			result = vkBindBufferMemory(device, buffer, memory, 0);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot bind 3D texture staging memory: VkResult %", static_cast<int32>(result));
			}
		}

		void recordTextureUpload(VkCommandBuffer command_buffer, void* user_data)
		{
			const TextureUploadData& upload = *static_cast<const TextureUploadData*>(user_data);
			VkImageMemoryBarrier to_transfer{};
			to_transfer.sType = VK_STRUCTURE_TYPE_IMAGE_MEMORY_BARRIER;
			to_transfer.srcAccessMask = upload.was_initialized ? VK_ACCESS_SHADER_READ_BIT : 0;
			to_transfer.dstAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
			to_transfer.oldLayout = upload.was_initialized ? VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL : VK_IMAGE_LAYOUT_UNDEFINED;
			to_transfer.newLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
			to_transfer.srcQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			to_transfer.dstQueueFamilyIndex = VK_QUEUE_FAMILY_IGNORED;
			to_transfer.image = upload.image;
			to_transfer.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			to_transfer.subresourceRange.levelCount = 1;
			to_transfer.subresourceRange.layerCount = 1;
			vkCmdPipelineBarrier(command_buffer,
				upload.was_initialized
					? VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT
					: VK_PIPELINE_STAGE_TOP_OF_PIPE_BIT,
				VK_PIPELINE_STAGE_TRANSFER_BIT, 0, 0, nullptr, 0, nullptr, 1, &to_transfer);

			VkBufferImageCopy copy_region{};
			copy_region.imageSubresource.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			copy_region.imageSubresource.layerCount = 1;
			copy_region.imageExtent = upload.extent;
			if(upload.staging_buffer != VK_NULL_HANDLE)
			{
				copy_region.imageOffset = upload.offset;
				vkCmdCopyBufferToImage(command_buffer, upload.staging_buffer, upload.image,
					VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL, 1, &copy_region);
			}

			VkImageMemoryBarrier to_shader = to_transfer;
			to_shader.srcAccessMask = VK_ACCESS_TRANSFER_WRITE_BIT;
			to_shader.dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
			to_shader.oldLayout = VK_IMAGE_LAYOUT_TRANSFER_DST_OPTIMAL;
			to_shader.newLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
			vkCmdPipelineBarrier(command_buffer, VK_PIPELINE_STAGE_TRANSFER_BIT,
				VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT | VK_PIPELINE_STAGE_COMPUTE_SHADER_BIT,
				0, 0, nullptr, 0, nullptr, 1, &to_shader);
		}
	}

	Texture3D::Texture3D() : device(VK_NULL_HANDLE), image(VK_NULL_HANDLE), memory(VK_NULL_HANDLE), view(VK_NULL_HANDLE),
		sampler(VK_NULL_HANDLE), width(0), height(0), depth(0), format(VK_FORMAT_UNDEFINED)
	{
	}

	Texture3D::~Texture3D() { shutdown(); }

	Texture3D::Texture3D(Texture3D&& other) noexcept
		: device(other.device), image(other.image), memory(other.memory), view(other.view), sampler(other.sampler),
		  width(other.width), height(other.height), depth(other.depth), format(other.format)
	{
		frame_uploads[0] = std::move(other.frame_uploads[0]);
		frame_uploads[1] = std::move(other.frame_uploads[1]);
		other.frame_uploads[0].clear();
		other.frame_uploads[1].clear();
		other.device = VK_NULL_HANDLE;
		other.image = VK_NULL_HANDLE;
		other.memory = VK_NULL_HANDLE;
		other.view = VK_NULL_HANDLE;
		other.sampler = VK_NULL_HANDLE;
		other.width = other.height = other.depth = 0;
		other.format = VK_FORMAT_UNDEFINED;
	}

	Texture3D& Texture3D::operator=(Texture3D&& other) noexcept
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
			depth = other.depth;
			format = other.format;
			frame_uploads[0] = std::move(other.frame_uploads[0]);
			frame_uploads[1] = std::move(other.frame_uploads[1]);
			other.frame_uploads[0].clear();
			other.frame_uploads[1].clear();
			other.device = VK_NULL_HANDLE;
			other.image = VK_NULL_HANDLE;
			other.memory = VK_NULL_HANDLE;
			other.view = VK_NULL_HANDLE;
			other.sampler = VK_NULL_HANDLE;
			other.width = other.height = other.depth = 0;
			other.format = VK_FORMAT_UNDEFINED;
		}
		return *this;
	}

	void Texture3D::init(uint32 texture_width, uint32 texture_height, uint32 texture_depth, VkFormat texture_format, VkFilter filter)
	{
		shutdown();
		if(texture_width == 0 || texture_height == 0 || texture_depth == 0)
		{
			formatFatalError("Texture3D::init requires non-zero dimensions");
		}
		VkPhysicalDevice physical_device = getVulkanContext().getPhysicalDevice();
		device = getVulkanContext().getDevice();
		width = texture_width;
		height = texture_height;
		depth = texture_depth;
		format = texture_format;
		VkImageCreateInfo image_info{};
		image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		image_info.imageType = VK_IMAGE_TYPE_3D;
		image_info.format = format;
		image_info.extent = {width, height, depth};
		image_info.mipLevels = 1;
		image_info.arrayLayers = 1;
		image_info.samples = VK_SAMPLE_COUNT_1_BIT;
		image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
		image_info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		VkResult result = vkCreateImage(device, &image_info, nullptr, &image);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create a 3D texture image: VkResult %", static_cast<int32>(result));
		}
		VkMemoryRequirements requirements{};
		vkGetImageMemoryRequirements(device, image, &requirements);
		VkMemoryAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		allocation_info.allocationSize = requirements.size;
		allocation_info.memoryTypeIndex = findMemoryType(physical_device, requirements.memoryTypeBits,
			VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		result = vkAllocateMemory(device, &allocation_info, nullptr, &memory);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot allocate 3D texture memory: VkResult %", static_cast<int32>(result));
		}
		result = vkBindImageMemory(device, image, memory, 0);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot bind 3D texture memory: VkResult %", static_cast<int32>(result));
		}
		VkImageViewCreateInfo view_info{};
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.image = image;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_3D;
		view_info.format = format;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.layerCount = 1;
		result = vkCreateImageView(device, &view_info, nullptr, &view);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create a 3D texture view: VkResult %", static_cast<int32>(result));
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
			formatFatalError("Cannot create a 3D texture sampler: VkResult %", static_cast<int32>(result));
		}
		TextureUploadData initialize_layout{image, VK_NULL_HANDLE, VkOffset3D{0, 0, 0}, VkExtent3D{width, height, depth}, false};
		getVulkanContext().executeImmediateCommands(recordTextureUpload, &initialize_layout);
	}

	void Texture3D::upload(const void* pixels, size_t byte_count)
	{
		if(image == VK_NULL_HANDLE || pixels == nullptr || byte_count == 0)
		{
			formatFatalError("Texture3D::upload requires initialized image and non-empty data");
		}
		uploadRegion(0, 0, 0, width, height, depth, pixels, byte_count);
	}

	void Texture3D::uploadRegion(uint32 x, uint32 y, uint32 z, uint32 region_width, uint32 region_height,
		uint32 region_depth, const void* pixels, size_t byte_count)
	{
		if(image == VK_NULL_HANDLE || pixels == nullptr || region_width == 0 || region_height == 0 || region_depth == 0
			|| x + region_width > width || y + region_height > height || z + region_depth > depth)
		{
			formatFatalError("Texture3D::uploadRegion received invalid image data or range");
		}
		VkBuffer staging_buffer = VK_NULL_HANDLE;
		VkDeviceMemory staging_memory = VK_NULL_HANDLE;
		createBuffer(getVulkanContext().getPhysicalDevice(), device, byte_count, staging_buffer, staging_memory);
		void* mapped_data = nullptr;
		VkResult result = vkMapMemory(device, staging_memory, 0, byte_count, 0, &mapped_data);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot map 3D texture staging memory: VkResult %", static_cast<int32>(result));
		}
		memcpy(mapped_data, pixels, byte_count);
		vkUnmapMemory(device, staging_memory);
		TextureUploadData upload_data{image, staging_buffer, VkOffset3D{static_cast<int32>(x), static_cast<int32>(y),
			static_cast<int32>(z)}, VkExtent3D{region_width, region_height, region_depth}, true};
		getVulkanContext().executeImmediateCommands(recordTextureUpload, &upload_data);
		vkDestroyBuffer(device, staging_buffer, nullptr);
		vkFreeMemory(device, staging_memory, nullptr);
	}

	void Texture3D::releaseFrameUploads(uint32 frame_index)
	{
		if(frame_index >= 2)
		{
			formatFatalError("Texture3D received invalid frame index %", frame_index);
		}
		for(const UploadAllocation& allocation : frame_uploads[frame_index])
		{
			if(allocation.buffer != VK_NULL_HANDLE)
			{
				vkDestroyBuffer(device, allocation.buffer, nullptr);
			}
			if(allocation.memory != VK_NULL_HANDLE)
			{
				vkFreeMemory(device, allocation.memory, nullptr);
			}
		}
		frame_uploads[frame_index].clear();
	}

	void Texture3D::recordUploadRegion(VkCommandBuffer command_buffer, uint32 frame_index, uint32 x, uint32 y,
		uint32 z, uint32 region_width, uint32 region_height, uint32 region_depth,
		const void* pixels, size_t byte_count)
	{
		if(frame_index >= 2 || image == VK_NULL_HANDLE || pixels == nullptr || region_width == 0
			|| region_height == 0 || region_depth == 0 || x + region_width > width
			|| y + region_height > height || z + region_depth > depth || byte_count == 0)
		{
			formatFatalError("Texture3D::recordUploadRegion received invalid image data, range, or frame index");
		}
		VkBuffer staging_buffer = VK_NULL_HANDLE;
		VkDeviceMemory staging_memory = VK_NULL_HANDLE;
		createBuffer(getVulkanContext().getPhysicalDevice(), device, byte_count, staging_buffer, staging_memory);
		void* mapped_data = nullptr;
		VkResult result = vkMapMemory(device, staging_memory, 0, byte_count, 0, &mapped_data);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot map frame 3D texture staging memory: VkResult %", static_cast<int32>(result));
		}
		memcpy(mapped_data, pixels, byte_count);
		vkUnmapMemory(device, staging_memory);
		frame_uploads[frame_index].push(UploadAllocation{staging_buffer, staging_memory});
		TextureUploadData upload_data{image, staging_buffer, VkOffset3D{static_cast<int32>(x),
			static_cast<int32>(y), static_cast<int32>(z)}, VkExtent3D{region_width, region_height, region_depth}, true};
		recordTextureUpload(command_buffer, &upload_data);
	}

	void Texture3D::shutdown()
	{
		if(device != VK_NULL_HANDLE)
		{
			for(uint32 frame_index = 0; frame_index < 2; ++frame_index)
			{
				releaseFrameUploads(frame_index);
			}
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
		width = height = depth = 0;
		format = VK_FORMAT_UNDEFINED;
	}

	VkImageView Texture3D::getView() const { return view; }
	VkSampler Texture3D::getSampler() const { return sampler; }
	uint32 Texture3D::getWidth() const { return width; }
	uint32 Texture3D::getHeight() const { return height; }
	uint32 Texture3D::getDepth() const { return depth; }
	VkFormat Texture3D::getFormat() const { return format; }
}

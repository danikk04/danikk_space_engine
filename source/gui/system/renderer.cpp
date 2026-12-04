#include <algorithm>
#include <cstddef>
#include <cstring>

#include <danikk_space_engine/assets/data_loader.h>
#include <danikk_space_engine/assets/stb.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/vulkan_context.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/gui/system/gui.h>
#include <danikk_space_engine/gui/system/renderer.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint32 frames_in_flight = 2;
		constexpr uint32 glyph_width = 47;
		constexpr uint32 glyph_height = 52;
		constexpr uint32 glyph_cell_width = 48;
		constexpr uint32 glyph_columns = 16;
		constexpr uint32 glyph_rows = 10;
		constexpr uint32 atlas_width = glyph_columns * glyph_cell_width;
		constexpr uint32 atlas_height = glyph_rows * glyph_height;
		constexpr uint32 latin_first_codepoint = 32;
		constexpr uint32 latin_glyph_count = 95;
		constexpr uint32 cyrillic_first_codepoint = 1040;
		constexpr uint32 cyrillic_glyph_count = 64;

		struct AtlasUploadData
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
			formatFatalError("Cannot find a compatible Vulkan memory type for GUI rendering");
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
				formatFatalError("Cannot create GUI Vulkan buffer: VkResult %", static_cast<int32>(result));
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
				formatFatalError("Cannot allocate GUI Vulkan buffer memory: VkResult %", static_cast<int32>(result));
			}
			result = vkBindBufferMemory(device, buffer, memory, 0);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot bind GUI Vulkan buffer memory: VkResult %", static_cast<int32>(result));
			}
		}

		void loadFontPage(const char* page_name, uint32 first_slot, uint32 glyph_count, DynamicArray<uint8>& atlas_pixels)
		{
			DataLoader& data_loader = getDataLoader();
			String& asset_path = data_loader.getPath();
			asset_path.clear();
			asset_path << "fonts/archive/" << page_name << ".png";
			if(!data_loader.loadData())
			{
				formatFatalError("Cannot load GUI font page %", asset_path);
			}
			MemoryBuffer& image_buffer = data_loader.getDataBuffer();
			int image_width = 0;
			int image_height = 0;
			int image_channels = 0;
			uint8* image_pixels = stb::load_from_memory(reinterpret_cast<const uint8*>(image_buffer.data()),
				static_cast<int>(image_buffer.size()), &image_width, &image_height, &image_channels, 1);
			if(image_pixels == nullptr || image_width <= 0 || image_height <= 0
				|| image_width % static_cast<int>(glyph_width) != 0 || image_height % static_cast<int>(glyph_height) != 0
				|| static_cast<uint64>(image_width / glyph_width) * (image_height / glyph_height) < glyph_count)
			{
				stb::image_free(image_pixels);
				formatFatalError("Invalid GUI font glyph grid in page %", page_name);
			}
			const uint32 source_columns = static_cast<uint32>(image_width) / glyph_width;
			for(uint32 glyph_index = 0; glyph_index < glyph_count; ++glyph_index)
			{
				const uint32 source_x = (glyph_index % source_columns) * glyph_width;
				const uint32 source_y = (glyph_index / source_columns) * glyph_height;
				const uint32 slot = first_slot + glyph_index;
				const uint32 destination_x = (slot % glyph_columns) * glyph_cell_width;
				const uint32 destination_y = (slot / glyph_columns) * glyph_height;
				for(uint32 row = 0; row < glyph_height; ++row)
				{
					const uint8* source_row = image_pixels + (source_y + row) * image_width + source_x;
					uint8* destination_row = atlas_pixels.data() + (destination_y + row) * atlas_width + destination_x;
					memcpy(destination_row, source_row, glyph_width);
				}
			}
			stb::image_free(image_pixels);
		}

		void recordAtlasUpload(VkCommandBuffer command_buffer, void* user_data)
		{
			const AtlasUploadData& upload = *static_cast<const AtlasUploadData*>(user_data);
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

		uint32 glyphSlot(uint32 codepoint)
		{
			if(codepoint >= latin_first_codepoint && codepoint < latin_first_codepoint + latin_glyph_count)
			{
				return codepoint - latin_first_codepoint;
			}
			if(codepoint >= cyrillic_first_codepoint && codepoint < cyrillic_first_codepoint + cyrillic_glyph_count)
			{
				return latin_glyph_count + codepoint - cyrillic_first_codepoint;
			}
			return UINT32_MAX;
		}

		uint32 decodeUtf8(const char*& current, const char* end)
		{
			const uint8 first = static_cast<uint8>(*current++);
			if(first < 0x80)
			{
				return first;
			}
			uint32 value = 0;
			uint32 continuation_count = 0;
			if((first & 0xE0) == 0xC0)
			{
				value = first & 0x1F;
				continuation_count = 1;
			}
			else if((first & 0xF0) == 0xE0)
			{
				value = first & 0x0F;
				continuation_count = 2;
			}
			else if((first & 0xF8) == 0xF0)
			{
				value = first & 0x07;
				continuation_count = 3;
			}
			else
			{
				return '?';
			}
			if(static_cast<size_t>(end - current) < continuation_count)
			{
				current = end;
				return '?';
			}
			for(uint32 index = 0; index < continuation_count; ++index)
			{
				const uint8 next = static_cast<uint8>(*current);
				if((next & 0xC0) != 0x80)
				{
					return '?';
				}
				value = (value << 6) | (next & 0x3F);
				++current;
			}
			return value;
		}

		vec3 toClipPosition(const vec2& position_px, const ivec2& window_size, const VkExtent2D& extent)
		{
			const float framebuffer_x = position_px.x * extent.width / glm::max(1, window_size.x);
			const float framebuffer_y = position_px.y * extent.height / glm::max(1, window_size.y);
			return vec3(2.0f * framebuffer_x / extent.width - 1.0f,
				2.0f * framebuffer_y / extent.height - 1.0f, 0.0f);
		}
	}

	GUIRenderer::GUIRenderer() : font_atlas_image(VK_NULL_HANDLE), font_atlas_memory(VK_NULL_HANDLE),
		font_atlas_view(VK_NULL_HANDLE), font_atlas_sampler(VK_NULL_HANDLE), descriptor_set_layout(VK_NULL_HANDLE),
		descriptor_pool(VK_NULL_HANDLE), descriptor_set(VK_NULL_HANDLE)
	{
	}

	GUIRenderer& getGUIRenderer()
	{
		static GUIRenderer renderer;
		return renderer;
	}

	void GUIRenderer::init()
	{
		if(graphics_pipeline.isInitialized())
		{
			formatFatalError("GUIRenderer is already initialized");
		}
		vertex_shader.init("shaders/gui.vert.spv");
		fragment_shader.init("shaders/gui.frag.spv");
		createFontAtlas();
		createDescriptorSet();
		frame_vertex_buffers.clear();
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			frame_vertex_buffers.push(FrameVertexBuffer{});
		}
		initializePipeline();
	}

	void GUIRenderer::shutdown()
	{
		graphics_pipeline.shutdown();
		vertex_shader.shutdown();
		fragment_shader.shutdown();
		VkDevice device = getVulkanContext().getDevice();
		for(FrameVertexBuffer& frame_buffer : frame_vertex_buffers)
		{
			if(frame_buffer.buffer != VK_NULL_HANDLE)
			{
				vkDestroyBuffer(device, frame_buffer.buffer, nullptr);
			}
			if(frame_buffer.memory != VK_NULL_HANDLE)
			{
				vkFreeMemory(device, frame_buffer.memory, nullptr);
			}
			frame_buffer = {};
		}
		frame_vertex_buffers.clear();
		vertices.clear();
		if(descriptor_pool != VK_NULL_HANDLE)
		{
			vkDestroyDescriptorPool(device, descriptor_pool, nullptr);
			descriptor_pool = VK_NULL_HANDLE;
			descriptor_set = VK_NULL_HANDLE;
		}
		if(descriptor_set_layout != VK_NULL_HANDLE)
		{
			vkDestroyDescriptorSetLayout(device, descriptor_set_layout, nullptr);
			descriptor_set_layout = VK_NULL_HANDLE;
		}
		if(font_atlas_sampler != VK_NULL_HANDLE)
		{
			vkDestroySampler(device, font_atlas_sampler, nullptr);
			font_atlas_sampler = VK_NULL_HANDLE;
		}
		if(font_atlas_view != VK_NULL_HANDLE)
		{
			vkDestroyImageView(device, font_atlas_view, nullptr);
			font_atlas_view = VK_NULL_HANDLE;
		}
		if(font_atlas_image != VK_NULL_HANDLE)
		{
			vkDestroyImage(device, font_atlas_image, nullptr);
			font_atlas_image = VK_NULL_HANDLE;
		}
		if(font_atlas_memory != VK_NULL_HANDLE)
		{
			vkFreeMemory(device, font_atlas_memory, nullptr);
			font_atlas_memory = VK_NULL_HANDLE;
		}
	}

	void GUIRenderer::rebuildPipeline()
	{
		initializePipeline();
	}

	void GUIRenderer::releasePipeline()
	{
		graphics_pipeline.shutdown();
	}

	void GUIRenderer::createFontAtlas()
	{
		DynamicArray<uint8> atlas_pixels;
		atlas_pixels.resize(static_cast<size_t>(atlas_width) * atlas_height);
		memset(atlas_pixels.data(), 0, atlas_pixels.size());
		loadFontPage("latin", 0, latin_glyph_count, atlas_pixels);
		loadFontPage("cirillic", latin_glyph_count, cyrillic_glyph_count, atlas_pixels);

		VkPhysicalDevice physical_device = getVulkanContext().getPhysicalDevice();
		VkDevice device = getVulkanContext().getDevice();
		const VkDeviceSize atlas_byte_size = atlas_pixels.size();
		VkBuffer staging_buffer = VK_NULL_HANDLE;
		VkDeviceMemory staging_memory = VK_NULL_HANDLE;
		createBuffer(physical_device, device, atlas_byte_size, VK_BUFFER_USAGE_TRANSFER_SRC_BIT,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT, staging_buffer, staging_memory);
		void* mapped_data = nullptr;
		VkResult result = vkMapMemory(device, staging_memory, 0, atlas_byte_size, 0, &mapped_data);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot map GUI font staging memory: VkResult %", static_cast<int32>(result));
		}
		memcpy(mapped_data, atlas_pixels.data(), atlas_pixels.size());
		vkUnmapMemory(device, staging_memory);

		VkImageCreateInfo image_info{};
		image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		image_info.imageType = VK_IMAGE_TYPE_2D;
		image_info.format = VK_FORMAT_R8_UNORM;
		image_info.extent = {atlas_width, atlas_height, 1};
		image_info.mipLevels = 1;
		image_info.arrayLayers = 1;
		image_info.samples = VK_SAMPLE_COUNT_1_BIT;
		image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
		image_info.usage = VK_IMAGE_USAGE_TRANSFER_DST_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		result = vkCreateImage(device, &image_info, nullptr, &font_atlas_image);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create GUI font atlas image: VkResult %", static_cast<int32>(result));
		}
		VkMemoryRequirements image_requirements{};
		vkGetImageMemoryRequirements(device, font_atlas_image, &image_requirements);
		VkMemoryAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		allocation_info.allocationSize = image_requirements.size;
		allocation_info.memoryTypeIndex = findMemoryType(physical_device, image_requirements.memoryTypeBits,
			VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		result = vkAllocateMemory(device, &allocation_info, nullptr, &font_atlas_memory);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot allocate GUI font atlas memory: VkResult %", static_cast<int32>(result));
		}
		result = vkBindImageMemory(device, font_atlas_image, font_atlas_memory, 0);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot bind GUI font atlas memory: VkResult %", static_cast<int32>(result));
		}

		VkImageViewCreateInfo view_info{};
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.image = font_atlas_image;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = VK_FORMAT_R8_UNORM;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.baseMipLevel = 0;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.baseArrayLayer = 0;
		view_info.subresourceRange.layerCount = 1;
		result = vkCreateImageView(device, &view_info, nullptr, &font_atlas_view);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create GUI font atlas view: VkResult %", static_cast<int32>(result));
		}

		VkSamplerCreateInfo sampler_info{};
		sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
		sampler_info.magFilter = VK_FILTER_NEAREST;
		sampler_info.minFilter = VK_FILTER_NEAREST;
		sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler_info.maxAnisotropy = 1.0f;
		sampler_info.maxLod = 0.0f;
		result = vkCreateSampler(device, &sampler_info, nullptr, &font_atlas_sampler);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create GUI font sampler: VkResult %", static_cast<int32>(result));
		}

		AtlasUploadData upload_data{font_atlas_image, staging_buffer, VkExtent2D{atlas_width, atlas_height}};
		getVulkanContext().executeImmediateCommands(recordAtlasUpload, &upload_data);
		vkDestroyBuffer(device, staging_buffer, nullptr);
		vkFreeMemory(device, staging_memory, nullptr);
	}

	void GUIRenderer::createDescriptorSet()
	{
		VkDevice device = getVulkanContext().getDevice();
		VkDescriptorSetLayoutBinding texture_binding{};
		texture_binding.binding = 0;
		texture_binding.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		texture_binding.descriptorCount = 1;
		texture_binding.stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		VkDescriptorSetLayoutCreateInfo layout_info{};
		layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
		layout_info.bindingCount = 1;
		layout_info.pBindings = &texture_binding;
		VkResult result = vkCreateDescriptorSetLayout(device, &layout_info, nullptr, &descriptor_set_layout);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create GUI descriptor set layout: VkResult %", static_cast<int>(result));
		}

		VkDescriptorPoolSize pool_size{};
		pool_size.type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		pool_size.descriptorCount = 1;
		VkDescriptorPoolCreateInfo pool_info{};
		pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
		pool_info.maxSets = 1;
		pool_info.poolSizeCount = 1;
		pool_info.pPoolSizes = &pool_size;
		result = vkCreateDescriptorPool(device, &pool_info, nullptr, &descriptor_pool);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create GUI descriptor pool: VkResult %", static_cast<int32>(result));
		}

		VkDescriptorSetAllocateInfo set_info{};
		set_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
		set_info.descriptorPool = descriptor_pool;
		set_info.descriptorSetCount = 1;
		set_info.pSetLayouts = &descriptor_set_layout;
		result = vkAllocateDescriptorSets(device, &set_info, &descriptor_set);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot allocate GUI descriptor set: VkResult %", static_cast<int32>(result));
		}
		VkDescriptorImageInfo image_info{};
		image_info.sampler = font_atlas_sampler;
		image_info.imageView = font_atlas_view;
		image_info.imageLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		VkWriteDescriptorSet write{};
		write.sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		write.dstSet = descriptor_set;
		write.dstBinding = 0;
		write.descriptorCount = 1;
		write.descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		write.pImageInfo = &image_info;
		vkUpdateDescriptorSets(device, 1, &write, 0, nullptr);
	}

	void GUIRenderer::initializePipeline()
	{
		VkVertexInputBindingDescription vertex_binding{};
		vertex_binding.binding = 0;
		vertex_binding.stride = sizeof(GUIRenderVertex);
		vertex_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
		VkVertexInputAttributeDescription vertex_attributes[3]{};
		vertex_attributes[0].location = 0;
		vertex_attributes[0].binding = 0;
		vertex_attributes[0].format = VK_FORMAT_R32G32B32_SFLOAT;
		vertex_attributes[0].offset = offsetof(GUIRenderVertex, position);
		vertex_attributes[1].location = 1;
		vertex_attributes[1].binding = 0;
		vertex_attributes[1].format = VK_FORMAT_R32G32_SFLOAT;
		vertex_attributes[1].offset = offsetof(GUIRenderVertex, uv);
		vertex_attributes[2].location = 2;
		vertex_attributes[2].binding = 0;
		vertex_attributes[2].format = VK_FORMAT_R32G32B32A32_SFLOAT;
		vertex_attributes[2].offset = offsetof(GUIRenderVertex, color);
		graphics_pipeline.init(vertex_shader, fragment_shader, vertex_binding, vertex_attributes, 3,
			&descriptor_set_layout, 1, true);
	}

	void GUIRenderer::ensureFrameVertexBuffer(uint32 frame_index, VkDeviceSize required_size)
	{
		FrameVertexBuffer& frame_buffer = frame_vertex_buffers[frame_index];
		if(frame_buffer.capacity >= required_size)
		{
			return;
		}
		VkDeviceSize new_capacity = frame_buffer.capacity == 0 ? 65536 : frame_buffer.capacity * 2;
		while(new_capacity < required_size)
		{
			new_capacity *= 2;
		}
		VkDevice device = getVulkanContext().getDevice();
		if(frame_buffer.buffer != VK_NULL_HANDLE)
		{
			vkDestroyBuffer(device, frame_buffer.buffer, nullptr);
			vkFreeMemory(device, frame_buffer.memory, nullptr);
		}
		createBuffer(getVulkanContext().getPhysicalDevice(), device, new_capacity, VK_BUFFER_USAGE_VERTEX_BUFFER_BIT,
			VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT,
			frame_buffer.buffer, frame_buffer.memory);
		frame_buffer.capacity = new_capacity;
	}

	void GUIRenderer::appendQuad(const vec2& position_px, const vec2& size_px, const vec4& uv_rect, const vec4& color,
		const VkExtent2D& extent)
	{
		if(size_px.x <= 0.0f || size_px.y <= 0.0f || extent.width == 0 || extent.height == 0)
		{
			return;
		}
		const ivec2 window_size = getWindow().getWindowSize();
		const vec3 top_left = toClipPosition(position_px, window_size, extent);
		const vec3 top_right = toClipPosition(position_px + vec2(size_px.x, 0.0f), window_size, extent);
		const vec3 bottom_right = toClipPosition(position_px + size_px, window_size, extent);
		const vec3 bottom_left = toClipPosition(position_px + vec2(0.0f, size_px.y), window_size, extent);
		const vec2 uv_top_left(uv_rect.x, uv_rect.y);
		const vec2 uv_top_right(uv_rect.z, uv_rect.y);
		const vec2 uv_bottom_right(uv_rect.z, uv_rect.w);
		const vec2 uv_bottom_left(uv_rect.x, uv_rect.w);
		vertices.push(GUIRenderVertex{top_left, uv_top_left, color});
		vertices.push(GUIRenderVertex{top_right, uv_top_right, color});
		vertices.push(GUIRenderVertex{bottom_right, uv_bottom_right, color});
		vertices.push(GUIRenderVertex{top_left, uv_top_left, color});
		vertices.push(GUIRenderVertex{bottom_right, uv_bottom_right, color});
		vertices.push(GUIRenderVertex{bottom_left, uv_bottom_left, color});
	}

	void GUIRenderer::appendRectangle(const GUIRectangleData& rectangle, const vec2& position_px, const vec2& size_px)
	{
		const ivec2 window_size = getWindow().getFramebufferSize();
		const VkExtent2D extent{static_cast<uint32>(window_size.x), static_cast<uint32>(window_size.y)};
		const vec4 solid_uv(-1.0f);
		if(rectangle.draw_style != nullptr)
		{
			appendQuad(position_px, size_px, solid_uv, rectangle.draw_style->color, extent);
		}
		if(rectangle.border_draw_style != nullptr && size_px.x > 0.0f && size_px.y > 0.0f)
		{
			const BorderDrawStyle& border = *rectangle.border_draw_style;
			const vec2 width = glm::min(border.width_px, size_px * 0.5f);
			const float inner_height = glm::max(0.0f, size_px.y - 2.0f * width.y);
			appendQuad(position_px, vec2(size_px.x, width.y), solid_uv, border.color, extent);
			appendQuad(position_px + vec2(0.0f, size_px.y - width.y), vec2(size_px.x, width.y), solid_uv, border.color, extent);
			appendQuad(position_px + vec2(0.0f, width.y), vec2(width.x, inner_height), solid_uv, border.color, extent);
			appendQuad(position_px + vec2(size_px.x - width.x, width.y), vec2(width.x, inner_height), solid_uv, border.color, extent);
		}
	}

	void GUIRenderer::appendTextInternal(const String& text, const vec2& position_px, const vec2& size_px,
		const TextStyle& style, const VkExtent2D& extent)
	{
		if(text.empty() || style.max_char_count == 0 || style.char_width_px <= 0.0f || style.char_height_px <= 0.0f)
		{
			return;
		}
		Array<uint32, 2048> characters;
		const char* current = text.data();
		const char* end = current + text.size();
		const size_t maximum_count = glm::min(characters.capacity(), static_cast<size_t>(style.max_char_count));
		while(current < end && characters.size() < maximum_count)
		{
			characters.push(decodeUtf8(current, end));
		}
		const vec2 glyph_size(style.char_width_px, style.char_height_px);
		const float advance = glyph_size.x + style.char_spacing_px;
		float line_width = 0.0f;
		if(style.anchor == TextAnchor::center)
		{
			uint32 line_character_count = 0;
			for(uint32 character : characters)
			{
				if(character == '\n')
				{
					break;
				}
				++line_character_count;
			}
			if(line_character_count > 0)
			{
				line_width = glyph_size.x + (line_character_count - 1) * advance;
			}
		}
		vec2 line_origin = position_px;
		if(style.anchor == TextAnchor::center)
		{
			line_origin += glm::max(vec2(0.0f), (size_px - vec2(line_width, glyph_size.y)) * 0.5f);
		}
		vec2 pen = line_origin;
		for(uint32 character : characters)
		{
			if(character == '\n' && style.anchor == TextAnchor::multiline)
			{
				pen.x = line_origin.x;
				pen.y += glyph_size.y;
				continue;
			}
			const uint32 slot = glyphSlot(character);
			if(character != ' ' && slot != UINT32_MAX)
			{
				const uint32 column = slot % glyph_columns;
				const uint32 row = slot / glyph_columns;
				const float u0 = (column * glyph_cell_width + 0.5f) / atlas_width;
				const float v0 = (row * glyph_height + 0.5f) / atlas_height;
				const float u1 = (column * glyph_cell_width + glyph_width - 0.5f) / atlas_width;
				const float v1 = (row * glyph_height + glyph_height - 0.5f) / atlas_height;
				appendQuad(pen, glyph_size, vec4(u0, v0, u1, v1), style.color, extent);
			}
			pen.x += advance;
		}
	}

	void GUIRenderer::appendText(const String& text, const vec2& position_px, const vec2& size_px, const TextStyle& style)
	{
		const ivec2 window_size = getWindow().getFramebufferSize();
		const VkExtent2D extent{static_cast<uint32>(window_size.x), static_cast<uint32>(window_size.y)};
		appendTextInternal(text, position_px, size_px, style, extent);
	}

	void GUIRenderer::collectElement(GUIElementId id, const VkExtent2D& extent)
	{
		GUISystem& gui_system = getGUISystem();
		GUIElementData& element = gui_system.getElement(id);
		if(!element.flags.get(GUIElementFlags::visible))
		{
			return;
		}
		if(element.type == GUIElementType::rectangle)
		{
			appendRectangle(gui_system.getRectangle(id), element.screen_pos_px, element.size_px);
		}
		else if(element.type == GUIElementType::text)
		{
			GUITextData& text_data = gui_system.getText(id);
			if(element.text_writer != nullptr)
			{
				text_data.text.clear();
				element.text_writer(element.text_source, text_data.text);
			}
			if(text_data.style != nullptr)
			{
				appendTextInternal(text_data.text, element.screen_pos_px, element.size_px, *text_data.style, extent);
			}
		}
		else if(element.type == GUIElementType::grid)
		{
			GUIGridData& grid = gui_system.getGrid(id);
			if(grid.draw_cell != nullptr && grid.column_count > 0)
			{
				const float step_x = grid.cell_size_px.x + grid.cell_gap_px.x;
				const float step_y = grid.cell_size_px.y + grid.cell_gap_px.y;
				for(uint32 index = 0; index < grid.item_count; ++index)
				{
					const uint32 column = index % grid.column_count;
					const uint32 row = index / grid.column_count;
					const vec2 position = element.screen_pos_px + vec2(column * step_x,
						element.size_px.y - grid.cell_size_px.y - row * step_y);
					grid.draw_cell(index, position, grid.cell_size_px);
				}
			}
		}
		for(GUIElementId child_id : element.child_ids)
		{
			collectElement(child_id, extent);
		}
	}

	void GUIRenderer::render(VkCommandBuffer command_buffer, const VkExtent2D& extent)
	{
		vertices.clear();
		if(extent.width == 0 || extent.height == 0 || !graphics_pipeline.isInitialized())
		{
			return;
		}
		GUIElementData& root = getGUISystem().getElement(gui_root_id);
		for(GUIElementId child_id : root.child_ids)
		{
			collectElement(child_id, extent);
		}
		if(vertices.empty())
		{
			return;
		}
		const uint32 frame_index = getVulkanContext().getCurrentFrameIndex();
		const VkDeviceSize vertex_data_size = sizeof(GUIRenderVertex) * vertices.size();
		ensureFrameVertexBuffer(frame_index, vertex_data_size);
		FrameVertexBuffer& frame_buffer = frame_vertex_buffers[frame_index];
		VkDevice device = getVulkanContext().getDevice();
		void* mapped_data = nullptr;
		VkResult result = vkMapMemory(device, frame_buffer.memory, 0, vertex_data_size, 0, &mapped_data);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot map GUI vertex buffer: VkResult %", static_cast<int32>(result));
		}
		memcpy(mapped_data, vertices.data(), static_cast<size_t>(vertex_data_size));
		vkUnmapMemory(device, frame_buffer.memory);

		VkViewport viewport{};
		viewport.x = 0.0f;
		viewport.y = 0.0f;
		viewport.width = static_cast<float>(extent.width);
		viewport.height = static_cast<float>(extent.height);
		viewport.minDepth = 0.0f;
		viewport.maxDepth = 1.0f;
		vkCmdSetViewport(command_buffer, 0, 1, &viewport);
		VkRect2D scissor{};
		scissor.offset = {0, 0};
		scissor.extent = extent;
		vkCmdSetScissor(command_buffer, 0, 1, &scissor);
		graphics_pipeline.bind(command_buffer, descriptor_set);
		const VkDeviceSize offset = 0;
		vkCmdBindVertexBuffers(command_buffer, 0, 1, &frame_buffer.buffer, &offset);
		vkCmdDraw(command_buffer, static_cast<uint32>(vertices.size()), 1, 0, 0);
	}
}

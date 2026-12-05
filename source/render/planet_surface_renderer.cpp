#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>
#include <limits>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/vulkan_context.h>
#include <danikk_space_engine/render/planet_surface_renderer.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/material/system.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine::render
{
	namespace
	{
		constexpr uint32 samples_per_lod = 48;
		constexpr double base_voxel_step = 1.0;
		constexpr double lod_window_half_extent = 23.5;
		constexpr uint32 material_texture_count = default_materials::count;
		constexpr uint32 uniform_binding = 3;
		constexpr uint32 upscale_texture_binding = uniform_binding + 1;
		constexpr uint32 descriptor_binding_count = upscale_texture_binding + 1;
		constexpr uint32 sampled_image_binding_count = uniform_binding + 1;
		constexpr uint32 framebuffer_scale = 4;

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
			formatFatalError("Cannot find a compatible Vulkan memory type for planet rendering");
			return 0;
		}

		void createBuffer(VkDevice device, VkPhysicalDevice physical_device, VkDeviceSize size,
			VkBufferUsageFlags usage, VkBuffer& buffer, VkDeviceMemory& memory)
		{
			VkBufferCreateInfo buffer_info{};
			buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
			buffer_info.size = size;
			buffer_info.usage = usage;
			buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
			VkResult result = vkCreateBuffer(device, &buffer_info, nullptr, &buffer);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot create a planet render buffer: VkResult %", static_cast<int32>(result));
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
				formatFatalError("Cannot allocate a planet render buffer: VkResult %", static_cast<int32>(result));
			}
			result = vkBindBufferMemory(device, buffer, memory, 0);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot bind a planet render buffer: VkResult %", static_cast<int32>(result));
			}
		}
	}

	PlanetSurfaceRenderer& getPlanetSurfaceRenderer()
	{
		static PlanetSurfaceRenderer renderer;
		return renderer;
	}

	void PlanetSurfaceRenderer::init()
	{
		if(graphics_pipeline.isInitialized())
		{
			formatFatalError("PlanetSurfaceRenderer is already initialized");
		}
		density_texture.init(samples_per_lod * 2, samples_per_lod * 2, samples_per_lod * 2, VK_FORMAT_R32_SFLOAT, VK_FILTER_LINEAR);
		material_texture.init(samples_per_lod * 2, samples_per_lod * 2, samples_per_lod * 2, VK_FORMAT_R8_UINT, VK_FILTER_NEAREST);
		gradient_texture.init(samples_per_lod * 2, samples_per_lod * 2, samples_per_lod * 2,
			VK_FORMAT_R32G32B32A32_SFLOAT, VK_FILTER_LINEAR);
		vertex_shader.init("shaders/planet_surface.vert.spv");
		fragment_shader.init("shaders/planet_surface.frag.spv");
		upscale_fragment_shader.init("shaders/planet_upscale.frag.spv");
		createLowResolutionRenderPass();
		createDescriptors();
		createUniformBuffers();
		initializePipeline();
	}

	void PlanetSurfaceRenderer::shutdown()
	{
		graphics_pipeline.shutdown();
		upscale_pipeline.shutdown();
		vertex_shader.shutdown();
		fragment_shader.shutdown();
		upscale_fragment_shader.shutdown();
		VkDevice device = getVulkanContext().getDevice();
		destroyLowResolutionTarget();
		if(low_resolution_target.render_pass != VK_NULL_HANDLE)
		{
			vkDestroyRenderPass(device, low_resolution_target.render_pass, nullptr);
			low_resolution_target.render_pass = VK_NULL_HANDLE;
		}
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			if(uniform_buffers[index] != VK_NULL_HANDLE)
			{
				vkDestroyBuffer(device, uniform_buffers[index], nullptr);
			}
			if(uniform_memories[index] != VK_NULL_HANDLE)
			{
				vkFreeMemory(device, uniform_memories[index], nullptr);
			}
			uniform_buffers[index] = VK_NULL_HANDLE;
			uniform_memories[index] = VK_NULL_HANDLE;
			descriptor_sets[index] = VK_NULL_HANDLE;
		}
		if(descriptor_pool != VK_NULL_HANDLE)
		{
			vkDestroyDescriptorPool(device, descriptor_pool, nullptr);
		}
		if(descriptor_set_layout != VK_NULL_HANDLE)
		{
			vkDestroyDescriptorSetLayout(device, descriptor_set_layout, nullptr);
		}
		descriptor_pool = VK_NULL_HANDLE;
		descriptor_set_layout = VK_NULL_HANDLE;
		density_texture.shutdown();
		material_texture.shutdown();
		gradient_texture.shutdown();
	}
	void PlanetSurfaceRenderer::createDescriptors()
	{
		VkDevice device = getVulkanContext().getDevice();
		if(!getMaterialSystem().isLoaded() || getMaterialSystem().getMaterialCount() != material_texture_count)
		{
			formatFatalError("PlanetRenderSystem requires a loaded material catalog");
		}
		VkDescriptorSetLayoutBinding bindings[descriptor_binding_count]{};
		for(uint32 index = 0; index < uniform_binding; ++index)
		{
			bindings[index].binding = index;
			bindings[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			bindings[index].descriptorCount = 1;
			bindings[index].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		}
		bindings[uniform_binding].binding = uniform_binding;
		bindings[uniform_binding].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		bindings[uniform_binding].descriptorCount = 1;
		bindings[uniform_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		bindings[upscale_texture_binding].binding = upscale_texture_binding;
		bindings[upscale_texture_binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		bindings[upscale_texture_binding].descriptorCount = 1;
		bindings[upscale_texture_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		VkDescriptorSetLayoutCreateInfo layout_info{};
		layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
		layout_info.bindingCount = descriptor_binding_count;
		layout_info.pBindings = bindings;
		VkResult result = vkCreateDescriptorSetLayout(device, &layout_info, nullptr, &descriptor_set_layout);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create planet descriptor set layout: VkResult %", static_cast<int32>(result));
		}
		VkDescriptorPoolSize pool_sizes[2]{};
		pool_sizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		pool_sizes[0].descriptorCount = frames_in_flight * sampled_image_binding_count;
		pool_sizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		pool_sizes[1].descriptorCount = frames_in_flight;
		VkDescriptorPoolCreateInfo pool_info{};
		pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
		pool_info.maxSets = frames_in_flight;
		pool_info.poolSizeCount = 2;
		pool_info.pPoolSizes = pool_sizes;
		result = vkCreateDescriptorPool(device, &pool_info, nullptr, &descriptor_pool);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create planet descriptor pool: VkResult %", static_cast<int32>(result));
		}
		VkDescriptorSetLayout layouts[frames_in_flight] = {descriptor_set_layout, descriptor_set_layout};
		VkDescriptorSetAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
		allocation_info.descriptorPool = descriptor_pool;
		allocation_info.descriptorSetCount = frames_in_flight;
		allocation_info.pSetLayouts = layouts;
		result = vkAllocateDescriptorSets(device, &allocation_info, descriptor_sets);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot allocate planet descriptor sets: VkResult %", static_cast<int32>(result));
		}
	}

	void PlanetSurfaceRenderer::createUniformBuffers()
	{
		VkDevice device = getVulkanContext().getDevice();
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			createBuffer(device, getVulkanContext().getPhysicalDevice(), sizeof(PlanetRenderUniforms),
				VK_BUFFER_USAGE_UNIFORM_BUFFER_BIT, uniform_buffers[index], uniform_memories[index]);
		}
	}

	void PlanetSurfaceRenderer::createLowResolutionRenderPass()
	{
		VkAttachmentDescription color_attachment{};
		color_attachment.format = VK_FORMAT_R8G8B8A8_UNORM;
		color_attachment.samples = VK_SAMPLE_COUNT_1_BIT;
		color_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
		color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		color_attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
		color_attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
		color_attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		color_attachment.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;
		VkAttachmentReference color_reference{};
		color_reference.attachment = 0;
		color_reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		VkSubpassDescription subpass{};
		subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
		subpass.colorAttachmentCount = 1;
		subpass.pColorAttachments = &color_reference;
		VkSubpassDependency dependencies[2]{};
		dependencies[0].srcSubpass = VK_SUBPASS_EXTERNAL;
		dependencies[0].dstSubpass = 0;
		dependencies[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
		dependencies[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		dependencies[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
		dependencies[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
		dependencies[1].srcSubpass = 0;
		dependencies[1].dstSubpass = VK_SUBPASS_EXTERNAL;
		dependencies[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		dependencies[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
		dependencies[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
		dependencies[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;
		VkRenderPassCreateInfo render_pass_info{};
		render_pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
		render_pass_info.attachmentCount = 1;
		render_pass_info.pAttachments = &color_attachment;
		render_pass_info.subpassCount = 1;
		render_pass_info.pSubpasses = &subpass;
		render_pass_info.dependencyCount = 2;
		render_pass_info.pDependencies = dependencies;
		const VkResult result = vkCreateRenderPass(getVulkanContext().getDevice(), &render_pass_info, nullptr,
			&low_resolution_target.render_pass);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create low-resolution planet render pass: VkResult %", static_cast<int32>(result));
		}
	}

	void PlanetSurfaceRenderer::destroyLowResolutionTarget()
	{
		VkDevice device = getVulkanContext().getDevice();
		if(low_resolution_target.framebuffer != VK_NULL_HANDLE)
		{
			vkDestroyFramebuffer(device, low_resolution_target.framebuffer, nullptr);
			low_resolution_target.framebuffer = VK_NULL_HANDLE;
		}
		if(low_resolution_target.sampler != VK_NULL_HANDLE)
		{
			vkDestroySampler(device, low_resolution_target.sampler, nullptr);
			low_resolution_target.sampler = VK_NULL_HANDLE;
		}
		if(low_resolution_target.view != VK_NULL_HANDLE)
		{
			vkDestroyImageView(device, low_resolution_target.view, nullptr);
			low_resolution_target.view = VK_NULL_HANDLE;
		}
		if(low_resolution_target.image != VK_NULL_HANDLE)
		{
			vkDestroyImage(device, low_resolution_target.image, nullptr);
			low_resolution_target.image = VK_NULL_HANDLE;
		}
		if(low_resolution_target.memory != VK_NULL_HANDLE)
		{
			vkFreeMemory(device, low_resolution_target.memory, nullptr);
			low_resolution_target.memory = VK_NULL_HANDLE;
		}
		low_resolution_target.extent = {};
	}

	void PlanetSurfaceRenderer::ensureLowResolutionTarget(const VkExtent2D& framebuffer_extent)
	{
		const VkExtent2D target_extent{
			glm::max(1u, framebuffer_extent.width / framebuffer_scale + (framebuffer_extent.width % framebuffer_scale != 0)),
			glm::max(1u, framebuffer_extent.height / framebuffer_scale + (framebuffer_extent.height % framebuffer_scale != 0))
		};
		if(low_resolution_target.framebuffer != VK_NULL_HANDLE
			&& low_resolution_target.extent.width == target_extent.width
			&& low_resolution_target.extent.height == target_extent.height)
		{
			return;
		}
		if(low_resolution_target.framebuffer != VK_NULL_HANDLE)
		{
			getVulkanContext().waitIdle();
			destroyLowResolutionTarget();
		}
		VkDevice device = getVulkanContext().getDevice();
		VkImageCreateInfo image_info{};
		image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		image_info.imageType = VK_IMAGE_TYPE_2D;
		image_info.format = VK_FORMAT_R8G8B8A8_UNORM;
		image_info.extent = {target_extent.width, target_extent.height, 1};
		image_info.mipLevels = 1;
		image_info.arrayLayers = 1;
		image_info.samples = VK_SAMPLE_COUNT_1_BIT;
		image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
		image_info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		VkResult result = vkCreateImage(device, &image_info, nullptr, &low_resolution_target.image);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create low-resolution planet image: VkResult %", static_cast<int32>(result));
		}
		VkMemoryRequirements memory_requirements{};
		vkGetImageMemoryRequirements(device, low_resolution_target.image, &memory_requirements);
		VkMemoryAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		allocation_info.allocationSize = memory_requirements.size;
		allocation_info.memoryTypeIndex = findMemoryType(getVulkanContext().getPhysicalDevice(),
			memory_requirements.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		result = vkAllocateMemory(device, &allocation_info, nullptr, &low_resolution_target.memory);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot allocate low-resolution planet image memory: VkResult %", static_cast<int32>(result));
		}
		result = vkBindImageMemory(device, low_resolution_target.image, low_resolution_target.memory, 0);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot bind low-resolution planet image memory: VkResult %", static_cast<int32>(result));
		}
		VkImageViewCreateInfo view_info{};
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.image = low_resolution_target.image;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = image_info.format;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.layerCount = 1;
		result = vkCreateImageView(device, &view_info, nullptr, &low_resolution_target.view);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create low-resolution planet image view: VkResult %", static_cast<int32>(result));
		}
		VkSamplerCreateInfo sampler_info{};
		sampler_info.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
		sampler_info.magFilter = VK_FILTER_LINEAR;
		sampler_info.minFilter = VK_FILTER_LINEAR;
		sampler_info.mipmapMode = VK_SAMPLER_MIPMAP_MODE_NEAREST;
		sampler_info.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler_info.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler_info.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
		sampler_info.maxAnisotropy = 1.0f;
		sampler_info.maxLod = 0.0f;
		result = vkCreateSampler(device, &sampler_info, nullptr, &low_resolution_target.sampler);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create low-resolution planet sampler: VkResult %", static_cast<int32>(result));
		}
		VkFramebufferCreateInfo framebuffer_info{};
		framebuffer_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		framebuffer_info.renderPass = low_resolution_target.render_pass;
		framebuffer_info.attachmentCount = 1;
		framebuffer_info.pAttachments = &low_resolution_target.view;
		framebuffer_info.width = target_extent.width;
		framebuffer_info.height = target_extent.height;
		framebuffer_info.layers = 1;
		result = vkCreateFramebuffer(device, &framebuffer_info, nullptr, &low_resolution_target.framebuffer);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create low-resolution planet framebuffer: VkResult %", static_cast<int32>(result));
		}
		low_resolution_target.extent = target_extent;
		updateLowResolutionTargetDescriptors();
	}

	void PlanetSurfaceRenderer::updateLowResolutionTargetDescriptors()
	{
		VkDescriptorImageInfo image_info{
			low_resolution_target.sampler,
			low_resolution_target.view,
			VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
		};
		VkWriteDescriptorSet writes[frames_in_flight]{};
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[index].dstSet = descriptor_sets[index];
			writes[index].dstBinding = upscale_texture_binding;
			writes[index].descriptorCount = 1;
			writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[index].pImageInfo = &image_info;
		}
		vkUpdateDescriptorSets(getVulkanContext().getDevice(), frames_in_flight, writes, 0, nullptr);
	}

	void PlanetSurfaceRenderer::initializePipeline()
	{
		VkVertexInputBindingDescription vertex_binding{};
		vertex_binding.binding = 0;
		vertex_binding.stride = 0;
		vertex_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
		graphics_pipeline.init(vertex_shader, fragment_shader, vertex_binding, nullptr, 0,
			&descriptor_set_layout, 1, false, low_resolution_target.render_pass);
		upscale_pipeline.init(vertex_shader, upscale_fragment_shader, vertex_binding, nullptr, 0,
			&descriptor_set_layout, 1, false);
	}

	void PlanetSurfaceRenderer::releasePipeline()
	{
		graphics_pipeline.shutdown();
		upscale_pipeline.shutdown();
	}

	void PlanetSurfaceRenderer::rebuildPipeline()
	{
		initializePipeline();
	}

	void PlanetSurfaceRenderer::uploadPendingWindows(PlanetRenderSystem& planet_system, VkCommandBuffer command_buffer, uint32 frame_index)
	{
		for(uint32 lod_index = 0; lod_index < PlanetRenderSystem::lod_count; ++lod_index)
		{
			PlanetRenderSystem::LodWindow& lod = planet_system.lod_windows[lod_index];
			const int expected_lod = planet_system.sampled_base_lod + static_cast<int>(lod_index);
			const bool replacement_matches = lod.replacement_upload_pending
				&& lod.replacement_planet_id == planet_system.sampled_planet_id
				&& lod.replacement_terrain_revision == planet_system.sampled_terrain_revision
				&& lod.replacement_lod_level == expected_lod;
			if(!replacement_matches && (!lod.ready || !lod.upload_pending))
			{
				continue;
			}
			const uint32 x = (lod_index & 1u) * samples_per_lod;
			const uint32 y = ((lod_index >> 1u) & 1u) * samples_per_lod;
			const uint32 z = ((lod_index >> 2u) & 1u) * samples_per_lod;
			const danikk_framework::DynamicArray<float>& density = replacement_matches ? lod.replacement_density : lod.density;
			const danikk_framework::DynamicArray<uint8>& materials = replacement_matches ? lod.replacement_materials : lod.materials;
			const danikk_framework::DynamicArray<glm::vec4>& gradient = replacement_matches ? lod.replacement_gradient : lod.gradient;
			density_texture.recordUploadRegion(command_buffer, frame_index, x, y, z,
				samples_per_lod, samples_per_lod, samples_per_lod, density.data(), density.size() * sizeof(float));
			material_texture.recordUploadRegion(command_buffer, frame_index, x, y, z,
				samples_per_lod, samples_per_lod, samples_per_lod, materials.data(), materials.size() * sizeof(uint8));
			gradient_texture.recordUploadRegion(command_buffer, frame_index, x, y, z,
				samples_per_lod, samples_per_lod, samples_per_lod, gradient.data(), gradient.size() * sizeof(glm::vec4));
			if(replacement_matches)
			{
				std::swap(lod.density, lod.replacement_density);
				std::swap(lod.materials, lod.replacement_materials);
				std::swap(lod.gradient, lod.replacement_gradient);
				lod.origin = lod.replacement_origin;
				lod.lod_level = lod.replacement_lod_level;
				lod.planet_id = lod.replacement_planet_id;
				lod.terrain_revision = lod.replacement_terrain_revision;
				lod.ready = true;
				lod.replacement_upload_pending = false;
			}
			lod.upload_pending = false;
			break;
		}
	}

	void PlanetSurfaceRenderer::prepareFrame(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index)
	{
		PlanetRenderSystem& planet_system = getPlanetRenderSystem();
		density_texture.releaseFrameUploads(frame_index);
		material_texture.releaseFrameUploads(frame_index);
		gradient_texture.releaseFrameUploads(frame_index);
		uploadPendingWindows(planet_system, command_buffer, frame_index);
		ensureLowResolutionTarget(extent);
		bool has_ready_lod = false;
		for(uint32 index = 0; index < PlanetRenderSystem::lod_count; ++index)
		{
			const PlanetRenderSystem::LodWindow& lod = planet_system.lod_windows[index];
			has_ready_lod |= lod.ready && !lod.upload_pending && lod.planet_id == planet_system.sampled_planet_id
				&& lod.lod_level == planet_system.sampled_base_lod + static_cast<int>(index);
		}
		if(planet_system.has_render_target && planet_system.sampled_planet_id != 0 && has_ready_lod)
		{
			updateUniforms(planet_system, extent, low_resolution_target.extent);
		}
		VkClearValue clear_value{};
		clear_value.color.float32[0] = 0.01f;
		clear_value.color.float32[1] = 0.02f;
		clear_value.color.float32[2] = 0.04f;
		clear_value.color.float32[3] = 1.0f;
		VkRenderPassBeginInfo render_pass_info{};
		render_pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
		render_pass_info.renderPass = low_resolution_target.render_pass;
		render_pass_info.framebuffer = low_resolution_target.framebuffer;
		render_pass_info.renderArea.offset = {0, 0};
		render_pass_info.renderArea.extent = low_resolution_target.extent;
		render_pass_info.clearValueCount = 1;
		render_pass_info.pClearValues = &clear_value;
		vkCmdBeginRenderPass(command_buffer, &render_pass_info, VK_SUBPASS_CONTENTS_INLINE);
		if(graphics_pipeline.isInitialized() && planet_system.has_render_target && planet_system.sampled_planet_id != 0 && has_ready_lod)
		{
			const VkViewport viewport{0.0f, 0.0f, static_cast<float>(low_resolution_target.extent.width),
				static_cast<float>(low_resolution_target.extent.height), 0.0f, 1.0f};
			const VkRect2D scissor{{0, 0}, low_resolution_target.extent};
			vkCmdSetViewport(command_buffer, 0, 1, &viewport);
			vkCmdSetScissor(command_buffer, 0, 1, &scissor);
			graphics_pipeline.bind(command_buffer, descriptor_sets[frame_index]);
			vkCmdDraw(command_buffer, 3, 1, 0, 0);
		}
		vkCmdEndRenderPass(command_buffer);
	}

	void PlanetSurfaceRenderer::updateUniforms(PlanetRenderSystem& planet_system, const VkExtent2D& framebuffer_extent, const VkExtent2D& raycast_extent)
	{
		const uint32 frame_index = getVulkanContext().getCurrentFrameIndex();
		PlanetRenderUniforms& uniforms = frame_uniforms[frame_index];
		uniforms = {};
		CameraSystem& camera = getCameraSystem();
		const WorldBody& planet_body = getWorldBodySystem().getWorldBody(getPlanetSystem().getPlanet(planet_system.sampled_planet_id).world_body_id);
		const WorldBody& camera_body = getWorldBodySystem().getWorldBody(camera.getWorldBodyId());
		const glm::dquat world_to_planet = glm::conjugate(planet_body.rotation);
		const glm::vec3 right = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getRight()));
		const glm::vec3 up = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getUp()));
		const glm::vec3 front = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getFront()));
		const double camera_height = planet_system.sampled_camera_height;
		const PlanetSettings& settings = getPlanetSystem().getPlanetSettings(getPlanetSystem().getPlanet(planet_system.sampled_planet_id).settings_id);
		const double relief = settings.maximum_terrain_relief * settings.radius / settings.terrain_noise_reference_radius;
		double outer_radius = settings.radius + relief;
		const PlanetData& planet = getPlanetSystem().getPlanet(planet_system.sampled_planet_id);
		for(PlanetTerrainEditId edit_id : planet.terrain_edits.ids)
		{
			if(planet.terrain_edits.records.isOccupied(edit_id))
			{
				outer_radius = glm::max(outer_radius,
					planet.terrain_edits.records[edit_id].getMaximumRadiusFromOrigin(1.0));
			}
		}
		const double lod_limit = 40.0 * std::ldexp(base_voxel_step,
			planet_system.sampled_base_lod + static_cast<int>(PlanetRenderSystem::lod_count) - 1);
		uniforms.camera_right_tan_fov = glm::vec4(right, std::tan(glm::radians(camera.vertical_fov_degrees) * 0.5f));
		uniforms.camera_up_aspect = glm::vec4(up,
			framebuffer_extent.width / static_cast<float>(glm::max(1u, framebuffer_extent.height)));
		uniforms.camera_front_max_distance = glm::vec4(front, static_cast<float>(lod_limit));
		uniforms.camera_position_radius = glm::vec4(glm::vec3(planet_system.sampled_camera_position), static_cast<float>(outer_radius));
		const glm::dvec3 material_origin = planet_system.sampled_camera_position
			- glm::floor(planet_system.sampled_camera_position / 32.0) * 32.0;
		uniforms.camera_altitude = glm::vec4(static_cast<float>(camera_height), glm::vec3(material_origin));
		int mask = 0;
		int active_count = 0;
		for(uint32 index = 0; index < PlanetRenderSystem::lod_count; ++index)
		{
			const PlanetRenderSystem::LodWindow& lod = planet_system.lod_windows[index];
			const double step = std::ldexp(base_voxel_step, planet_system.sampled_base_lod + static_cast<int>(index));
			const glm::dvec3 relative_origin = lod.origin - planet_system.sampled_camera_position;
			uniforms.lod_origin_step[index] = glm::vec4(glm::vec3(relative_origin), static_cast<float>(step));
			if(lod.ready && !lod.upload_pending && lod.planet_id == planet_system.sampled_planet_id
				&& lod.lod_level == planet_system.sampled_base_lod + static_cast<int>(index))
			{
				mask |= (1 << index);
				++active_count;
			}
		}
		uniforms.lod_state = glm::ivec4(mask, active_count, raycast_extent.width, raycast_extent.height);
		void* mapped_data = nullptr;
		const VkResult result = vkMapMemory(getVulkanContext().getDevice(), uniform_memories[frame_index],
			0, sizeof(PlanetRenderUniforms), 0, &mapped_data);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot map planet render uniforms: VkResult %", static_cast<int32>(result));
		}
		std::memcpy(mapped_data, &uniforms, sizeof(PlanetRenderUniforms));
		vkUnmapMemory(getVulkanContext().getDevice(), uniform_memories[frame_index]);

		VkDescriptorImageInfo image_infos[sampled_image_binding_count]{};
		image_infos[0] = {density_texture.getSampler(), density_texture.getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[1] = {material_texture.getSampler(), material_texture.getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[2] = {gradient_texture.getSampler(), gradient_texture.getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[uniform_binding] = {low_resolution_target.sampler, low_resolution_target.view,
			VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		VkDescriptorBufferInfo buffer_info{uniform_buffers[frame_index], 0, sizeof(PlanetRenderUniforms)};
		VkWriteDescriptorSet writes[descriptor_binding_count]{};
		for(uint32 index = 0; index < uniform_binding; ++index)
		{
			writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[index].dstSet = descriptor_sets[frame_index];
			writes[index].dstBinding = index;
			writes[index].descriptorCount = 1;
			writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[index].pImageInfo = &image_infos[index];
		}
		writes[uniform_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[uniform_binding].dstSet = descriptor_sets[frame_index];
		writes[uniform_binding].dstBinding = uniform_binding;
		writes[uniform_binding].descriptorCount = 1;
		writes[uniform_binding].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		writes[uniform_binding].pBufferInfo = &buffer_info;
		writes[upscale_texture_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[upscale_texture_binding].dstSet = descriptor_sets[frame_index];
		writes[upscale_texture_binding].dstBinding = upscale_texture_binding;
		writes[upscale_texture_binding].descriptorCount = 1;
		writes[upscale_texture_binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		writes[upscale_texture_binding].pImageInfo = &image_infos[uniform_binding];
		vkUpdateDescriptorSets(getVulkanContext().getDevice(), descriptor_binding_count, writes, 0, nullptr);
	}

	void PlanetSurfaceRenderer::render(VkCommandBuffer command_buffer, const VkExtent2D& extent)
	{
		if(!upscale_pipeline.isInitialized() || low_resolution_target.view == VK_NULL_HANDLE
			|| extent.width == 0 || extent.height == 0)
		{
			return;
		}
		const VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
		const VkRect2D scissor{{0, 0}, extent};
		vkCmdSetViewport(command_buffer, 0, 1, &viewport);
		vkCmdSetScissor(command_buffer, 0, 1, &scissor);
		const uint32 frame_index = getVulkanContext().getCurrentFrameIndex();
		upscale_pipeline.bind(command_buffer, descriptor_sets[frame_index]);
		vkCmdDraw(command_buffer, 3, 1, 0, 0);
	}
}

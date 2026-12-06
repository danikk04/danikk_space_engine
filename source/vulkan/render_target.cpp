#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/vulkan/render_target.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>

namespace danikk_space_engine
{
	RenderTarget::~RenderTarget()
	{
		shutdown();
	}

	void RenderTarget::init(VkFormat format)
	{
		if(render_pass != VK_NULL_HANDLE)
		{
			formatFatalError("RenderTarget is already initialized");
		}
		createRenderPass(format);
	}

	void RenderTarget::createRenderPass(VkFormat format)
	{
		VkAttachmentDescription color_attachment{};
		color_attachment.format = format;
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
		const VkResult result = vkCreateRenderPass(getVulkanContext().getDevice(), &render_pass_info, nullptr, &render_pass);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create color render target pass: VkResult %", static_cast<int32>(result));
		}
	}

	bool RenderTarget::ensureExtent(const VkExtent2D& target_extent, VkFormat format, VkFilter filter)
	{
		if(render_pass == VK_NULL_HANDLE)
		{
			formatFatalError("RenderTarget::ensureExtent called before initialization");
		}
		if(framebuffer != VK_NULL_HANDLE && extent.width == target_extent.width && extent.height == target_extent.height)
		{
			return false;
		}
		if(framebuffer != VK_NULL_HANDLE)
		{
			getVulkanContext().waitIdle();
			destroyImageResources();
		}
		VkDevice device = getVulkanContext().getDevice();
		VkImageCreateInfo image_info{};
		image_info.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
		image_info.imageType = VK_IMAGE_TYPE_2D;
		image_info.format = format;
		image_info.extent = {target_extent.width, target_extent.height, 1};
		image_info.mipLevels = 1;
		image_info.arrayLayers = 1;
		image_info.samples = VK_SAMPLE_COUNT_1_BIT;
		image_info.tiling = VK_IMAGE_TILING_OPTIMAL;
		image_info.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
		image_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
		image_info.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		VkResult result = vkCreateImage(device, &image_info, nullptr, &image);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create render target image: VkResult %", static_cast<int32>(result));
		}
		VkMemoryRequirements memory_requirements{};
		vkGetImageMemoryRequirements(device, image, &memory_requirements);
		VkMemoryAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
		allocation_info.allocationSize = memory_requirements.size;
		allocation_info.memoryTypeIndex = getVulkanContext().findMemoryType(memory_requirements.memoryTypeBits,
			VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);
		result = vkAllocateMemory(device, &allocation_info, nullptr, &memory);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot allocate render target image memory: VkResult %", static_cast<int32>(result));
		}
		result = vkBindImageMemory(device, image, memory, 0);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot bind render target image memory: VkResult %", static_cast<int32>(result));
		}
		VkImageViewCreateInfo view_info{};
		view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
		view_info.image = image;
		view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
		view_info.format = format;
		view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
		view_info.subresourceRange.levelCount = 1;
		view_info.subresourceRange.layerCount = 1;
		result = vkCreateImageView(device, &view_info, nullptr, &view);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create render target image view: VkResult %", static_cast<int32>(result));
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
			formatFatalError("Cannot create render target sampler: VkResult %", static_cast<int32>(result));
		}
		VkFramebufferCreateInfo framebuffer_info{};
		framebuffer_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
		framebuffer_info.renderPass = render_pass;
		framebuffer_info.attachmentCount = 1;
		framebuffer_info.pAttachments = &view;
		framebuffer_info.width = target_extent.width;
		framebuffer_info.height = target_extent.height;
		framebuffer_info.layers = 1;
		result = vkCreateFramebuffer(device, &framebuffer_info, nullptr, &framebuffer);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create render target framebuffer: VkResult %", static_cast<int32>(result));
		}
		extent = target_extent;
		return true;
	}

	void RenderTarget::destroyImageResources()
	{
		const VkDevice device = getVulkanContext().getDevice();
		if(framebuffer != VK_NULL_HANDLE)
		{
			vkDestroyFramebuffer(device, framebuffer, nullptr);
			framebuffer = VK_NULL_HANDLE;
		}
		if(sampler != VK_NULL_HANDLE)
		{
			vkDestroySampler(device, sampler, nullptr);
			sampler = VK_NULL_HANDLE;
		}
		if(view != VK_NULL_HANDLE)
		{
			vkDestroyImageView(device, view, nullptr);
			view = VK_NULL_HANDLE;
		}
		if(image != VK_NULL_HANDLE)
		{
			vkDestroyImage(device, image, nullptr);
			image = VK_NULL_HANDLE;
		}
		if(memory != VK_NULL_HANDLE)
		{
			vkFreeMemory(device, memory, nullptr);
			memory = VK_NULL_HANDLE;
		}
		extent = {};
	}

	void RenderTarget::shutdown()
	{
		destroyImageResources();
		const VkDevice device = getVulkanContext().getDevice();
		if(render_pass != VK_NULL_HANDLE && device != VK_NULL_HANDLE)
		{
			vkDestroyRenderPass(device, render_pass, nullptr);
		}
		render_pass = VK_NULL_HANDLE;
	}

	VkImageView RenderTarget::getView() const
	{
		return view;
	}

	VkSampler RenderTarget::getSampler() const
	{
		return sampler;
	}

	VkRenderPass RenderTarget::getRenderPass() const
	{
		return render_pass;
	}

	VkFramebuffer RenderTarget::getFramebuffer() const
	{
		return framebuffer;
	}

	const VkExtent2D& RenderTarget::getExtent() const
	{
		return extent;
	}

	bool RenderTarget::isInitialized() const
	{
		return render_pass != VK_NULL_HANDLE;
	}
}

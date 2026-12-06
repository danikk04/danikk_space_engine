#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <vulkan/vulkan.h>

#include <danikk_space_engine/config.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/render/swapchain.h>
#include <danikk_space_engine/render/vulkan_context.h>

using namespace danikk_framework;

namespace danikk_space_engine
{
	void Swapchain::init(VulkanContext& context, Window& window)
	{
		recreate(context, window);
	}

	void Swapchain::shutdown(VulkanContext& context)
	{
		destroy(context);
	}

	void Swapchain::recreate(VulkanContext& context, Window& window, SwapchainRebuildCallback callback)
	{
		const ivec2 framebuffer_size = window.getFramebufferSize();
		if(framebuffer_size.x <= 0 || framebuffer_size.y <= 0)
		{
			return;
		}
		context.checkResult(vkDeviceWaitIdle(context.device), "vkDeviceWaitIdle");
		if(callback != nullptr)
		{
			callback(false);
		}
		destroy(context);

		VkSurfaceCapabilitiesKHR capabilities{};
		context.checkResult(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(context.physical_device, context.surface, &capabilities),
			"vkGetPhysicalDeviceSurfaceCapabilitiesKHR");

		uint32 format_count = 0;
		context.checkResult(vkGetPhysicalDeviceSurfaceFormatsKHR(context.physical_device, context.surface, &format_count, nullptr),
			"vkGetPhysicalDeviceSurfaceFormatsKHR");
		DynamicArray<VkSurfaceFormatKHR> formats;
		formats.resize(format_count);
		context.checkResult(vkGetPhysicalDeviceSurfaceFormatsKHR(context.physical_device, context.surface, &format_count,
			formats.begin()), "vkGetPhysicalDeviceSurfaceFormatsKHR");
		VkSurfaceFormatKHR selected_format = formats[0];
		if(format_count == 1 && selected_format.format == VK_FORMAT_UNDEFINED)
		{
			selected_format.format = VK_FORMAT_B8G8R8A8_SRGB;
		}
		for(const VkSurfaceFormatKHR& format : formats)
		{
			if(format.format == VK_FORMAT_B8G8R8A8_SRGB && format.colorSpace == VK_COLOR_SPACE_SRGB_NONLINEAR_KHR)
			{
				selected_format = format;
				break;
			}
		}
		swapchain_format = selected_format.format;

		uint32 present_mode_count = 0;
		context.checkResult(vkGetPhysicalDeviceSurfacePresentModesKHR(context.physical_device, context.surface,
			&present_mode_count, nullptr), "vkGetPhysicalDeviceSurfacePresentModesKHR");
		DynamicArray<VkPresentModeKHR> present_modes;
		present_modes.resize(present_mode_count);
		context.checkResult(vkGetPhysicalDeviceSurfacePresentModesKHR(context.physical_device, context.surface,
			&present_mode_count, present_modes.begin()), "vkGetPhysicalDeviceSurfacePresentModesKHR");
		VkPresentModeKHR present_mode = VK_PRESENT_MODE_FIFO_KHR;
		if(!getSettings().isVSyncEnabled())
		{
			for(VkPresentModeKHR mode : present_modes)
			{
				if(mode == VK_PRESENT_MODE_MAILBOX_KHR)
				{
					present_mode = mode;
					break;
				}
				if(mode == VK_PRESENT_MODE_IMMEDIATE_KHR)
				{
					present_mode = mode;
				}
			}
		}

		if(capabilities.currentExtent.width != UINT32_MAX)
		{
			swapchain_extent = capabilities.currentExtent;
		}
		else
		{
			swapchain_extent.width = static_cast<uint32>(framebuffer_size.x);
			swapchain_extent.height = static_cast<uint32>(framebuffer_size.y);
			if(swapchain_extent.width < capabilities.minImageExtent.width)
			{
				swapchain_extent.width = capabilities.minImageExtent.width;
			}
			if(swapchain_extent.width > capabilities.maxImageExtent.width)
			{
				swapchain_extent.width = capabilities.maxImageExtent.width;
			}
			if(swapchain_extent.height < capabilities.minImageExtent.height)
			{
				swapchain_extent.height = capabilities.minImageExtent.height;
			}
			if(swapchain_extent.height > capabilities.maxImageExtent.height)
			{
				swapchain_extent.height = capabilities.maxImageExtent.height;
			}
		}

		uint32 image_count = capabilities.minImageCount + 1;
		if(capabilities.maxImageCount > 0 && image_count > capabilities.maxImageCount)
		{
			image_count = capabilities.maxImageCount;
		}
		const VkCompositeAlphaFlagBitsKHR composite_alpha_options[] = {
			VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR,
			VK_COMPOSITE_ALPHA_PRE_MULTIPLIED_BIT_KHR,
			VK_COMPOSITE_ALPHA_POST_MULTIPLIED_BIT_KHR,
			VK_COMPOSITE_ALPHA_INHERIT_BIT_KHR
		};
		VkCompositeAlphaFlagBitsKHR composite_alpha = VK_COMPOSITE_ALPHA_OPAQUE_BIT_KHR;
		bool has_composite_alpha = false;
		for(VkCompositeAlphaFlagBitsKHR option : composite_alpha_options)
		{
			if((capabilities.supportedCompositeAlpha & option) != 0)
			{
				composite_alpha = option;
				has_composite_alpha = true;
				break;
			}
		}
		if(!has_composite_alpha)
		{
			formatFatalError("Vulkan surface does not support a composite alpha mode");
		}
		VkSwapchainCreateInfoKHR create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_SWAPCHAIN_CREATE_INFO_KHR;
		create_info.surface = context.surface;
		create_info.minImageCount = image_count;
		create_info.imageFormat = selected_format.format;
		create_info.imageColorSpace = selected_format.colorSpace;
		create_info.imageExtent = swapchain_extent;
		create_info.imageArrayLayers = 1;
		create_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
		const uint32 queue_families[] = {context.graphics_queue_family_index, context.present_queue_family_index};
		if(context.graphics_queue_family_index != context.present_queue_family_index)
		{
			create_info.imageSharingMode = VK_SHARING_MODE_CONCURRENT;
			create_info.queueFamilyIndexCount = 2;
			create_info.pQueueFamilyIndices = queue_families;
		}
		else
		{
			create_info.imageSharingMode = VK_SHARING_MODE_EXCLUSIVE;
		}
		create_info.preTransform = capabilities.currentTransform;
		create_info.compositeAlpha = composite_alpha;
		create_info.presentMode = present_mode;
		create_info.clipped = VK_TRUE;
		context.checkResult(vkCreateSwapchainKHR(context.device, &create_info, nullptr, &swapchain), "vkCreateSwapchainKHR");

		uint32 swapchain_image_count = 0;
		context.checkResult(vkGetSwapchainImagesKHR(context.device, swapchain, &swapchain_image_count, nullptr),
			"vkGetSwapchainImagesKHR");
		DynamicArray<VkImage> images;
		images.resize(swapchain_image_count);
		context.checkResult(vkGetSwapchainImagesKHR(context.device, swapchain, &swapchain_image_count, images.begin()),
			"vkGetSwapchainImagesKHR");
		image_views.resize(swapchain_image_count);
		render_finished_semaphores.resize(swapchain_image_count);
		VkSemaphoreCreateInfo semaphore_info{};
		semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
		for(uint32 index = 0; index < swapchain_image_count; ++index)
		{
			context.checkResult(vkCreateSemaphore(context.device, &semaphore_info, nullptr, &render_finished_semaphores[index]),
				"vkCreateSemaphore");
			VkImageViewCreateInfo view_info{};
			view_info.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
			view_info.image = images[index];
			view_info.viewType = VK_IMAGE_VIEW_TYPE_2D;
			view_info.format = swapchain_format;
			view_info.components.r = VK_COMPONENT_SWIZZLE_IDENTITY;
			view_info.components.g = VK_COMPONENT_SWIZZLE_IDENTITY;
			view_info.components.b = VK_COMPONENT_SWIZZLE_IDENTITY;
			view_info.components.a = VK_COMPONENT_SWIZZLE_IDENTITY;
			view_info.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
			view_info.subresourceRange.baseMipLevel = 0;
			view_info.subresourceRange.levelCount = 1;
			view_info.subresourceRange.baseArrayLayer = 0;
			view_info.subresourceRange.layerCount = 1;
			context.checkResult(vkCreateImageView(context.device, &view_info, nullptr, &image_views[index]), "vkCreateImageView");
		}
		createRenderPass(context);
		createFramebuffers(context);
		if(callback != nullptr)
		{
			callback(true);
		}
	}

	void Swapchain::destroy(VulkanContext& context)
	{
		if(context.device == VK_NULL_HANDLE)
		{
			return;
		}
		for(VkFramebuffer framebuffer : framebuffers)
		{
			vkDestroyFramebuffer(context.device, framebuffer, nullptr);
		}
		framebuffers.clear();
		for(VkSemaphore semaphore : render_finished_semaphores)
		{
			vkDestroySemaphore(context.device, semaphore, nullptr);
		}
		render_finished_semaphores.clear();
		for(VkImageView image_view : image_views)
		{
			vkDestroyImageView(context.device, image_view, nullptr);
		}
		image_views.clear();
		if(clear_render_pass != VK_NULL_HANDLE)
		{
			vkDestroyRenderPass(context.device, clear_render_pass, nullptr);
			clear_render_pass = VK_NULL_HANDLE;
		}
		if(swapchain != VK_NULL_HANDLE)
		{
			vkDestroySwapchainKHR(context.device, swapchain, nullptr);
			swapchain = VK_NULL_HANDLE;
		}
		swapchain_format = VK_FORMAT_UNDEFINED;
		swapchain_extent = {};
	}

	void Swapchain::createRenderPass(VulkanContext& context)
	{
		VkAttachmentDescription color_attachment{};
		color_attachment.format = swapchain_format;
		color_attachment.samples = VK_SAMPLE_COUNT_1_BIT;
		color_attachment.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
		color_attachment.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
		color_attachment.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
		color_attachment.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
		color_attachment.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
		color_attachment.finalLayout = VK_IMAGE_LAYOUT_PRESENT_SRC_KHR;
		VkAttachmentReference color_reference{};
		color_reference.attachment = 0;
		color_reference.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;
		VkSubpassDescription subpass{};
		subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
		subpass.colorAttachmentCount = 1;
		subpass.pColorAttachments = &color_reference;
		VkSubpassDependency dependency{};
		dependency.srcSubpass = VK_SUBPASS_EXTERNAL;
		dependency.dstSubpass = 0;
		dependency.srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		dependency.dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		dependency.dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
		VkRenderPassCreateInfo render_pass_info{};
		render_pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
		render_pass_info.attachmentCount = 1;
		render_pass_info.pAttachments = &color_attachment;
		render_pass_info.subpassCount = 1;
		render_pass_info.pSubpasses = &subpass;
		render_pass_info.dependencyCount = 1;
		render_pass_info.pDependencies = &dependency;
		context.checkResult(vkCreateRenderPass(context.device, &render_pass_info, nullptr, &clear_render_pass), "vkCreateRenderPass");
	}

	void Swapchain::createFramebuffers(VulkanContext& context)
	{
		framebuffers.resize(image_views.size());
		for(size_t index = 0; index < image_views.size(); ++index)
		{
			const VkImageView attachment = image_views[index];
			VkFramebufferCreateInfo framebuffer_info{};
			framebuffer_info.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
			framebuffer_info.renderPass = clear_render_pass;
			framebuffer_info.attachmentCount = 1;
			framebuffer_info.pAttachments = &attachment;
			framebuffer_info.width = swapchain_extent.width;
			framebuffer_info.height = swapchain_extent.height;
			framebuffer_info.layers = 1;
			context.checkResult(vkCreateFramebuffer(context.device, &framebuffer_info, nullptr, &framebuffers[index]),
				"vkCreateFramebuffer");
		}
	}

	VkSwapchainKHR Swapchain::getHandle() const
	{
		return swapchain;
	}

	VkFormat Swapchain::getFormat() const
	{
		return swapchain_format;
	}

	VkExtent2D Swapchain::getExtent() const
	{
		return swapchain_extent;
	}

	VkRenderPass Swapchain::getClearRenderPass() const
	{
		return clear_render_pass;
	}

	VkFramebuffer Swapchain::getFramebuffer(uint32 image_index) const
	{
		return framebuffers[image_index];
	}

	VkSemaphore Swapchain::getRenderFinishedSemaphore(uint32 image_index) const
	{
		return render_finished_semaphores[image_index];
	}

	uint32 Swapchain::getImageCount() const
	{
		return static_cast<uint32>(image_views.size());
	}
}

#include <cstring>

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <vulkan/vulkan.h>

#include <danikk_framework/log.h>

#include <danikk_space_engine/config.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/vulkan_context.h>
#include <danikk_space_engine/core/window.h>

using namespace danikk_framework;

namespace danikk_space_engine
{
	namespace
	{
		constexpr uint32 frames_in_flight = 2;
	}

	VulkanContext::VulkanContext() : instance(VK_NULL_HANDLE), surface(VK_NULL_HANDLE),
		physical_device(VK_NULL_HANDLE), device(VK_NULL_HANDLE), graphics_queue_family_index(0),
		present_queue_family_index(0), graphics_queue(VK_NULL_HANDLE), present_queue(VK_NULL_HANDLE),
		swapchain(VK_NULL_HANDLE), swapchain_format(VK_FORMAT_UNDEFINED), swapchain_extent{},
		clear_render_pass(VK_NULL_HANDLE), command_pool(VK_NULL_HANDLE), current_frame_index(0), initialized(false)
	{
	}

	VulkanContext& getVulkanContext()
	{
		static VulkanContext context;
		return context;
	}

	void VulkanContext::init(Window& window)
	{
		if(initialized)
		{
			formatFatalError("VulkanContext is already initialized");
		}
		if(!glfwVulkanSupported())
		{
			formatFatalError("GLFW reports that Vulkan is unavailable");
		}

		createInstance();
		surface = window.createVulkanSurface(instance);
		selectPhysicalDevice();
		createDevice();
		recreateSwapchain(window);
		createCommandResources();
		createSynchronization();
		initialized = true;
	}

	void VulkanContext::shutdown()
	{
		if(device != VK_NULL_HANDLE)
		{
			vkDeviceWaitIdle(device);
			for(VkFence& frame_fence : frame_fences)
			{
				if(frame_fence != VK_NULL_HANDLE)
				{
					vkDestroyFence(device, frame_fence, nullptr);
					frame_fence = VK_NULL_HANDLE;
				}
			}
			for(VkSemaphore& image_available_semaphore : image_available_semaphores)
			{
				if(image_available_semaphore != VK_NULL_HANDLE)
				{
					vkDestroySemaphore(device, image_available_semaphore, nullptr);
					image_available_semaphore = VK_NULL_HANDLE;
				}
			}
			frame_fences.clear();
			image_available_semaphores.clear();
			destroySwapchain();
			if(command_pool != VK_NULL_HANDLE)
			{
				vkDestroyCommandPool(device, command_pool, nullptr);
				command_pool = VK_NULL_HANDLE;
				command_buffers.clear();
			}
			vkDestroyDevice(device, nullptr);
			device = VK_NULL_HANDLE;
		}
		if(surface != VK_NULL_HANDLE)
		{
			vkDestroySurfaceKHR(instance, surface, nullptr);
			surface = VK_NULL_HANDLE;
		}
		if(instance != VK_NULL_HANDLE)
		{
			vkDestroyInstance(instance, nullptr);
			instance = VK_NULL_HANDLE;
		}
		physical_device = VK_NULL_HANDLE;
		graphics_queue = VK_NULL_HANDLE;
		present_queue = VK_NULL_HANDLE;
		initialized = false;
	}

	void VulkanContext::waitIdle() const
	{
		if(device != VK_NULL_HANDLE)
		{
			checkResult(vkDeviceWaitIdle(device), "vkDeviceWaitIdle");
		}
	}

	uint32 VulkanContext::findMemoryType(uint32 allowed_types, VkMemoryPropertyFlags required_properties) const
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
		formatFatalError("Cannot find a compatible Vulkan memory type");
		return 0;
	}

	void VulkanContext::render(Window& window, FramePrepareCallback frame_prepare_callback,
		FrameRenderCallback frame_render_callback,
		SwapchainRebuildCallback swapchain_rebuild_callback)
	{
		if(!initialized)
		{
			formatFatalError("VulkanContext::render called before initialization");
		}

		const ivec2 framebuffer_size = window.getFramebufferSize();
		if(framebuffer_size.x <= 0 || framebuffer_size.y <= 0)
		{
			return;
		}
		if(swapchain_extent.width != static_cast<uint32>(framebuffer_size.x)
			|| swapchain_extent.height != static_cast<uint32>(framebuffer_size.y))
		{
			recreateSwapchain(window, swapchain_rebuild_callback);
		}

		VkFence& frame_fence = frame_fences[current_frame_index];
		VkSemaphore& image_available_semaphore = image_available_semaphores[current_frame_index];
		VkCommandBuffer& command_buffer = command_buffers[current_frame_index];
		checkResult(vkWaitForFences(device, 1, &frame_fence, VK_TRUE, UINT64_MAX), "vkWaitForFences");
		uint32 image_index = 0;
		const VkResult acquire_result = vkAcquireNextImageKHR(device, swapchain, UINT64_MAX,
			image_available_semaphore, VK_NULL_HANDLE, &image_index);
		if(acquire_result == VK_ERROR_OUT_OF_DATE_KHR)
		{
			recreateSwapchain(window, swapchain_rebuild_callback);
			return;
		}
		if(acquire_result != VK_SUCCESS && acquire_result != VK_SUBOPTIMAL_KHR)
		{
			checkResult(acquire_result, "vkAcquireNextImageKHR");
		}

		checkResult(vkResetCommandBuffer(command_buffer, 0), "vkResetCommandBuffer");
		recordClearCommandBuffer(command_buffer, image_index, frame_prepare_callback, frame_render_callback);
		checkResult(vkResetFences(device, 1, &frame_fence), "vkResetFences");

		const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		VkSubmitInfo submit_info{};
		submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submit_info.waitSemaphoreCount = 1;
		submit_info.pWaitSemaphores = &image_available_semaphore;
		submit_info.pWaitDstStageMask = &wait_stage;
		submit_info.commandBufferCount = 1;
		submit_info.pCommandBuffers = &command_buffer;
		submit_info.signalSemaphoreCount = 1;
		VkSemaphore& render_finished_semaphore = render_finished_semaphores[image_index];
		submit_info.pSignalSemaphores = &render_finished_semaphore;
		checkResult(vkQueueSubmit(graphics_queue, 1, &submit_info, frame_fence), "vkQueueSubmit");

		VkPresentInfoKHR present_info{};
		present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
		present_info.waitSemaphoreCount = 1;
		present_info.pWaitSemaphores = &render_finished_semaphore;
		present_info.swapchainCount = 1;
		present_info.pSwapchains = &swapchain;
		present_info.pImageIndices = &image_index;
		const VkResult present_result = vkQueuePresentKHR(present_queue, &present_info);
		current_frame_index = (current_frame_index + 1) % frames_in_flight;
		if(present_result == VK_ERROR_OUT_OF_DATE_KHR || present_result == VK_SUBOPTIMAL_KHR
			|| acquire_result == VK_SUBOPTIMAL_KHR)
		{
			recreateSwapchain(window, swapchain_rebuild_callback);
			return;
		}
		checkResult(present_result, "vkQueuePresentKHR");
	}

	void VulkanContext::executeImmediateCommands(void (*record_commands)(VkCommandBuffer, void*), void* user_data)
	{
		VkCommandBufferAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
		allocation_info.commandPool = command_pool;
		allocation_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		allocation_info.commandBufferCount = 1;
		VkCommandBuffer command_buffer = VK_NULL_HANDLE;
		checkResult(vkAllocateCommandBuffers(device, &allocation_info, &command_buffer), "vkAllocateCommandBuffers");
		VkCommandBufferBeginInfo begin_info{};
		begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		checkResult(vkBeginCommandBuffer(command_buffer, &begin_info), "vkBeginCommandBuffer");
		record_commands(command_buffer, user_data);
		checkResult(vkEndCommandBuffer(command_buffer), "vkEndCommandBuffer");
		VkSubmitInfo submit_info{};
		submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submit_info.commandBufferCount = 1;
		submit_info.pCommandBuffers = &command_buffer;
		checkResult(vkQueueSubmit(graphics_queue, 1, &submit_info, VK_NULL_HANDLE), "vkQueueSubmit");
		checkResult(vkQueueWaitIdle(graphics_queue), "vkQueueWaitIdle");
		vkFreeCommandBuffers(device, command_pool, 1, &command_buffer);
	}

	VkDevice VulkanContext::getDevice() const
	{
		return device;
	}

	VkPhysicalDevice VulkanContext::getPhysicalDevice() const
	{
		return physical_device;
	}

	VkRenderPass VulkanContext::getClearRenderPass() const
	{
		return clear_render_pass;
	}

	uint32 VulkanContext::getCurrentFrameIndex() const
	{
		return current_frame_index;
	}

	bool VulkanContext::isDeviceSuitable(VkPhysicalDevice candidate, uint32& graphics_family, uint32& present_family) const
	{
		uint32 queue_family_count = 0;
		vkGetPhysicalDeviceQueueFamilyProperties(candidate, &queue_family_count, nullptr);
		if(queue_family_count == 0)
		{
			return false;
		}

		DynamicArray<VkQueueFamilyProperties> queue_families;
		queue_families.resize(queue_family_count);
		vkGetPhysicalDeviceQueueFamilyProperties(candidate, &queue_family_count, queue_families.begin());
		bool has_graphics_queue = false;
		bool has_present_queue = false;
		for(uint32 index = 0; index < queue_family_count; ++index)
		{
			if(queue_families[index].queueCount == 0)
			{
				continue;
			}
			if((queue_families[index].queueFlags & VK_QUEUE_GRAPHICS_BIT) != 0)
			{
				graphics_family = index;
				has_graphics_queue = true;
			}
			VkBool32 supports_presentation = VK_FALSE;
			checkResult(vkGetPhysicalDeviceSurfaceSupportKHR(candidate, index, surface, &supports_presentation),
				"vkGetPhysicalDeviceSurfaceSupportKHR");
			if(supports_presentation == VK_TRUE)
			{
				present_family = index;
				has_present_queue = true;
			}
			if(has_graphics_queue && has_present_queue)
			{
				break;
			}
		}
		if(!has_graphics_queue || !has_present_queue)
		{
			return false;
		}

		uint32 extension_count = 0;
		checkResult(vkEnumerateDeviceExtensionProperties(candidate, nullptr, &extension_count, nullptr),
			"vkEnumerateDeviceExtensionProperties");
		DynamicArray<VkExtensionProperties> extensions;
		extensions.resize(extension_count);
		checkResult(vkEnumerateDeviceExtensionProperties(candidate, nullptr, &extension_count, extensions.begin()),
			"vkEnumerateDeviceExtensionProperties");
		bool has_swapchain_extension = false;
		for(const VkExtensionProperties& extension : extensions)
		{
			if(std::strcmp(extension.extensionName, VK_KHR_SWAPCHAIN_EXTENSION_NAME) == 0)
			{
				has_swapchain_extension = true;
				break;
			}
		}
		if(!has_swapchain_extension)
		{
			return false;
		}

		uint32 surface_format_count = 0;
		checkResult(vkGetPhysicalDeviceSurfaceFormatsKHR(candidate, surface, &surface_format_count, nullptr),
			"vkGetPhysicalDeviceSurfaceFormatsKHR");
		uint32 present_mode_count = 0;
		checkResult(vkGetPhysicalDeviceSurfacePresentModesKHR(candidate, surface, &present_mode_count, nullptr),
			"vkGetPhysicalDeviceSurfacePresentModesKHR");
		return surface_format_count > 0 && present_mode_count > 0;
	}

	void VulkanContext::createInstance()
	{
		uint32 extension_count = 0;
		const char** extensions = glfwGetRequiredInstanceExtensions(&extension_count);
		if(extensions == nullptr || extension_count == 0)
		{
			formatFatalError("GLFW did not provide Vulkan instance extensions");
		}

		VkApplicationInfo application_info{};
		application_info.sType = VK_STRUCTURE_TYPE_APPLICATION_INFO;
		application_info.pApplicationName = "danikk_space_engine";
		application_info.applicationVersion = VK_MAKE_API_VERSION(0, 1, 0, 0);
		application_info.pEngineName = "danikk_space_engine";
		application_info.engineVersion = VK_MAKE_API_VERSION(0, 1, 0, 0);
		application_info.apiVersion = VK_API_VERSION_1_0;

		VkInstanceCreateInfo create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_INSTANCE_CREATE_INFO;
		create_info.pApplicationInfo = &application_info;
		create_info.enabledExtensionCount = extension_count;
		create_info.ppEnabledExtensionNames = extensions;
		checkResult(vkCreateInstance(&create_info, nullptr, &instance), "vkCreateInstance");
	}

	void VulkanContext::selectPhysicalDevice()
	{
		uint32 device_count = 0;
		checkResult(vkEnumeratePhysicalDevices(instance, &device_count, nullptr), "vkEnumeratePhysicalDevices");
		if(device_count == 0)
		{
			formatFatalError("No Vulkan physical devices are available");
		}

		DynamicArray<VkPhysicalDevice> devices;
		devices.resize(device_count);
		checkResult(vkEnumeratePhysicalDevices(instance, &device_count, devices.begin()), "vkEnumeratePhysicalDevices");
		for(VkPhysicalDevice candidate : devices)
		{
			uint32 graphics_family = 0;
			uint32 present_family = 0;
			if(!isDeviceSuitable(candidate, graphics_family, present_family))
			{
				continue;
			}
			physical_device = candidate;
			graphics_queue_family_index = graphics_family;
			present_queue_family_index = present_family;
			VkPhysicalDeviceProperties properties{};
			vkGetPhysicalDeviceProperties(physical_device, &properties);
			formatLogInfo("Vulkan GPU: %", properties.deviceName);
			return;
		}
		formatFatalError("No Vulkan GPU supports graphics and window presentation");
	}

	void VulkanContext::createDevice()
	{
		const float queue_priority = 1.0f;
		VkDeviceQueueCreateInfo queue_create_infos[2]{};
		queue_create_infos[0].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
		queue_create_infos[0].queueFamilyIndex = graphics_queue_family_index;
		queue_create_infos[0].queueCount = 1;
		queue_create_infos[0].pQueuePriorities = &queue_priority;
		uint32 queue_create_info_count = 1;
		if(present_queue_family_index != graphics_queue_family_index)
		{
			queue_create_infos[1].sType = VK_STRUCTURE_TYPE_DEVICE_QUEUE_CREATE_INFO;
			queue_create_infos[1].queueFamilyIndex = present_queue_family_index;
			queue_create_infos[1].queueCount = 1;
			queue_create_infos[1].pQueuePriorities = &queue_priority;
			queue_create_info_count = 2;
		}

		const char* device_extensions[] = {VK_KHR_SWAPCHAIN_EXTENSION_NAME};
		VkPhysicalDeviceFeatures device_features{};
		VkDeviceCreateInfo create_info{};
		create_info.sType = VK_STRUCTURE_TYPE_DEVICE_CREATE_INFO;
		create_info.queueCreateInfoCount = queue_create_info_count;
		create_info.pQueueCreateInfos = queue_create_infos;
		create_info.pEnabledFeatures = &device_features;
		create_info.enabledExtensionCount = 1;
		create_info.ppEnabledExtensionNames = device_extensions;
		checkResult(vkCreateDevice(physical_device, &create_info, nullptr, &device), "vkCreateDevice");
		vkGetDeviceQueue(device, graphics_queue_family_index, 0, &graphics_queue);
		vkGetDeviceQueue(device, present_queue_family_index, 0, &present_queue);
	}

	void VulkanContext::createCommandResources()
	{
		VkCommandPoolCreateInfo pool_info{};
		pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
		pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
		pool_info.queueFamilyIndex = graphics_queue_family_index;
		checkResult(vkCreateCommandPool(device, &pool_info, nullptr, &command_pool), "vkCreateCommandPool");

		VkCommandBufferAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
		allocation_info.commandPool = command_pool;
		allocation_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		allocation_info.commandBufferCount = frames_in_flight;
		command_buffers.resize(frames_in_flight);
		checkResult(vkAllocateCommandBuffers(device, &allocation_info, command_buffers.begin()), "vkAllocateCommandBuffers");
	}

	void VulkanContext::createSynchronization()
	{
		VkSemaphoreCreateInfo semaphore_info{};
		semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
		VkFenceCreateInfo fence_info{};
		fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
		fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
		image_available_semaphores.resize(frames_in_flight);
		frame_fences.resize(frames_in_flight);
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			checkResult(vkCreateSemaphore(device, &semaphore_info, nullptr, &image_available_semaphores[index]),
				"vkCreateSemaphore");
			checkResult(vkCreateFence(device, &fence_info, nullptr, &frame_fences[index]), "vkCreateFence");
		}
	}

	void VulkanContext::recreateSwapchain(Window& window, SwapchainRebuildCallback swapchain_rebuild_callback)
	{
		const ivec2 framebuffer_size = window.getFramebufferSize();
		if(framebuffer_size.x <= 0 || framebuffer_size.y <= 0)
		{
			return;
		}
		checkResult(vkDeviceWaitIdle(device), "vkDeviceWaitIdle");
		if(swapchain_rebuild_callback != nullptr)
		{
			swapchain_rebuild_callback(false);
		}
		destroySwapchain();

		VkSurfaceCapabilitiesKHR capabilities{};
		checkResult(vkGetPhysicalDeviceSurfaceCapabilitiesKHR(physical_device, surface, &capabilities),
			"vkGetPhysicalDeviceSurfaceCapabilitiesKHR");

		uint32 format_count = 0;
		checkResult(vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device, surface, &format_count, nullptr),
			"vkGetPhysicalDeviceSurfaceFormatsKHR");
		DynamicArray<VkSurfaceFormatKHR> formats;
		formats.resize(format_count);
		checkResult(vkGetPhysicalDeviceSurfaceFormatsKHR(physical_device, surface, &format_count, formats.begin()),
			"vkGetPhysicalDeviceSurfaceFormatsKHR");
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
		checkResult(vkGetPhysicalDeviceSurfacePresentModesKHR(physical_device, surface, &present_mode_count, nullptr),
			"vkGetPhysicalDeviceSurfacePresentModesKHR");
		DynamicArray<VkPresentModeKHR> present_modes;
		present_modes.resize(present_mode_count);
		checkResult(vkGetPhysicalDeviceSurfacePresentModesKHR(physical_device, surface, &present_mode_count, present_modes.begin()),
			"vkGetPhysicalDeviceSurfacePresentModesKHR");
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
		create_info.surface = surface;
		create_info.minImageCount = image_count;
		create_info.imageFormat = selected_format.format;
		create_info.imageColorSpace = selected_format.colorSpace;
		create_info.imageExtent = swapchain_extent;
		create_info.imageArrayLayers = 1;
		create_info.imageUsage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT;
		const uint32 queue_families[] = {graphics_queue_family_index, present_queue_family_index};
		if(graphics_queue_family_index != present_queue_family_index)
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
		checkResult(vkCreateSwapchainKHR(device, &create_info, nullptr, &swapchain), "vkCreateSwapchainKHR");

		uint32 swapchain_image_count = 0;
		checkResult(vkGetSwapchainImagesKHR(device, swapchain, &swapchain_image_count, nullptr), "vkGetSwapchainImagesKHR");
		DynamicArray<VkImage> images;
		images.resize(swapchain_image_count);
		checkResult(vkGetSwapchainImagesKHR(device, swapchain, &swapchain_image_count, images.begin()), "vkGetSwapchainImagesKHR");
		image_views.resize(swapchain_image_count);
		render_finished_semaphores.resize(swapchain_image_count);
		VkSemaphoreCreateInfo semaphore_info{};
		semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
		for(uint32 index = 0; index < swapchain_image_count; ++index)
		{
			checkResult(vkCreateSemaphore(device, &semaphore_info, nullptr, &render_finished_semaphores[index]),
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
			checkResult(vkCreateImageView(device, &view_info, nullptr, &image_views[index]), "vkCreateImageView");
		}
		createRenderPass();
		createFramebuffers();
		if(swapchain_rebuild_callback != nullptr)
		{
			swapchain_rebuild_callback(true);
		}
	}

	void VulkanContext::destroySwapchain()
	{
		if(device == VK_NULL_HANDLE)
		{
			return;
		}
		for(VkFramebuffer framebuffer : framebuffers)
		{
			vkDestroyFramebuffer(device, framebuffer, nullptr);
		}
		framebuffers.clear();
		for(VkSemaphore render_finished_semaphore : render_finished_semaphores)
		{
			vkDestroySemaphore(device, render_finished_semaphore, nullptr);
		}
		render_finished_semaphores.clear();
		for(VkImageView image_view : image_views)
		{
			vkDestroyImageView(device, image_view, nullptr);
		}
		image_views.clear();
		if(clear_render_pass != VK_NULL_HANDLE)
		{
			vkDestroyRenderPass(device, clear_render_pass, nullptr);
			clear_render_pass = VK_NULL_HANDLE;
		}
		if(swapchain != VK_NULL_HANDLE)
		{
			vkDestroySwapchainKHR(device, swapchain, nullptr);
			swapchain = VK_NULL_HANDLE;
		}
		swapchain_format = VK_FORMAT_UNDEFINED;
		swapchain_extent = {};
	}

	void VulkanContext::createRenderPass()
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
		checkResult(vkCreateRenderPass(device, &render_pass_info, nullptr, &clear_render_pass), "vkCreateRenderPass");
	}

	void VulkanContext::createFramebuffers()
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
			checkResult(vkCreateFramebuffer(device, &framebuffer_info, nullptr, &framebuffers[index]), "vkCreateFramebuffer");
		}
	}

	void VulkanContext::recordClearCommandBuffer(VkCommandBuffer command_buffer, uint32 image_index,
		FramePrepareCallback frame_prepare_callback, FrameRenderCallback frame_render_callback)
	{
		VkCommandBufferBeginInfo begin_info{};
		begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		checkResult(vkBeginCommandBuffer(command_buffer, &begin_info), "vkBeginCommandBuffer");

		VkClearValue clear_value{};
		clear_value.color.float32[0] = 0.015f;
		clear_value.color.float32[1] = 0.025f;
		clear_value.color.float32[2] = 0.045f;
		clear_value.color.float32[3] = 1.0f;
		VkRenderPassBeginInfo render_pass_info{};
		render_pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
		render_pass_info.renderPass = clear_render_pass;
		render_pass_info.framebuffer = framebuffers[image_index];
		render_pass_info.renderArea.offset = {0, 0};
		render_pass_info.renderArea.extent = swapchain_extent;
		render_pass_info.clearValueCount = 1;
		render_pass_info.pClearValues = &clear_value;
		if(frame_prepare_callback != nullptr)
		{
			frame_prepare_callback(command_buffer, swapchain_extent, current_frame_index);
		}
		vkCmdBeginRenderPass(command_buffer, &render_pass_info, VK_SUBPASS_CONTENTS_INLINE);
		frame_render_callback(command_buffer, swapchain_extent);
		vkCmdEndRenderPass(command_buffer);
		checkResult(vkEndCommandBuffer(command_buffer), "vkEndCommandBuffer");
	}

	void VulkanContext::checkResult(VkResult result, const char* operation) const
	{
		if(result != VK_SUCCESS)
		{
			formatFatalError("Vulkan operation % failed with VkResult %", operation, static_cast<int32>(result));
		}
	}
}

#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>
#include <vulkan/vulkan.h>

#include <cstring>

#include <danikk_framework/log.h>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>

using namespace danikk_framework;

namespace danikk_space_engine
{
	VulkanContext::VulkanContext() : instance(VK_NULL_HANDLE), surface(VK_NULL_HANDLE),
		physical_device(VK_NULL_HANDLE), device(VK_NULL_HANDLE), graphics_queue_family_index(0),
		present_queue_family_index(0), graphics_queue(VK_NULL_HANDLE), present_queue(VK_NULL_HANDLE), initialized(false)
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
		swapchain.init(*this, window);
		frame_scheduler.init(*this);
		initialized = true;
	}

	void VulkanContext::shutdown()
	{
		if(device != VK_NULL_HANDLE)
		{
			checkResult(vkDeviceWaitIdle(device), "vkDeviceWaitIdle");
			frame_scheduler.shutdown(*this);
			swapchain.shutdown(*this);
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
		FrameRenderCallback frame_render_callback, SwapchainRebuildCallback swapchain_rebuild_callback)
	{
		frame_scheduler.render(*this, swapchain, window, frame_prepare_callback, frame_render_callback,
			swapchain_rebuild_callback);
	}

	void VulkanContext::executeImmediateCommands(void (*record_commands)(VkCommandBuffer, void*), void* user_data)
	{
		frame_scheduler.executeImmediateCommands(*this, record_commands, user_data);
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
		return swapchain.getClearRenderPass();
	}

	uint32 VulkanContext::getCurrentFrameIndex() const
	{
		return frame_scheduler.getCurrentFrameIndex();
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
			if((queue_families[index].queueFlags & (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT))
				== (VK_QUEUE_GRAPHICS_BIT | VK_QUEUE_COMPUTE_BIT))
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

	void VulkanContext::checkResult(VkResult result, const char* operation) const
	{
		if(result != VK_SUCCESS)
		{
			formatFatalError("Vulkan operation % failed with VkResult %", operation, static_cast<int>(result));
		}
	}
}

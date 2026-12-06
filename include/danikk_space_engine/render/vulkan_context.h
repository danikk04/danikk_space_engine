#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/render/frame_scheduler.h>
#include <danikk_space_engine/render/swapchain.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	class Window;
	class VulkanContext;
	VulkanContext& getVulkanContext();

	/** @brief Owns Vulkan instance/device state and coordinates rendering resources. */
	class VulkanContext
	{
	public:
		void init(Window& window);
		void shutdown();
		void waitIdle() const;
		uint32 findMemoryType(uint32 allowed_types, VkMemoryPropertyFlags required_properties) const;
		void render(Window& window, FramePrepareCallback frame_prepare_callback, FrameRenderCallback frame_render_callback,
			SwapchainRebuildCallback swapchain_rebuild_callback);
		void executeImmediateCommands(void (*record_commands)(VkCommandBuffer, void*), void* user_data);
		VkPhysicalDevice getPhysicalDevice() const;
		VkDevice getDevice() const;
		VkRenderPass getClearRenderPass() const;
		uint32 getCurrentFrameIndex() const;

	private:
		friend VulkanContext& getVulkanContext();
		friend class FrameScheduler;
		friend class Swapchain;

		VulkanContext();
		VulkanContext(const VulkanContext&) = delete;
		VulkanContext& operator=(const VulkanContext&) = delete;

		bool isDeviceSuitable(VkPhysicalDevice device, uint32& graphics_family, uint32& present_family) const;
		void createInstance();
		void selectPhysicalDevice();
		void createDevice();
		void checkResult(VkResult result, const char* operation) const;

		VkInstance instance; 			/** Vulkan instance used by the context. */
		VkSurfaceKHR surface; 			/** Window surface created by GLFW. */
		VkPhysicalDevice physical_device; 	/** GPU selected for graphics and presentation. */
		VkDevice device; 			/** Logical device used for output commands. */
		uint32 graphics_queue_family_index; 	/** Queue family that supports graphics commands. */
		uint32 present_queue_family_index; 	/** Queue family that can present to the window surface. */
		VkQueue graphics_queue; 			/** Queue that executes graphics commands. */
		VkQueue present_queue; 			/** Queue that presents swapchain images. */
		Swapchain swapchain; 			/** Swapchain images and presentation resources. */
		FrameScheduler frame_scheduler; 	/** Per-frame command submission and synchronization. */
		bool initialized; 			/** True after Vulkan device and swapchain resources exist. */
	};
}

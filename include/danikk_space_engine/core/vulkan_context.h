#pragma once

#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	class Window;
	class VulkanContext;
	VulkanContext& getVulkanContext();

	/** @brief Owns the Vulkan device and the window's clear-and-present path. */
	class VulkanContext
	{
	public:
		void init(Window& window);
		void shutdown();
		void render(Window& window);

	private:
		friend VulkanContext& getVulkanContext();

		VulkanContext();
		VulkanContext(const VulkanContext&) = delete;
		VulkanContext& operator=(const VulkanContext&) = delete;

		bool isDeviceSuitable(VkPhysicalDevice device, uint32& graphics_family, uint32& present_family) const;
		void createInstance();
		void selectPhysicalDevice();
		void createDevice();
		void createCommandResources();
		void createSynchronization();
		void recreateSwapchain(Window& window);
		void destroySwapchain();
		void createRenderPass();
		void createFramebuffers();
		void recordClearCommandBuffer();
		void checkResult(VkResult result, const char* operation) const;

		VkInstance instance;						/** Vulkan instance used by the context. */
		VkSurfaceKHR surface;						/** Window surface created by GLFW. */
		VkPhysicalDevice physical_device;				/** GPU selected for graphics and presentation. */
		VkDevice device;							/** Logical device used for output commands. */
		uint32 graphics_queue_family_index;				/** Queue family that supports graphics commands. */
		uint32 present_queue_family_index;				/** Queue family that can present to the window surface. */
		VkQueue graphics_queue;						/** Queue that executes the clear command buffer. */
		VkQueue present_queue;						/** Queue that presents acquired swapchain images. */
		VkSwapchainKHR swapchain;					/** Swapchain for the GLFW window. */
		VkFormat swapchain_format;					/** Pixel format selected for swapchain images. */
		VkExtent2D swapchain_extent;					/** Current swapchain image dimensions in pixels. */
		DynamicArray<VkImageView> image_views;				/** Views used by render-pass framebuffers. */
		DynamicArray<VkFramebuffer> framebuffers;				/** One clear framebuffer for each swapchain image. */
		VkRenderPass clear_render_pass;					/** Render pass that clears an image before presentation. */
		VkCommandPool command_pool;					/** Pool owning the single frame command buffer. */
		VkCommandBuffer command_buffer;					/** Command buffer that clears the acquired image. */
		VkSemaphore image_available_semaphore;				/** Signals that the acquired image can be rendered. */
		VkSemaphore render_finished_semaphore;				/** Signals that rendering finished before presentation. */
		VkFence frame_fence;						/** Ensures the single command buffer is no longer in use. */
		uint32 current_image_index;					/** Index acquired for the current frame. */
		bool initialized;						/** True after Vulkan device and swapchain resources exist. */
	};
}

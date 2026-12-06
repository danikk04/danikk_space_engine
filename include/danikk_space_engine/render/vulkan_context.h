#pragma once

#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	class Window;
	class VulkanContext;
	VulkanContext& getVulkanContext();
	using FrameRenderCallback = void (*)(VkCommandBuffer command_buffer, const VkExtent2D& extent);
	using FramePrepareCallback = void (*)(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index);
	using SwapchainRebuildCallback = void (*)(bool is_rebuilding);

	/** @brief Owns the Vulkan device and the window's clear-and-present path. */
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

		VulkanContext();
		VulkanContext(const VulkanContext&) = delete;
		VulkanContext& operator=(const VulkanContext&) = delete;

		bool isDeviceSuitable(VkPhysicalDevice device, uint32& graphics_family, uint32& present_family) const;
		void createInstance();
		void selectPhysicalDevice();
		void createDevice();
		void createCommandResources();
		void createSynchronization();
		void recreateSwapchain(Window& window, SwapchainRebuildCallback swapchain_rebuild_callback = nullptr);
		void destroySwapchain();
		void createRenderPass();
		void createFramebuffers();
		void recordClearCommandBuffer(VkCommandBuffer command_buffer, uint32 image_index,
		FramePrepareCallback frame_prepare_callback, FrameRenderCallback frame_render_callback);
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
		DynamicArray<VkCommandBuffer> command_buffers;			/** One command buffer for each frame in flight. */
		DynamicArray<VkSemaphore> image_available_semaphores;		/** Signals that the acquired image can be rendered per frame. */
		DynamicArray<VkSemaphore> render_finished_semaphores;		/** Signals rendering completion per swapchain image. */
		DynamicArray<VkFence> frame_fences;				/** Tracks completion of each frame slot's command buffer. */
		uint32 current_frame_index;					/** Frame slot used for the next submission. */
		bool initialized;						/** True after Vulkan device and swapchain resources exist. */
	};
}

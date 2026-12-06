#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	class VulkanContext;
	class Window;
	class Swapchain;
	using SwapchainRebuildCallback = void (*)(bool is_rebuilding);

	/** @brief Owns the Vulkan swapchain and its presentation image resources. */
	class Swapchain
	{
	public:
		void init(VulkanContext& context, Window& window);
		void shutdown(VulkanContext& context);
		void recreate(VulkanContext& context, Window& window, SwapchainRebuildCallback callback = nullptr);
		VkSwapchainKHR getHandle() const;
		VkFormat getFormat() const;
		VkExtent2D getExtent() const;
		VkRenderPass getClearRenderPass() const;
		VkFramebuffer getFramebuffer(uint32 image_index) const;
		VkSemaphore getRenderFinishedSemaphore(uint32 image_index) const;
		uint32 getImageCount() const;

	private:
		friend class FrameScheduler;

		void destroy(VulkanContext& context);
		void createRenderPass(VulkanContext& context);
		void createFramebuffers(VulkanContext& context);

		VkSwapchainKHR swapchain = VK_NULL_HANDLE;
		VkFormat swapchain_format = VK_FORMAT_UNDEFINED;
		VkExtent2D swapchain_extent{};
		danikk_framework::DynamicArray<VkImageView> image_views;
		danikk_framework::DynamicArray<VkFramebuffer> framebuffers;
		VkRenderPass clear_render_pass = VK_NULL_HANDLE;
		danikk_framework::DynamicArray<VkSemaphore> render_finished_semaphores;
	};
}

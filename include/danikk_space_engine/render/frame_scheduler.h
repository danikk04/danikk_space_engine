#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/render/swapchain.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	class FrameScheduler;
	class VulkanContext;
	class Window;
	using FrameRenderCallback = void (*)(VkCommandBuffer command_buffer, const VkExtent2D& extent);
	using FramePrepareCallback = void (*)(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index);

	/** @brief Owns command buffers and synchronization for frames in flight. */
	class FrameScheduler
	{
	public:
		void init(VulkanContext& context);
		void shutdown(VulkanContext& context);
		void render(VulkanContext& context, Swapchain& swapchain, Window& window,
			FramePrepareCallback frame_prepare_callback, FrameRenderCallback frame_render_callback,
			SwapchainRebuildCallback swapchain_rebuild_callback);
		void executeImmediateCommands(VulkanContext& context, void (*record_commands)(VkCommandBuffer, void*), void* user_data);
		uint32 getCurrentFrameIndex() const;

	private:
		friend class VulkanContext;

		void createCommandResources(VulkanContext& context);
		void createSynchronization(VulkanContext& context);
		void recordCommandBuffer(VulkanContext& context, Swapchain& swapchain, VkCommandBuffer command_buffer,
			uint32 image_index, FramePrepareCallback frame_prepare_callback, FrameRenderCallback frame_render_callback);

		VkCommandPool command_pool = VK_NULL_HANDLE;
		danikk_framework::DynamicArray<VkCommandBuffer> command_buffers;
		danikk_framework::DynamicArray<VkSemaphore> image_available_semaphores;
		danikk_framework::DynamicArray<VkFence> frame_fences;
		uint32 current_frame_index = 0;
	};
}

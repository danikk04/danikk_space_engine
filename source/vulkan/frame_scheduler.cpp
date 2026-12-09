#include <vulkan/vulkan.h>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/core/window.h>
#include <danikk_space_engine/vulkan/frame_scheduler.h>
#include <danikk_space_engine/vulkan/swapchain.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>

using namespace danikk_framework;

namespace danikk_space_engine
{
	void FrameScheduler::init(VulkanContext& context)
	{
		createCommandResources(context);
		createSynchronization(context);
	}

	void FrameScheduler::shutdown(VulkanContext& context)
	{
		if(context.device == VK_NULL_HANDLE)
		{
			return;
		}
		for(VkFence& fence : frame_fences)
		{
			if(fence != VK_NULL_HANDLE)
			{
				vkDestroyFence(context.device, fence, nullptr);
				fence = VK_NULL_HANDLE;
			}
		}
		frame_fences.clear();
		for(VkSemaphore& semaphore : image_available_semaphores)
		{
			if(semaphore != VK_NULL_HANDLE)
			{
				vkDestroySemaphore(context.device, semaphore, nullptr);
				semaphore = VK_NULL_HANDLE;
			}
		}
		image_available_semaphores.clear();
		if(command_pool != VK_NULL_HANDLE)
		{
			vkDestroyCommandPool(context.device, command_pool, nullptr);
			command_pool = VK_NULL_HANDLE;
			command_buffers.clear();
		}
		current_frame_index = 0;
	}

	void FrameScheduler::createCommandResources(VulkanContext& context)
	{
		constexpr uint32 frames_in_flight = 2;
		VkCommandPoolCreateInfo pool_info{};
		pool_info.sType = VK_STRUCTURE_TYPE_COMMAND_POOL_CREATE_INFO;
		pool_info.flags = VK_COMMAND_POOL_CREATE_RESET_COMMAND_BUFFER_BIT;
		pool_info.queueFamilyIndex = context.graphics_queue_family_index;
		context.checkResult(vkCreateCommandPool(context.device, &pool_info, nullptr, &command_pool), "vkCreateCommandPool");
		VkCommandBufferAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
		allocation_info.commandPool = command_pool;
		allocation_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		allocation_info.commandBufferCount = frames_in_flight;
		command_buffers.resize(frames_in_flight);
		context.checkResult(vkAllocateCommandBuffers(context.device, &allocation_info, command_buffers.begin()),
			"vkAllocateCommandBuffers");
	}

	void FrameScheduler::createSynchronization(VulkanContext& context)
	{
		constexpr uint32 frames_in_flight = 2;
		VkSemaphoreCreateInfo semaphore_info{};
		semaphore_info.sType = VK_STRUCTURE_TYPE_SEMAPHORE_CREATE_INFO;
		VkFenceCreateInfo fence_info{};
		fence_info.sType = VK_STRUCTURE_TYPE_FENCE_CREATE_INFO;
		fence_info.flags = VK_FENCE_CREATE_SIGNALED_BIT;
		image_available_semaphores.resize(frames_in_flight);
		frame_fences.resize(frames_in_flight);
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			context.checkResult(vkCreateSemaphore(context.device, &semaphore_info, nullptr, &image_available_semaphores[index]),
				"vkCreateSemaphore");
			context.checkResult(vkCreateFence(context.device, &fence_info, nullptr, &frame_fences[index]), "vkCreateFence");
		}
	}

	void FrameScheduler::render(VulkanContext& context, Swapchain& swapchain, Window& window,
		FramePrepareCallback frame_prepare_callback, FrameRenderCallback frame_render_callback,
		SwapchainRebuildCallback swapchain_rebuild_callback)
	{
		if(!context.initialized)
		{
			formatFatalError("VulkanContext::render called before initialization");
		}
		const ivec2 framebuffer_size = window.getFramebufferSize();
		if(framebuffer_size.x <= 0 || framebuffer_size.y <= 0)
		{
			return;
		}
		const VkExtent2D extent = swapchain.getExtent();
		if(extent.width != static_cast<uint32>(framebuffer_size.x)
			|| extent.height != static_cast<uint32>(framebuffer_size.y))
		{
			swapchain.recreate(context, window, swapchain_rebuild_callback);
		}

		constexpr uint32 frames_in_flight = 2;
		VkFence& frame_fence = frame_fences[current_frame_index];
		VkSemaphore& image_available_semaphore = image_available_semaphores[current_frame_index];
		VkCommandBuffer& command_buffer = command_buffers[current_frame_index];
		VkResult wait_result;
		{
			const auto watcher = Watcher::create("vkWaitForFences");
			wait_result = vkWaitForFences(context.device, 1, &frame_fence, VK_TRUE, UINT64_MAX);
		}
		context.checkResult(wait_result, "vkWaitForFences");
		uint32 image_index = 0;
		VkResult acquire_result;
		{
			const auto watcher = Watcher::create("vkAcquireNextImageKHR");
			acquire_result = vkAcquireNextImageKHR(context.device, swapchain.getHandle(), UINT64_MAX,
				image_available_semaphore, VK_NULL_HANDLE, &image_index);
		}
		if(acquire_result == VK_ERROR_OUT_OF_DATE_KHR)
		{
			swapchain.recreate(context, window, swapchain_rebuild_callback);
			return;
		}
		if(acquire_result != VK_SUCCESS && acquire_result != VK_SUBOPTIMAL_KHR)
		{
			context.checkResult(acquire_result, "vkAcquireNextImageKHR");
		}

		context.checkResult(vkResetCommandBuffer(command_buffer, 0), "vkResetCommandBuffer");
		recordCommandBuffer(context, swapchain, command_buffer, image_index, frame_prepare_callback, frame_render_callback);
		context.checkResult(vkResetFences(context.device, 1, &frame_fence), "vkResetFences");
		const VkPipelineStageFlags wait_stage = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
		VkSubmitInfo submit_info{};
		submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submit_info.waitSemaphoreCount = 1;
		submit_info.pWaitSemaphores = &image_available_semaphore;
		submit_info.pWaitDstStageMask = &wait_stage;
		submit_info.commandBufferCount = 1;
		submit_info.pCommandBuffers = &command_buffer;
		submit_info.signalSemaphoreCount = 1;
		const VkSemaphore render_finished_semaphore = swapchain.getRenderFinishedSemaphore(image_index);
		submit_info.pSignalSemaphores = &render_finished_semaphore;
		VkResult submit_result;
		{
			const auto watcher = Watcher::create("vkQueueSubmit");
			submit_result = vkQueueSubmit(context.graphics_queue, 1, &submit_info, frame_fence);
		}
		context.checkResult(submit_result, "vkQueueSubmit");
		VkPresentInfoKHR present_info{};
		present_info.sType = VK_STRUCTURE_TYPE_PRESENT_INFO_KHR;
		present_info.waitSemaphoreCount = 1;
		present_info.pWaitSemaphores = &render_finished_semaphore;
		const VkSwapchainKHR swapchain_handle = swapchain.getHandle();
		present_info.swapchainCount = 1;
		present_info.pSwapchains = &swapchain_handle;
		present_info.pImageIndices = &image_index;
		VkResult present_result;
		{
			const auto watcher = Watcher::create("vkQueuePresentKHR");
			present_result = vkQueuePresentKHR(context.present_queue, &present_info);
		}
		current_frame_index = (current_frame_index + 1) % frames_in_flight;
		if(present_result == VK_ERROR_OUT_OF_DATE_KHR || present_result == VK_SUBOPTIMAL_KHR
			|| acquire_result == VK_SUBOPTIMAL_KHR)
		{
			swapchain.recreate(context, window, swapchain_rebuild_callback);
			return;
		}
		context.checkResult(present_result, "vkQueuePresentKHR");
	}

	void FrameScheduler::executeImmediateCommands(VulkanContext& context,
		void (*record_commands)(VkCommandBuffer, void*), void* user_data)
	{
		VkCommandBufferAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_ALLOCATE_INFO;
		allocation_info.commandPool = command_pool;
		allocation_info.level = VK_COMMAND_BUFFER_LEVEL_PRIMARY;
		allocation_info.commandBufferCount = 1;
		VkCommandBuffer command_buffer = VK_NULL_HANDLE;
		context.checkResult(vkAllocateCommandBuffers(context.device, &allocation_info, &command_buffer), "vkAllocateCommandBuffers");
		VkCommandBufferBeginInfo begin_info{};
		begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		begin_info.flags = VK_COMMAND_BUFFER_USAGE_ONE_TIME_SUBMIT_BIT;
		context.checkResult(vkBeginCommandBuffer(command_buffer, &begin_info), "vkBeginCommandBuffer");
		record_commands(command_buffer, user_data);
		context.checkResult(vkEndCommandBuffer(command_buffer), "vkEndCommandBuffer");
		VkSubmitInfo submit_info{};
		submit_info.sType = VK_STRUCTURE_TYPE_SUBMIT_INFO;
		submit_info.commandBufferCount = 1;
		submit_info.pCommandBuffers = &command_buffer;
		context.checkResult(vkQueueSubmit(context.graphics_queue, 1, &submit_info, VK_NULL_HANDLE), "vkQueueSubmit");
		context.checkResult(vkQueueWaitIdle(context.graphics_queue), "vkQueueWaitIdle");
		vkFreeCommandBuffers(context.device, command_pool, 1, &command_buffer);
	}

	void FrameScheduler::recordCommandBuffer(VulkanContext& context, Swapchain& swapchain,
		VkCommandBuffer command_buffer, uint32 image_index, FramePrepareCallback frame_prepare_callback,
		FrameRenderCallback frame_render_callback)
	{
		VkCommandBufferBeginInfo begin_info{};
		begin_info.sType = VK_STRUCTURE_TYPE_COMMAND_BUFFER_BEGIN_INFO;
		context.checkResult(vkBeginCommandBuffer(command_buffer, &begin_info), "vkBeginCommandBuffer");
		VkClearValue clear_value{};
		clear_value.color.float32[0] = 0.015f;
		clear_value.color.float32[1] = 0.025f;
		clear_value.color.float32[2] = 0.045f;
		clear_value.color.float32[3] = 1.0f;
		const VkExtent2D extent = swapchain.getExtent();
		VkRenderPassBeginInfo render_pass_info{};
		render_pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
		render_pass_info.renderPass = swapchain.getClearRenderPass();
		render_pass_info.framebuffer = swapchain.getFramebuffer(image_index);
		render_pass_info.renderArea.offset = {0, 0};
		render_pass_info.renderArea.extent = extent;
		render_pass_info.clearValueCount = 1;
		render_pass_info.pClearValues = &clear_value;
		if(frame_prepare_callback != nullptr)
		{
			frame_prepare_callback(command_buffer, extent, current_frame_index);
		}
		vkCmdBeginRenderPass(command_buffer, &render_pass_info, VK_SUBPASS_CONTENTS_INLINE);
		frame_render_callback(command_buffer, extent);
		vkCmdEndRenderPass(command_buffer);
		context.checkResult(vkEndCommandBuffer(command_buffer), "vkEndCommandBuffer");
	}

	uint32 FrameScheduler::getCurrentFrameIndex() const
	{
		return current_frame_index;
	}
}

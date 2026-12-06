#pragma once

#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	/** @brief Owns a sampled color image and a framebuffer for a render pass. */
	class RenderTarget
	{
	public:
		RenderTarget() = default;
		~RenderTarget();
		RenderTarget(const RenderTarget&) = delete;
		RenderTarget& operator=(const RenderTarget&) = delete;

		void init(VkFormat format);
		bool ensureExtent(const VkExtent2D& target_extent, VkFormat format, VkFilter filter);
		void shutdown();
		VkImageView getView() const;
		VkSampler getSampler() const;
		VkRenderPass getRenderPass() const;
		VkFramebuffer getFramebuffer() const;
		const VkExtent2D& getExtent() const;
		bool isInitialized() const;

	private:
		void createRenderPass(VkFormat format);
		void destroyImageResources();

		VkImage image = VK_NULL_HANDLE; 	/** Color image attached to the target framebuffer. */
		VkDeviceMemory memory = VK_NULL_HANDLE; 	/** Device-local allocation backing the color image. */
		VkImageView view = VK_NULL_HANDLE; 	/** View used by descriptors to sample the rendered image. */
		VkSampler sampler = VK_NULL_HANDLE; 	/** Sampler used when a later pass reads the target. */
		VkRenderPass render_pass = VK_NULL_HANDLE; 	/** Color-only pass compatible with the target framebuffer. */
		VkFramebuffer framebuffer = VK_NULL_HANDLE; 	/** Framebuffer attaching the target image view. */
		VkExtent2D extent = {}; 	/** Current target size in pixels. */
	};
}

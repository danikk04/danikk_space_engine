#pragma once

#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine::render
{
	/** @brief Owns a sampled Vulkan 2D image and its sampler. */
	class Texture2D
	{
	public:
		Texture2D();
		~Texture2D();
		Texture2D(const Texture2D&) = delete;
		Texture2D& operator=(const Texture2D&) = delete;
		Texture2D(Texture2D&& other) noexcept;
		Texture2D& operator=(Texture2D&& other) noexcept;

		void init(uint32 width, uint32 height, VkFormat format, const void* pixels, size_t byte_count,
			VkFilter filter, VkSamplerAddressMode address_mode = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE);
		void shutdown();
		VkImageView getView() const;
		VkSampler getSampler() const;
		uint32 getWidth() const;
		uint32 getHeight() const;
		VkFormat getFormat() const;

	private:
		VkDevice device; 			/** Logical device used to create and release the image resources. */
		VkImage image; 			/** Vulkan image containing the texture texels. */
		VkDeviceMemory memory; 		/** Device-local allocation bound to the image. */
		VkImageView view; 			/** Image view used by shader descriptors. */
		VkSampler sampler; 			/** Filtering and address modes used to sample the image. */
		uint32 width; 			/** Image width in texels. */
		uint32 height; 			/** Image height in texels. */
		VkFormat format; 			/** Pixel format used to create the image and view. */
	};
}

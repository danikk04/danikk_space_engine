#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine::render
{
	/** @brief Owns a sampled Vulkan 3D image and its sampler. */
	class Texture3D
	{
	public:
		Texture3D();
		~Texture3D();
		Texture3D(const Texture3D&) = delete;
		Texture3D& operator=(const Texture3D&) = delete;
		Texture3D(Texture3D&& other) noexcept;
		Texture3D& operator=(Texture3D&& other) noexcept;

		void init(uint32 width, uint32 height, uint32 depth, VkFormat format, VkFilter filter);
		void upload(const void* pixels, size_t byte_count);
		void uploadRegion(uint32 x, uint32 y, uint32 z, uint32 region_width, uint32 region_height,
			uint32 region_depth, const void* pixels, size_t byte_count);
		void releaseFrameUploads(uint32 frame_index);
		void recordUploadRegion(VkCommandBuffer command_buffer, uint32 frame_index, uint32 x, uint32 y,
			uint32 z, uint32 region_width, uint32 region_height, uint32 region_depth,
			const void* pixels, size_t byte_count);
		void shutdown();
		VkImageView getView() const;
		VkSampler getSampler() const;
		uint32 getWidth() const;
		uint32 getHeight() const;
		uint32 getDepth() const;
		VkFormat getFormat() const;

	private:
		VkDevice device; 			/** Logical device used to create and release the image resources. */
		VkImage image; 			/** Vulkan image containing the volume texels. */
		VkDeviceMemory memory; 		/** Device-local allocation bound to the image. */
		VkImageView view; 			/** 3D image view used by shader descriptors. */
		VkSampler sampler; 			/** Filtering and address modes used to sample the volume. */
		uint32 width; 			/** Volume width in texels. */
		uint32 height; 			/** Volume height in texels. */
		uint32 depth; 			/** Volume depth in texels. */
		VkFormat format; 			/** Pixel format used to create the image and view. */
		struct UploadAllocation
		{
			VkBuffer buffer; 		/** Staging buffer referenced by a pending frame command buffer. */
			VkDeviceMemory memory; 	/** Staging memory kept alive until its frame fence signals. */
		};
		danikk_framework::DynamicArray<UploadAllocation> frame_uploads[2]; 	/** Per-frame staging allocations awaiting safe release. */
	};
}

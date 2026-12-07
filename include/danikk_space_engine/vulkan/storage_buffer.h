#pragma once

#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	/// @brief Owns one host-visible Vulkan storage buffer and its memory allocation.
	class StorageBuffer
	{
	public:
		StorageBuffer() = default;
		~StorageBuffer();
		StorageBuffer(const StorageBuffer&) = delete;
		StorageBuffer& operator=(const StorageBuffer&) = delete;

		void init(VkDeviceSize byte_size);
		void upload(const void* data, VkDeviceSize byte_size);
		VkBuffer getBuffer() const;
		void shutdown();

	private:
		VkBuffer buffer = VK_NULL_HANDLE; ///< Storage buffer handle.
		VkDeviceMemory memory = VK_NULL_HANDLE; ///< Host-visible allocation backing the buffer.
	};
}

#pragma once

#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	/** @brief Owns one host-visible uniform buffer for each of the two in-flight frames. */
	class UniformBuffer
	{
	public:
		UniformBuffer() = default;
		~UniformBuffer();
		UniformBuffer(const UniformBuffer&) = delete;
		UniformBuffer& operator=(const UniformBuffer&) = delete;

		void init(VkDeviceSize byte_size);
		void upload(uint32 frame_index, const void* data, VkDeviceSize byte_size);
		VkBuffer getBuffer(uint32 frame_index) const;
		void shutdown();

	private:
		VkBuffer buffers[2] = {}; 	/** Per-frame uniform buffers. */
		VkDeviceMemory memories[2] = {}; 	/** Host-visible allocations backing each uniform buffer. */
	};
}

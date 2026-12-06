#pragma once

#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	/** @brief Owns a descriptor layout, pool, and one descriptor set for each in-flight frame. */
	class DescriptorSetCollection
	{
	public:
		DescriptorSetCollection() = default;
		~DescriptorSetCollection();
		DescriptorSetCollection(const DescriptorSetCollection&) = delete;
		DescriptorSetCollection& operator=(const DescriptorSetCollection&) = delete;

		void init(const VkDescriptorSetLayoutBinding* bindings, uint32 binding_count,
			const VkDescriptorPoolSize* pool_sizes, uint32 pool_size_count);
		void update(const VkWriteDescriptorSet* writes, uint32 write_count);
		VkDescriptorSetLayout getLayout() const;
		VkDescriptorSet getSet(uint32 frame_index) const;
		void shutdown();

	private:
		VkDescriptorSetLayout layout = VK_NULL_HANDLE; 	/** Layout shared by the per-frame descriptor sets. */
		VkDescriptorPool pool = VK_NULL_HANDLE; 	/** Allocator owning both descriptor sets. */
		VkDescriptorSet sets[2] = {}; 	/** Descriptor sets indexed by the in-flight frame. */
	};
}

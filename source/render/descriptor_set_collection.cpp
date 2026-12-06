#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/descriptor_set_collection.h>
#include <danikk_space_engine/render/vulkan_context.h>

namespace danikk_space_engine
{
	DescriptorSetCollection::~DescriptorSetCollection()
	{
		shutdown();
	}

	void DescriptorSetCollection::init(const VkDescriptorSetLayoutBinding* bindings, uint32 binding_count,
		const VkDescriptorPoolSize* pool_sizes, uint32 pool_size_count)
	{
		shutdown();
		VkDevice device = getVulkanContext().getDevice();
		VkDescriptorSetLayoutCreateInfo layout_info{};
		layout_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_LAYOUT_CREATE_INFO;
		layout_info.bindingCount = binding_count;
		layout_info.pBindings = bindings;
		VkResult result = vkCreateDescriptorSetLayout(device, &layout_info, nullptr, &layout);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create descriptor set layout: VkResult %", static_cast<int32>(result));
		}
		VkDescriptorPoolCreateInfo pool_info{};
		pool_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_POOL_CREATE_INFO;
		pool_info.maxSets = 2;
		pool_info.poolSizeCount = pool_size_count;
		pool_info.pPoolSizes = pool_sizes;
		result = vkCreateDescriptorPool(device, &pool_info, nullptr, &pool);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create descriptor pool: VkResult %", static_cast<int32>(result));
		}
		VkDescriptorSetLayout layouts[2] = {layout, layout};
		VkDescriptorSetAllocateInfo allocation_info{};
		allocation_info.sType = VK_STRUCTURE_TYPE_DESCRIPTOR_SET_ALLOCATE_INFO;
		allocation_info.descriptorPool = pool;
		allocation_info.descriptorSetCount = 2;
		allocation_info.pSetLayouts = layouts;
		result = vkAllocateDescriptorSets(device, &allocation_info, sets);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot allocate per-frame descriptor sets: VkResult %", static_cast<int32>(result));
		}
	}

	void DescriptorSetCollection::update(const VkWriteDescriptorSet* writes, uint32 write_count)
	{
		vkUpdateDescriptorSets(getVulkanContext().getDevice(), write_count, writes, 0, nullptr);
	}

	VkDescriptorSetLayout DescriptorSetCollection::getLayout() const
	{
		return layout;
	}

	VkDescriptorSet DescriptorSetCollection::getSet(uint32 frame_index) const
	{
		if(frame_index >= 2)
		{
			formatFatalError("Descriptor set frame index is out of range");
		}
		return sets[frame_index];
	}

	void DescriptorSetCollection::shutdown()
	{
		const VkDevice device = getVulkanContext().getDevice();
		if(pool != VK_NULL_HANDLE && device != VK_NULL_HANDLE)
		{
			vkDestroyDescriptorPool(device, pool, nullptr);
		}
		if(layout != VK_NULL_HANDLE && device != VK_NULL_HANDLE)
		{
			vkDestroyDescriptorSetLayout(device, layout, nullptr);
		}
		pool = VK_NULL_HANDLE;
		layout = VK_NULL_HANDLE;
		sets[0] = VK_NULL_HANDLE;
		sets[1] = VK_NULL_HANDLE;
	}
}

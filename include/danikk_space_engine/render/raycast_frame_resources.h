#pragma once

#include <span>

#include <danikk_space_engine/render/raycast_uniform_loader.h>
#include <danikk_space_engine/render/planet_bvh.h>
#include <danikk_space_engine/vulkan/descriptor_set_collection.h>
#include <danikk_space_engine/vulkan/storage_buffer.h>
#include <danikk_space_engine/vulkan/uniform_buffer.h>

namespace danikk_space_engine
{
	/// @brief Owns raycast descriptors and per-frame uniform and storage buffers.
	class RaycastFrameResources
	{
		static constexpr uint32 frames_in_flight = 2;
		static constexpr VkDeviceSize bvh_node_buffer_size_bytes = 128ull * 1024ull * 1024ull;
		enum : uint32
		{
			bvh_node_binding = 0,
			uniform_binding = 1,
			upscale_texture_binding = uniform_binding + 1,
			texture_lod_input_binding = upscale_texture_binding + 1,
			texture_lod_output_binding = texture_lod_input_binding + 1,
			descriptor_binding_count = texture_lod_output_binding + 1
		};
		struct FrameData
		{
			StorageBuffer texture_lod_level_buffer; ///< GPU result buffer for the shared procedural texture LOD.
			StorageBuffer bvh_node_buffer; ///< Unified four-way BVH with inline surface leaves.
			VkDeviceSize bvh_node_bytes = 0; ///< Number of bytes populated by the uploaded tree.
			uint64 bvh_revision = ~uint64(0); ///< Last uploaded node-buffer revision for this frame slot.
		};

		DescriptorSetCollection descriptor_sets; ///< Per-frame raycast and upscale descriptors.
		UniformBuffer uniform_buffer; ///< Camera and LOD uniform buffer for each in-flight frame.
		FrameData frame_data[frames_in_flight] = {}; ///< Storage buffers associated with each in-flight frame.

		void createDescriptors();
		void createFrameBuffers();
		void bindFrameBuffers(uint32 frame_index);

	public:
		static constexpr size_t getBvhNodeCapacity()
		{
			return bvh_node_buffer_size_bytes / sizeof(PlanetBvhNode);
		}

		void init();
		void shutdown();
		void updateTargetDescriptors(VkSampler sampler, VkImageView view);
		void uploadFrameData(uint32 frame_index, const PlanetRenderUniforms& uniforms,
			std::span<const PlanetBvhNode> nodes, uint64 bvh_revision);
		VkDescriptorSetLayout getLayout() const;
		VkDescriptorSet getSet(uint32 frame_index) const;
		VkBuffer getTextureLodLevelBuffer(uint32 frame_index) const;
	};
}

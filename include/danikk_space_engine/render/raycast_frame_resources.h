#pragma once

#include <span>

#include <danikk_space_engine/render/planet_lod_texture_atlas.h>
#include <danikk_space_engine/render/raycast_uniform_loader.h>
#include <danikk_space_engine/vulkan/descriptor_set_collection.h>
#include <danikk_space_engine/vulkan/storage_buffer.h>
#include <danikk_space_engine/vulkan/uniform_buffer.h>

namespace danikk_space_engine
{
	/// @brief Owns raycast descriptors and per-frame uniform and storage buffers.
	class RaycastFrameResources
	{
		static constexpr uint32 frames_in_flight = 2;
		enum : uint32
		{
			uniform_binding = 4,
			upscale_texture_binding = uniform_binding + 1,
			texture_lod_input_binding = upscale_texture_binding + 1,
			texture_lod_output_binding = texture_lod_input_binding + 1,
			lod_chunk_cache_binding = texture_lod_output_binding + 1,
			chunk_collision_mask_binding = lod_chunk_cache_binding + 1,
			descriptor_binding_count = chunk_collision_mask_binding + 1,
			sampled_image_binding_count = uniform_binding + 1
		};
		struct FrameData
		{
			StorageBuffer texture_lod_level_buffer; ///< GPU result buffer for the shared procedural texture LOD.
			StorageBuffer lod_chunk_cache_buffer; ///< GPU map from LOD windows to stable atlas slots.
			StorageBuffer chunk_collision_mask_buffer; ///< Empty-region bitsets indexed by stable cache slot.
		};

		DescriptorSetCollection descriptor_sets; ///< Per-frame raycast and upscale descriptors.
		UniformBuffer uniform_buffer; ///< Camera and LOD uniform buffer for each in-flight frame.
		FrameData frame_data[frames_in_flight] = {}; ///< Storage buffers associated with each in-flight frame.

		void createDescriptors();
		void createFrameBuffers();

	public:
		void init();
		void shutdown();
		void updateTargetDescriptors(VkSampler sampler, VkImageView view);
		void uploadFrameData(uint32 frame_index, const PlanetRenderUniforms& uniforms,
			std::span<const int32> chunk_cache_slots, std::span<const uint32> collision_mask_words);
		void updateFrameDescriptors(uint32 frame_index, const PlanetLodTextureAtlas& atlas,
			VkSampler target_sampler, VkImageView target_view);
		VkDescriptorSetLayout getLayout() const;
		VkDescriptorSet getSet(uint32 frame_index) const;
		VkBuffer getTextureLodLevelBuffer(uint32 frame_index) const;
	};
}

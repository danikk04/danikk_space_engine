#pragma once

#include <danikk_space_engine/render/planet_lod_texture_atlas.h>
#include <danikk_space_engine/render/planet_texture_lod_level_compute_pass.h>
#include <danikk_space_engine/render/raycast_frame_resources.h>
#include <danikk_space_engine/render/raycast_pass.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	/// @brief Coordinates planet LOD uploads, raycast resources, and per-frame raycasting.
	class RaycastRenderer
	{
		PlanetLodTextureAtlas lod_texture_atlas; ///< GPU atlases populated from the planet's LOD chunk cache.
		RaycastPass raycast_pass; ///< Graphics pipeline and reduced-resolution raycast target.
		RaycastFrameResources frame_resources; ///< Descriptors and frame-indexed GPU buffers.
		PlanetTextureLodLevelComputePass texture_lod_level_compute_pass; ///< Computes a shared texture LOD for the next frame.

		friend RaycastRenderer& getRaycastRenderer();
		RaycastRenderer() = default;
		RaycastRenderer(const RaycastRenderer&) = delete;
		RaycastRenderer& operator=(const RaycastRenderer&) = delete;

	public:
		void init();
		void shutdown();
		void prepareFrame(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index);
		void releasePipeline();
		void rebuildPipeline();
		bool isInitialized() const;
		VkImageView getTargetView() const;
		VkDescriptorSetLayout getDescriptorLayout() const;
		VkDescriptorSet getFrameDescriptorSet(uint32 frame_index) const;
		const Shader& getVertexShader() const;
	};

	RaycastRenderer& getRaycastRenderer();

}

#pragma once

#include <danikk_space_engine/vulkan/shader.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	/// @brief Computes a temporally smoothed, frame-wide procedural texture LOD from a 5x5 set of camera rays.
	class PlanetTextureLodLevelComputePass
	{
		Shader compute_shader; ///< Compute shader that casts focus rays and reduces their hit LODs.
		VkPipelineLayout pipeline_layout = VK_NULL_HANDLE; ///< Descriptor layout used by the compute pipeline.
		VkPipeline compute_pipeline = VK_NULL_HANDLE; ///< Compute pipeline that writes the next frame's shared texture LOD.

	public:
		PlanetTextureLodLevelComputePass() = default;
		~PlanetTextureLodLevelComputePass();
		PlanetTextureLodLevelComputePass(const PlanetTextureLodLevelComputePass&) = delete;
		PlanetTextureLodLevelComputePass& operator=(const PlanetTextureLodLevelComputePass&) = delete;

		void init(VkDescriptorSetLayout descriptor_layout);
		void shutdown();
		void releasePipeline();
		void rebuildPipeline(VkDescriptorSetLayout descriptor_layout);
		void record(VkCommandBuffer command_buffer, VkDescriptorSet descriptor_set, VkBuffer lod_result_buffer) const;
	};
}

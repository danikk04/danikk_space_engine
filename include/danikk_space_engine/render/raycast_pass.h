#pragma once

#include <danikk_space_engine/vulkan/graphics_pipeline.h>
#include <danikk_space_engine/vulkan/render_target.h>
#include <danikk_space_engine/vulkan/shader.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	/// @brief Owns and records the reduced-resolution planet raycast graphics pass.
	class RaycastPass
	{
		static constexpr uint32 framebuffer_scale = 4;
		Shader vertex_shader; ///< Fullscreen raycast vertex shader, also used by the upscale pipeline.
		Shader fragment_shader; ///< Planet scalar-field raycast fragment shader.
		GraphicsPipeline graphics_pipeline; ///< Pipeline for tracing the planet scalar field.
		RenderTarget render_target; ///< Reduced-resolution color target produced by the raycast pass.

		void initializePipeline(VkDescriptorSetLayout descriptor_layout);

	public:
		void init(VkDescriptorSetLayout descriptor_layout);
		void shutdown();
		bool ensureTarget(const VkExtent2D& framebuffer_extent);
		void record(VkCommandBuffer command_buffer, VkDescriptorSet descriptor_set, bool should_raycast) const;
		void releasePipeline();
		void rebuildPipeline(VkDescriptorSetLayout descriptor_layout);
		bool isInitialized() const;
		VkImageView getTargetView() const;
		VkSampler getTargetSampler() const;
		const VkExtent2D& getTargetExtent() const;
		const Shader& getVertexShader() const;
	};
}

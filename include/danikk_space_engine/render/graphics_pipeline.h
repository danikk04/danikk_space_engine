#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/render/shader.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine::render
{
	/** @brief Owns a graphics pipeline layout and pipeline for a compatible render pass. */
	class GraphicsPipeline
	{
	public:
		GraphicsPipeline();
		~GraphicsPipeline();
		GraphicsPipeline(const GraphicsPipeline&) = delete;
		GraphicsPipeline& operator=(const GraphicsPipeline&) = delete;

		void init(const Shader& vertex_shader, const Shader& fragment_shader,
			const VkVertexInputBindingDescription& vertex_binding, const VkVertexInputAttributeDescription* vertex_attributes,
			uint32 vertex_attribute_count);
		void shutdown();
		void bind(VkCommandBuffer command_buffer) const;
		bool isInitialized() const;

	private:
		VkDevice device;					/** Device used to create and destroy pipeline objects. */
		VkPipelineLayout layout;				/** Layout for descriptor sets and push constants used by the pipeline. */
		VkPipeline pipeline;					/** Immutable graphics pipeline state bound during drawing. */
	};
}

#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/render/graphics_pipeline.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/gui/system/data.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	struct GUIRenderVertex
	{
		vec3 position;
		vec2 uv;
		vec4 color;
	};

	struct GUIRenderBatch
	{
		uint32 atlas_index;
		uint32 first_vertex;
		uint32 vertex_count;
	};

	class GUIRenderer;
	GUIRenderer& getGUIRenderer();

	/** @brief Batches the visible GUI tree into a Vulkan draw for the current frame. */
	class GUIRenderer
	{
		struct FrameVertexBuffer
		{
			VkBuffer buffer = VK_NULL_HANDLE;
			VkDeviceMemory memory = VK_NULL_HANDLE;
			VkDeviceSize capacity = 0;
		};

		render::Shader vertex_shader;
		render::Shader fragment_shader;
		render::GraphicsPipeline graphics_pipeline;
		DynamicArray<GUIRenderVertex> vertices;
		DynamicArray<GUIRenderBatch> batches;
		Array<FrameVertexBuffer, 2> frame_vertex_buffers;
		VkDescriptorSetLayout descriptor_set_layout;
		VkDescriptorPool descriptor_pool;
		DynamicArray<VkDescriptorSet> descriptor_sets;

		friend GUIRenderer& getGUIRenderer();
		GUIRenderer();
		GUIRenderer(const GUIRenderer&) = delete;
		GUIRenderer& operator=(const GUIRenderer&) = delete;

		void createDescriptorSet();
		void initializePipeline();
		void ensureFrameVertexBuffer(uint32 frame_index, VkDeviceSize required_size);
		void collectElement(GUIElementId id, const VkExtent2D& extent);
		void appendQuad(const vec2& position_px, const vec2& size_px, const vec4& uv_rect, const vec4& color,
			uint32 atlas_index, const VkExtent2D& extent);
		void appendTextInternal(const String& text, const vec2& position_px, const vec2& size_px,
			const TextStyle& style, const VkExtent2D& extent);

	public:
		void init();
		void shutdown();
		void releasePipeline();
		void rebuildPipeline();
		void render(VkCommandBuffer command_buffer, const VkExtent2D& extent);
		void appendRectangle(const GUIRectangleData& rectangle, const vec2& position_px, const vec2& size_px);
		void appendText(const String& text, const vec2& position_px, const vec2& size_px, const TextStyle& style);
	};
}

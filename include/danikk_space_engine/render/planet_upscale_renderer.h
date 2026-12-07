#pragma once

#include <danikk_space_engine/vulkan/graphics_pipeline.h>
#include <danikk_space_engine/vulkan/shader.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	/// @brief Upscales the raycast target to the swapchain framebuffer.
	class PlanetUpscaleRenderer
	{
		Shader fragment_shader; ///< Fragment shader sampling the reduced-resolution raycast target.
		GraphicsPipeline graphics_pipeline; ///< Pipeline that enlarges the raycast image into the swapchain.

		void initializePipeline();

		friend PlanetUpscaleRenderer& getPlanetUpscaleRenderer();
		PlanetUpscaleRenderer() = default;
		PlanetUpscaleRenderer(const PlanetUpscaleRenderer&) = delete;
		PlanetUpscaleRenderer& operator=(const PlanetUpscaleRenderer&) = delete;

	public:
		void init();
		void shutdown();
		void render(VkCommandBuffer command_buffer, const VkExtent2D& extent);
		void releasePipeline();
		void rebuildPipeline();
	};

	PlanetUpscaleRenderer& getPlanetUpscaleRenderer();

}

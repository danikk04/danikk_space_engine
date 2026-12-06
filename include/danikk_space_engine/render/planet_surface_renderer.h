#pragma once

#include <danikk_space_engine/vulkan/graphics_pipeline.h>
#include <danikk_space_engine/vulkan/descriptor_set_collection.h>
#include <danikk_space_engine/vulkan/render_target.h>
#include <danikk_space_engine/vulkan/shader.h>
#include <danikk_space_engine/vulkan/texture_3d.h>
#include <danikk_space_engine/vulkan/uniform_buffer.h>
#include <danikk_space_engine/render/planet_texture_lod_level_compute_pass.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	class PlanetRenderSystem;

	struct PlanetRenderUniforms
	{
			glm::vec4 camera_right_tan_fov; ///< Camera-right vector and tangent of half vertical FOV.
			glm::vec4 camera_up_aspect; ///< Camera-up vector and framebuffer aspect ratio.
			glm::vec4 camera_front_max_distance; ///< Camera-forward vector and ray distance limit.
			glm::vec4 camera_position_radius; ///< Planet-local camera position and conservative terrain radius.
			glm::vec4 camera_altitude; ///< Camera altitude above the edited terrain surface.
			glm::vec4 lod_origin_step[8]; ///< Camera-relative origin and voxel step for each active LOD.
			glm::ivec4 lod_state; ///< Active LOD bit mask, active count, and reduced raycast dimensions.
	};

		/// @brief Owns Vulkan resources and records the planet surface render passes.
	class PlanetSurfaceRenderer
	{
			static constexpr uint32 frames_in_flight = 2;
			enum : uint32
			{
				uniform_binding = 3,
				upscale_texture_binding = uniform_binding + 1,
				texture_lod_input_binding = upscale_texture_binding + 1,
				texture_lod_output_binding = texture_lod_input_binding + 1,
				descriptor_binding_count = texture_lod_output_binding + 1,
				sampled_image_binding_count = uniform_binding + 1,
				framebuffer_scale = 4
			};

			Texture3D density_texture; ///< GPU density atlas sampled by the planet raycast.
			Texture3D material_texture; ///< GPU material-ID atlas sampled by the planet raycast.
			Texture3D gradient_texture; ///< GPU density-gradient atlas sampled by raycasting for surface normals.
			Shader vertex_shader; ///< Fullscreen vertex shader shared by the two passes.
			Shader fragment_shader; ///< Planet scalar-field raycast fragment shader.
			GraphicsPipeline graphics_pipeline; ///< Pipeline for the reduced-resolution planet raycast.
			Shader upscale_fragment_shader; ///< Fragment shader sampling the reduced-resolution target.
			GraphicsPipeline upscale_pipeline; ///< Pipeline that enlarges the raycast image into the swapchain.
			RenderTarget low_resolution_target; ///< Quarter-resolution color target used by both frame passes.
			DescriptorSetCollection descriptor_sets; ///< Per-frame descriptor layout, pool, and sets.
			UniformBuffer uniform_buffer; ///< Per-frame camera and LOD uniform buffers.
			PlanetTextureLodLevelComputePass texture_lod_level_compute_pass; ///< Computes one shared procedural-texture LOD for the next frame.
			VkBuffer texture_lod_level_buffers[frames_in_flight] = {}; ///< GPU LOD result buffer for each in-flight frame slot.
			VkDeviceMemory texture_lod_level_memories[frames_in_flight] = {}; ///< Host-visible allocations backing the per-frame LOD buffers.
			PlanetRenderUniforms frame_uniforms[frames_in_flight] = {}; ///< CPU mirrors uploaded to the uniform buffers.

		void createDescriptors();
		void createTextureLodLevelBuffer();
		void ensureLowResolutionTarget(const VkExtent2D& framebuffer_extent);
		void updateLowResolutionTargetDescriptors();
		void initializePipeline();
		void uploadPendingWindows(PlanetRenderSystem& planet_system, VkCommandBuffer command_buffer, uint32 frame_index);
		void updateUniforms(PlanetRenderSystem& planet_system, const VkExtent2D& framebuffer_extent,
			const VkExtent2D& raycast_extent);

		friend PlanetSurfaceRenderer& getPlanetSurfaceRenderer();
		PlanetSurfaceRenderer() = default;
		PlanetSurfaceRenderer(const PlanetSurfaceRenderer&) = delete;
		PlanetSurfaceRenderer& operator=(const PlanetSurfaceRenderer&) = delete;

		public:
			void init();
			void shutdown();
			void prepareFrame(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index);
			void render(VkCommandBuffer command_buffer, const VkExtent2D& extent);
			void releasePipeline();
			void rebuildPipeline();
	};

	PlanetSurfaceRenderer& getPlanetSurfaceRenderer();
}

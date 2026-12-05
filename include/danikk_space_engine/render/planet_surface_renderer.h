#pragma once

#include <danikk_space_engine/render/graphics_pipeline.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/render/texture_3d.h>
#include <danikk_space_engine/systems/material/data.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	class PlanetRenderSystem;

	namespace render
	{
		struct PlanetRenderUniforms
		{
			glm::vec4 camera_right_tan_fov; 	/** Camera-right vector and tangent of half vertical FOV. */
			glm::vec4 camera_up_aspect; 		/** Camera-up vector and framebuffer aspect ratio. */
			glm::vec4 camera_front_max_distance; 	/** Camera-forward vector and ray distance limit. */
			glm::vec4 camera_position_radius; 	/** Planet-local camera position and conservative terrain radius. */
			glm::vec4 camera_altitude; 		/** Camera altitude above the edited terrain surface. */
			glm::vec4 lod_origin_step[8]; 		/** Camera-relative origin and voxel step for each active LOD. */
			glm::ivec4 lod_state; 			/** Active LOD bit mask, active count, and reduced raycast dimensions. */
			glm::vec4 material_tints[default_materials::count]; 	/** Per-material RGB texture tints. */
		};

		/** @brief Owns Vulkan resources and records the planet surface render passes. */
		class PlanetSurfaceRenderer
		{
			static constexpr uint32 frames_in_flight = 2;

			struct LowResolutionTarget
			{
				VkImage image = VK_NULL_HANDLE;
				VkDeviceMemory memory = VK_NULL_HANDLE;
				VkImageView view = VK_NULL_HANDLE;
				VkSampler sampler = VK_NULL_HANDLE;
				VkRenderPass render_pass = VK_NULL_HANDLE;
				VkFramebuffer framebuffer = VK_NULL_HANDLE;
				VkExtent2D extent = {};
			};

			Texture3D density_texture; 	/** GPU density atlas sampled by the planet raycast. */
			Texture3D material_texture; 	/** GPU material-ID atlas sampled by the planet raycast. */
			Texture3D gradient_texture; 	/** GPU density-gradient atlas used for surface lighting. */
			Shader vertex_shader; 		/** Fullscreen vertex shader shared by the two passes. */
			Shader fragment_shader; 		/** Planet scalar-field raycast fragment shader. */
			GraphicsPipeline graphics_pipeline; 	/** Pipeline for the reduced-resolution planet raycast. */
			Shader upscale_fragment_shader; 	/** Fragment shader sampling the reduced-resolution target. */
			GraphicsPipeline upscale_pipeline; 	/** Pipeline that enlarges the raycast image into the swapchain. */
			LowResolutionTarget low_resolution_target; 	/** Quarter-resolution color target used by both frame passes. */
			VkDescriptorSetLayout descriptor_set_layout = VK_NULL_HANDLE; 	/** Bindings for LOD, material, and uniform resources. */
			VkDescriptorPool descriptor_pool = VK_NULL_HANDLE; 	/** Per-frame descriptor allocator. */
			VkDescriptorSet descriptor_sets[frames_in_flight] = {}; 	/** Descriptor sets for frames in flight. */
			VkBuffer uniform_buffers[frames_in_flight] = {}; 	/** Per-frame camera and LOD uniform buffers. */
			VkDeviceMemory uniform_memories[frames_in_flight] = {}; 	/** Allocations backing the uniform buffers. */
			PlanetRenderUniforms frame_uniforms[frames_in_flight] = {}; 	/** CPU mirrors uploaded to the uniform buffers. */

		void createDescriptors();
		void createUniformBuffers();
		void createLowResolutionRenderPass();
		void ensureLowResolutionTarget(const VkExtent2D& framebuffer_extent);
		void destroyLowResolutionTarget();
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
}

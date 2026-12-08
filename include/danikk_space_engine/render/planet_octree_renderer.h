#pragma once

#include <cstddef>

#include <danikk_space_engine/render/planet_octree_generator.h>
#include <danikk_space_engine/vulkan/descriptor_set_collection.h>
#include <danikk_space_engine/vulkan/graphics_pipeline.h>
#include <danikk_space_engine/vulkan/shader.h>
#include <danikk_space_engine/vulkan/storage_buffer.h>
#include <danikk_space_engine/vulkan/uniform_buffer.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	struct PlanetOctreeRenderUniforms
	{
		glm::vec3 camera_right;
		float camera_tan_half_vertical_fov;
		glm::vec3 camera_up;
		float camera_aspect_ratio;
		glm::vec3 camera_front;
		float ray_max_distance;
		glm::vec3 camera_position_relative_anchor;
		float root_half_extent;
		glm::vec3 root_center;
		int32 root_index;
		int32 node_count;
		int32 framebuffer_width;
		int32 framebuffer_height;
		float base_node_size;
		glm::vec3 texture_local_origin;
		int32 texture_tile_origin_x;
		int32 texture_tile_origin_y;
		int32 texture_tile_origin_z;
		int32 padding;
		int32 padding2;
	};

	static_assert(offsetof(PlanetOctreeRenderUniforms, camera_tan_half_vertical_fov) == 12);
	static_assert(offsetof(PlanetOctreeRenderUniforms, camera_up) == 16);
	static_assert(offsetof(PlanetOctreeRenderUniforms, camera_front) == 32);
	static_assert(offsetof(PlanetOctreeRenderUniforms, camera_position_relative_anchor) == 48);
	static_assert(offsetof(PlanetOctreeRenderUniforms, root_center) == 64);
	static_assert(offsetof(PlanetOctreeRenderUniforms, node_count) == 80);
	static_assert(offsetof(PlanetOctreeRenderUniforms, texture_local_origin) == 96);
	static_assert(offsetof(PlanetOctreeRenderUniforms, texture_tile_origin_x) == 108);
	static_assert(sizeof(PlanetOctreeRenderUniforms) == 128);

	/// @brief Uploads the generated sparse octree and raycasts it directly into the swapchain.
	class PlanetOctreeRenderer
	{
		static constexpr VkDeviceSize octree_buffer_size_bytes = 128ull * 1024ull * 1024ull;
		Shader vertex_shader;
		Shader fragment_shader;
		GraphicsPipeline graphics_pipeline;
		StorageBuffer octree_buffer;
		UniformBuffer uniform_buffer;
		DescriptorSetCollection descriptor_sets;
		uint64 uploaded_revision = UINT64_MAX;

		friend PlanetOctreeRenderer& getPlanetOctreeRenderer();
		PlanetOctreeRenderer() = default;
		PlanetOctreeRenderer(const PlanetOctreeRenderer&) = delete;
		PlanetOctreeRenderer& operator=(const PlanetOctreeRenderer&) = delete;

		void initializePipeline();
		void updateDescriptors();
		void uploadSnapshot(const PlanetOctreeSnapshot& snapshot);
		void loadFrameUniforms(uint32 frame_index, const VkExtent2D& extent,
			const PlanetOctreeSnapshot* snapshot);

	public:
		void init();
		void shutdown();
		void prepareFrame(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index);
		void render(VkCommandBuffer command_buffer, const VkExtent2D& extent);
		void releasePipeline();
		void rebuildPipeline();
	};

	PlanetOctreeRenderer& getPlanetOctreeRenderer();
}

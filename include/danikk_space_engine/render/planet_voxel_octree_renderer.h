#pragma once

#include <cstddef>

#include <danikk_space_engine/render/planet_voxel_octree_generator.h>
#include <danikk_space_engine/vulkan/descriptor_set_collection.h>
#include <danikk_space_engine/vulkan/graphics_pipeline.h>
#include <danikk_space_engine/vulkan/shader.h>
#include <danikk_space_engine/vulkan/storage_buffer.h>
#include <danikk_space_engine/vulkan/texture_3d.h>
#include <danikk_space_engine/vulkan/uniform_buffer.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	struct PlanetVoxelOctreeRenderUniforms
	{
		glm::vec3 camera_right;
		float camera_tan_half_vertical_fov;
		glm::vec3 camera_up;
		float camera_aspect_ratio;
		glm::vec3 camera_front;
		float voxel_size;
		glm::vec3 camera_position_relative_origin;
		float region_size;
		int32 framebuffer_width;
		int32 framebuffer_height;
		int32 node_count;
		int32 root_index;
		glm::ivec4 voxel_origin;
	};

	static_assert(sizeof(PlanetVoxelOctreeRenderUniforms) == 96);

	/// @brief Raycasts brick-octree LOD data and samples baked voxel colors without filtering.
	class PlanetVoxelOctreeRenderer
	{
		static constexpr VkDeviceSize node_buffer_size_bytes = 128ull * 1024ull * 1024ull;
		static constexpr uint32 atlas_extent = planet_voxel_octree_voxels_per_axis;

		Shader vertex_shader;
		Shader fragment_shader;
		GraphicsPipeline graphics_pipeline;
		StorageBuffer node_buffer;
		Texture3D material_atlas;
		UniformBuffer uniform_buffer;
		DescriptorSetCollection descriptor_sets;
		uint64 uploaded_revision = UINT64_MAX;

		friend PlanetVoxelOctreeRenderer& getPlanetVoxelOctreeRenderer();
		PlanetVoxelOctreeRenderer() = default;
		PlanetVoxelOctreeRenderer(const PlanetVoxelOctreeRenderer&) = delete;
		PlanetVoxelOctreeRenderer& operator=(const PlanetVoxelOctreeRenderer&) = delete;

		void initializePipeline();
		void updateDescriptors();
		void uploadSnapshot(const PlanetVoxelOctreeSnapshot& snapshot);
		void loadFrameUniforms(uint32 frame_index, const VkExtent2D& extent,
			const PlanetVoxelOctreeSnapshot* snapshot);

	public:
		void init();
		void shutdown();
		void prepareFrame(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index);
		void render(VkCommandBuffer command_buffer, const VkExtent2D& extent);
		void releasePipeline();
		void rebuildPipeline();
	};

	PlanetVoxelOctreeRenderer& getPlanetVoxelOctreeRenderer();
}

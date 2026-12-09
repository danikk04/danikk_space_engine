#pragma once

#include <cstddef>

#include <danikk_space_engine/render/planet_voxel_octree_generator.h>
#include <danikk_space_engine/vulkan/descriptor_set_collection.h>
#include <danikk_space_engine/vulkan/graphics_pipeline.h>
#include <danikk_space_engine/vulkan/shader.h>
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
		int32 lod_level;
		int32 padding[3];
		glm::ivec4 camera_chunk_coordinate_and_path_depth;
		glm::uvec4 camera_path_node_indices[2];
	};

	static_assert(sizeof(PlanetVoxelOctreeRenderUniforms) == 144);

	/// @brief Raycasts brick-octree LOD data and samples baked voxel colors without filtering.
	class PlanetVoxelOctreeRenderer
	{
		static constexpr uint32 atlas_extent = planet_voxel_octree_atlas_extent;
		static constexpr uint32 chunk_extent = planet_voxel_octree_chunk_voxels_per_axis;
		static constexpr uint32 chunks_per_atlas_axis = planet_voxel_octree_chunks_per_atlas_axis;
		static constexpr uint32 atlas_chunk_count = planet_voxel_octree_atlas_chunk_count;

		Shader vertex_shader;
		Shader fragment_shader;
		GraphicsPipeline graphics_pipeline;
		Texture3D branch_index_atlas;
		Texture3D voxel_atlas;
		UniformBuffer uniform_buffer;
		DescriptorSetCollection descriptor_sets;
		PlanetId uploaded_chunk_planet_ids[atlas_chunk_count]{};
		glm::dvec3 uploaded_chunk_origins[atlas_chunk_count]{};
		uint64 uploaded_chunk_revisions[atlas_chunk_count]{};
		uint64 uploaded_revision[2] = {UINT64_MAX, UINT64_MAX};
		uint64 uploaded_branch_index_revision = UINT64_MAX;

		friend PlanetVoxelOctreeRenderer& getPlanetVoxelOctreeRenderer();
		PlanetVoxelOctreeRenderer() = default;
		PlanetVoxelOctreeRenderer(const PlanetVoxelOctreeRenderer&) = delete;
		PlanetVoxelOctreeRenderer& operator=(const PlanetVoxelOctreeRenderer&) = delete;

		void initializePipeline();
		void updateDescriptors();
		void uploadSnapshot(const PlanetVoxelOctreeSnapshot& snapshot, VkCommandBuffer command_buffer, uint32 frame_index);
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

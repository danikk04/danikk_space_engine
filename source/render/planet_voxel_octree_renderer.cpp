#include <cmath>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/render/planet_voxel_octree_renderer.h>
#include <danikk_space_engine/render/planet_voxel_octree_storage.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>

namespace danikk_space_engine
{
	PlanetVoxelOctreeRenderer& getPlanetVoxelOctreeRenderer()
	{
		static PlanetVoxelOctreeRenderer renderer;
		return renderer;
	}

	void PlanetVoxelOctreeRenderer::init()
	{
		vertex_shader.init("shaders/planet_voxel_octree.vert.spv");
		fragment_shader.init("shaders/planet_voxel_octree.frag.spv");
		branch_index_atlas.init(planet_voxel_octree::index_atlas_extent,
			planet_voxel_octree::index_atlas_extent, planet_voxel_octree::index_atlas_extent,
			VK_FORMAT_R32_UINT, VK_FILTER_NEAREST);
		voxel_atlas.init(planet_voxel_octree::atlas_extent, planet_voxel_octree::atlas_extent, planet_voxel_octree::atlas_extent, VK_FORMAT_R8G8B8A8_UNORM, VK_FILTER_NEAREST);
		uniform_buffer.init(sizeof(PlanetVoxelOctreeRenderUniforms));
		VkDescriptorSetLayoutBinding bindings[3]{};
		bindings[0].binding = 0;
		bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		bindings[0].descriptorCount = 1;
		bindings[0].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		bindings[1].binding = 1;
		bindings[1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		bindings[1].descriptorCount = 1;
		bindings[1].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		bindings[2].binding = 2;
		bindings[2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		bindings[2].descriptorCount = 1;
		bindings[2].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		VkDescriptorPoolSize pool_sizes[2]{};
		pool_sizes[0] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 4};
		pool_sizes[1] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2};
		descriptor_sets.init(bindings, 3, pool_sizes, 2);
		updateDescriptors();
		initializePipeline();
	}

	void PlanetVoxelOctreeRenderer::shutdown()
	{
		graphics_pipeline.shutdown();
		descriptor_sets.shutdown();
		uniform_buffer.shutdown();
		branch_index_atlas.shutdown();
		voxel_atlas.shutdown();
		fragment_shader.shutdown();
		vertex_shader.shutdown();
		uploaded_revision[0] = UINT64_MAX;
		uploaded_revision[1] = UINT64_MAX;
		uploaded_branch_index_revision = UINT64_MAX;
		for(uint32 index = 0; index < planet_voxel_octree::atlas_chunk_count; ++index)
		{
			uploaded_chunk_planet_ids[index] = 0;
			uploaded_chunk_revisions[index] = UINT64_MAX;
		}
	}

	void PlanetVoxelOctreeRenderer::prepareFrame(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index)
	{
		PROFILER_WATCH();
		branch_index_atlas.releaseFrameUploads(frame_index);
		voxel_atlas.releaseFrameUploads(frame_index);
		PlanetVoxelOctreeGenerator& generator = getPlanetVoxelOctreeGenerator();
		std::unique_lock<std::mutex> storage_lock = generator.lockForFrameUpload();
		const auto snapshot = generator.getSnapshot();
		const bool is_current = snapshot != nullptr
			&& snapshot->planet_id == generator.getSelectedPlanetId();
		if(is_current && uploaded_revision[frame_index] != snapshot->revision)
		{
			uploadSnapshot(*snapshot, command_buffer, frame_index);
		}
		storage_lock.unlock();
		loadFrameUniforms(frame_index, extent, is_current ? snapshot.get() : nullptr);
	}

	void PlanetVoxelOctreeRenderer::render(VkCommandBuffer command_buffer, const VkExtent2D& extent)
	{
		PROFILER_WATCH();
		if(!graphics_pipeline.isInitialized() || extent.width == 0 || extent.height == 0)
		{
			return;
		}
		const VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width),
			static_cast<float>(extent.height), 0.0f, 1.0f};
		const VkRect2D scissor{{0, 0}, extent};
		vkCmdSetViewport(command_buffer, 0, 1, &viewport);
		vkCmdSetScissor(command_buffer, 0, 1, &scissor);
		graphics_pipeline.bind(command_buffer, descriptor_sets.getSet(getVulkanContext().getCurrentFrameIndex()));
		vkCmdDraw(command_buffer, 3, 1, 0, 0);
	}

	void PlanetVoxelOctreeRenderer::releasePipeline()
	{
		graphics_pipeline.shutdown();
	}

	void PlanetVoxelOctreeRenderer::rebuildPipeline()
	{
		initializePipeline();
	}

	void PlanetVoxelOctreeRenderer::initializePipeline()
	{
		VkVertexInputBindingDescription vertex_binding{};
		vertex_binding.binding = 0;
		vertex_binding.stride = 0;
		vertex_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
		const VkDescriptorSetLayout descriptor_layout = descriptor_sets.getLayout();
		graphics_pipeline.init(vertex_shader, fragment_shader, vertex_binding, nullptr, 0,
			&descriptor_layout, 1, false);
	}

	void PlanetVoxelOctreeRenderer::updateDescriptors()
	{
		VkDescriptorImageInfo branch_index_image_info{branch_index_atlas.getSampler(), branch_index_atlas.getView(),
			VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		VkDescriptorImageInfo voxel_image_info{voxel_atlas.getSampler(), voxel_atlas.getView(),
			VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		VkDescriptorBufferInfo uniform_infos[2]{};
		VkWriteDescriptorSet writes[6]{};
		for(uint32 frame = 0; frame < 2; ++frame)
		{
			uniform_infos[frame] = {uniform_buffer.getBuffer(frame), 0, sizeof(PlanetVoxelOctreeRenderUniforms)};
			writes[frame * 3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[frame * 3].dstSet = descriptor_sets.getSet(frame);
			writes[frame * 3].dstBinding = 0;
			writes[frame * 3].descriptorCount = 1;
			writes[frame * 3].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[frame * 3].pImageInfo = &branch_index_image_info;
			writes[frame * 3 + 1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[frame * 3 + 1].dstSet = descriptor_sets.getSet(frame);
			writes[frame * 3 + 1].dstBinding = 1;
			writes[frame * 3 + 1].descriptorCount = 1;
			writes[frame * 3 + 1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[frame * 3 + 1].pImageInfo = &voxel_image_info;
			writes[frame * 3 + 2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[frame * 3 + 2].dstSet = descriptor_sets.getSet(frame);
			writes[frame * 3 + 2].dstBinding = 2;
			writes[frame * 3 + 2].descriptorCount = 1;
			writes[frame * 3 + 2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
			writes[frame * 3 + 2].pBufferInfo = &uniform_infos[frame];
		}
		descriptor_sets.update(writes, 6);
	}

	void PlanetVoxelOctreeRenderer::uploadSnapshot(const PlanetVoxelOctreeSnapshot& snapshot,
		VkCommandBuffer command_buffer, uint32 frame_index)
	{
		if(snapshot.branch_index_revision != uploaded_branch_index_revision)
		{
			if(snapshot.branch_index_atlas_data.empty() || snapshot.branch_index_atlas_depth == 0
				|| snapshot.branch_index_atlas_depth > planet_voxel_octree::index_atlas_extent)
			{
				formatFatalError("Planet voxel octree snapshot has invalid branch index atlas data");
			}
			branch_index_atlas.recordUploadRegion(command_buffer, frame_index, 0, 0, 0,
				planet_voxel_octree::index_atlas_extent, planet_voxel_octree::index_atlas_extent,
				snapshot.branch_index_atlas_depth, snapshot.branch_index_atlas_data.data(),
				snapshot.branch_index_atlas_data.size() * sizeof(uint32));
			uploaded_branch_index_revision = snapshot.branch_index_revision;
		}
		PlanetVoxelOctreeStorage& storage = getPlanetVoxelOctreeStorage();
		for(size_t snapshot_chunk_index = 0; snapshot_chunk_index < snapshot.chunk_indices.size();
			++snapshot_chunk_index)
		{
			const uint32 atlas_chunk_index = snapshot.chunk_indices[snapshot_chunk_index];
			const PlanetVoxelOctreeChunkData& chunk = storage.getChunk(atlas_chunk_index);
			if(atlas_chunk_index >= planet_voxel_octree::atlas_chunk_count)
			{
				formatFatalError("Planet voxel chunk has an invalid atlas slot");
			}
			if(uploaded_chunk_planet_ids[atlas_chunk_index] == snapshot.planet_id
				&& uploaded_chunk_revisions[atlas_chunk_index] == chunk.content_revision)
			{
				continue;
			}
			const uint32 atlas_x = atlas_chunk_index % planet_voxel_octree::chunks_per_atlas_axis;
			const uint32 atlas_y = (atlas_chunk_index / planet_voxel_octree::chunks_per_atlas_axis) % planet_voxel_octree::chunks_per_atlas_axis;
			const uint32 atlas_z = atlas_chunk_index / (planet_voxel_octree::chunks_per_atlas_axis * planet_voxel_octree::chunks_per_atlas_axis);
			uint8 voxel_upload_data[planet_voxel_octree::chunk_voxel_count
				* planet_voxel_octree::gpu_voxel_byte_count];
			for(size_t voxel_index = 0; voxel_index < planet_voxel_octree::chunk_voxel_count; ++voxel_index)
			{
				const PlanetVoxelOctreeVoxel& voxel = chunk.voxel_data[voxel_index];
				const size_t byte_offset = voxel_index * planet_voxel_octree::gpu_voxel_byte_count;
				voxel_upload_data[byte_offset] = voxel.red;
				voxel_upload_data[byte_offset + 1] = voxel.green;
				voxel_upload_data[byte_offset + 2] = voxel.blue;
				voxel_upload_data[byte_offset + 3] = voxel.material_id;
			}
			voxel_atlas.recordUploadRegion(command_buffer, frame_index,
				atlas_x * planet_voxel_octree::chunk_voxels_per_axis, atlas_y * planet_voxel_octree::chunk_voxels_per_axis, atlas_z * planet_voxel_octree::chunk_voxels_per_axis,
				planet_voxel_octree::chunk_voxels_per_axis, planet_voxel_octree::chunk_voxels_per_axis, planet_voxel_octree::chunk_voxels_per_axis, voxel_upload_data,
				planet_voxel_octree::chunk_voxel_count * planet_voxel_octree::gpu_voxel_byte_count);
			uploaded_chunk_planet_ids[atlas_chunk_index] = snapshot.planet_id;
			uploaded_chunk_revisions[atlas_chunk_index] = chunk.content_revision;
		}
		uploaded_revision[frame_index] = snapshot.revision;
	}

	void PlanetVoxelOctreeRenderer::loadFrameUniforms(uint32 frame_index, const VkExtent2D& extent,
		const PlanetVoxelOctreeSnapshot* snapshot)
	{
		PlanetVoxelOctreeRenderUniforms uniforms{};
		uniforms.camera_tan_half_vertical_fov = 1.0f;
		uniforms.camera_aspect_ratio = extent.width / static_cast<float>(glm::max(1u, extent.height));
		uniforms.voxel_size = static_cast<float>(planet_voxel_octree::voxel_size);
		uniforms.region_size = static_cast<float>(planet_voxel_octree::window_voxels_per_axis) * uniforms.voxel_size;
		uniforms.framebuffer_width = static_cast<int32>(extent.width);
		uniforms.framebuffer_height = static_cast<int32>(extent.height);
		uniforms.node_count = 0;
		uniforms.root_index = -1;
		uniforms.lod_level = 0;
		uniforms.camera_chunk_coordinate_and_path_depth = glm::ivec4(0, 0, 0, 0);
		uniforms.camera_path_node_indices[0] = glm::uvec4(planet_voxel_octree::invalid_index);
		uniforms.camera_path_node_indices[1] = glm::uvec4(planet_voxel_octree::invalid_index);
		if(snapshot != nullptr)
		{
			const PlanetData& planet = getPlanetSystem().getPlanet(snapshot->planet_id);
			const WorldBody& planet_body = getWorldBodySystem().getWorldBody(planet.world_body_id);
			CameraSystem& camera = getCameraSystem();
			const WorldBody& camera_body = getWorldBodySystem().getWorldBody(camera.getWorldBodyId());
			const glm::dquat world_to_planet = glm::conjugate(planet_body.rotation);
			uniforms.camera_right = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getRight()));
			uniforms.camera_up = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getUp()));
			uniforms.camera_front = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getFront()));
			uniforms.camera_tan_half_vertical_fov = std::tan(glm::radians(camera.vertical_fov_degrees) * 0.5f);
			const glm::dvec3 local_camera = world_to_planet * (camera.getWorldPosition() - planet_body.position);
			const glm::dvec3 camera_position_relative_origin = local_camera - snapshot->origin;
			uniforms.camera_position_relative_origin = glm::vec3(camera_position_relative_origin);
			uniforms.lod_level = static_cast<int32>(snapshot->lod_level);
			uniforms.node_count = static_cast<int32>(snapshot->nodes.size());
			uniforms.root_index = 0;
			if(glm::all(glm::greaterThanEqual(camera_position_relative_origin, glm::dvec3(0.0)))
				&& glm::all(glm::lessThan(camera_position_relative_origin, glm::dvec3(uniforms.region_size))))
			{
				const glm::ivec3 camera_voxel = glm::ivec3(glm::floor(
					camera_position_relative_origin / static_cast<double>(uniforms.voxel_size)));
				const glm::ivec3 camera_chunk = camera_voxel / static_cast<int32>(planet_voxel_octree::chunk_voxels_per_axis);
				uniforms.camera_chunk_coordinate_and_path_depth = glm::ivec4(camera_chunk, 0);
				uint32 node_index = static_cast<uint32>(uniforms.root_index);
				for(int32 path_index = 0; path_index < static_cast<int32>(planet_voxel_octree::chunk_tree_levels - 1);
					++path_index)
				{
					const int32 bit = static_cast<int32>((planet_voxel_octree::chunk_tree_levels - 1
						- static_cast<uint32>(path_index)) * 2);
					const uint32 child_index = (static_cast<uint32>(camera_chunk.x >> bit) & 3u)
						| ((static_cast<uint32>(camera_chunk.y >> bit) & 3u) << 2u)
						| ((static_cast<uint32>(camera_chunk.z >> bit) & 3u) << 4u);
					const uint32 child = snapshot->nodes[node_index].child_indices[child_index];
					if(child == planet_voxel_octree::invalid_index
						|| (child & planet_voxel_octree::leaf_index_bit) != 0
						|| child >= snapshot->nodes.size())
					{
						break;
					}
					uniforms.camera_path_node_indices[path_index / 4][path_index % 4] = child;
					node_index = child;
					++uniforms.camera_chunk_coordinate_and_path_depth.w;
				}
			}
		}
		uniform_buffer.upload(frame_index, &uniforms, sizeof(uniforms));
	}
}

#include <cmath>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_voxel_octree_renderer.h>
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
		node_buffer.init(node_buffer_size_bytes);
		material_atlas.init(atlas_extent, atlas_extent, atlas_extent, VK_FORMAT_R8_UINT, VK_FILTER_NEAREST);
		uniform_buffer.init(sizeof(PlanetVoxelOctreeRenderUniforms));
		VkDescriptorSetLayoutBinding bindings[3]{};
		bindings[0].binding = 0;
		bindings[0].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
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
		VkDescriptorPoolSize pool_sizes[3]{};
		pool_sizes[0] = {VK_DESCRIPTOR_TYPE_STORAGE_BUFFER, 2};
		pool_sizes[1] = {VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER, 2};
		pool_sizes[2] = {VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER, 2};
		descriptor_sets.init(bindings, 3, pool_sizes, 3);
		updateDescriptors();
		initializePipeline();
	}

	void PlanetVoxelOctreeRenderer::shutdown()
	{
		graphics_pipeline.shutdown();
		descriptor_sets.shutdown();
		uniform_buffer.shutdown();
		material_atlas.shutdown();
		node_buffer.shutdown();
		fragment_shader.shutdown();
		vertex_shader.shutdown();
		uploaded_revision = UINT64_MAX;
	}

	void PlanetVoxelOctreeRenderer::prepareFrame(VkCommandBuffer, const VkExtent2D& extent, uint32 frame_index)
	{
		const auto snapshot = getPlanetVoxelOctreeGenerator().getSnapshot();
		const bool is_current = snapshot != nullptr
			&& snapshot->planet_id == getPlanetVoxelOctreeGenerator().getSelectedPlanetId();
		if(is_current && uploaded_revision != snapshot->revision)
		{
			uploadSnapshot(*snapshot);
		}
		loadFrameUniforms(frame_index, extent, is_current ? snapshot.get() : nullptr);
	}

	void PlanetVoxelOctreeRenderer::render(VkCommandBuffer command_buffer, const VkExtent2D& extent)
	{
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
		VkDescriptorBufferInfo node_info{node_buffer.getBuffer(), 0, node_buffer_size_bytes};
		VkDescriptorImageInfo image_info{material_atlas.getSampler(), material_atlas.getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		VkDescriptorBufferInfo uniform_infos[2]{};
		VkWriteDescriptorSet writes[6]{};
		for(uint32 frame = 0; frame < 2; ++frame)
		{
			uniform_infos[frame] = {uniform_buffer.getBuffer(frame), 0, sizeof(PlanetVoxelOctreeRenderUniforms)};
			writes[frame * 3].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[frame * 3].dstSet = descriptor_sets.getSet(frame);
			writes[frame * 3].dstBinding = 0;
			writes[frame * 3].descriptorCount = 1;
			writes[frame * 3].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
			writes[frame * 3].pBufferInfo = &node_info;
			writes[frame * 3 + 1].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[frame * 3 + 1].dstSet = descriptor_sets.getSet(frame);
			writes[frame * 3 + 1].dstBinding = 1;
			writes[frame * 3 + 1].descriptorCount = 1;
			writes[frame * 3 + 1].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[frame * 3 + 1].pImageInfo = &image_info;
			writes[frame * 3 + 2].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[frame * 3 + 2].dstSet = descriptor_sets.getSet(frame);
			writes[frame * 3 + 2].dstBinding = 2;
			writes[frame * 3 + 2].descriptorCount = 1;
			writes[frame * 3 + 2].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
			writes[frame * 3 + 2].pBufferInfo = &uniform_infos[frame];
		}
		descriptor_sets.update(writes, 6);
	}

	void PlanetVoxelOctreeRenderer::uploadSnapshot(const PlanetVoxelOctreeSnapshot& snapshot)
	{
		const VkDeviceSize node_bytes = snapshot.nodes.size() * sizeof(PlanetVoxelOctreeNode);
		if(node_bytes > node_buffer_size_bytes || snapshot.atlas_materials.size() != atlas_extent * atlas_extent * atlas_extent)
		{
			formatFatalError("Planet voxel octree snapshot exceeds its fixed node buffer or has an invalid atlas size");
		}
		getVulkanContext().waitIdle();
		node_buffer.upload(snapshot.nodes.data(), node_bytes);
		material_atlas.upload(snapshot.atlas_materials.data(), snapshot.atlas_materials.size());
		uploaded_revision = snapshot.revision;
	}

	void PlanetVoxelOctreeRenderer::loadFrameUniforms(uint32 frame_index, const VkExtent2D& extent,
		const PlanetVoxelOctreeSnapshot* snapshot)
	{
		PlanetVoxelOctreeRenderUniforms uniforms{};
		uniforms.camera_tan_half_vertical_fov = 1.0f;
		uniforms.camera_aspect_ratio = extent.width / static_cast<float>(glm::max(1u, extent.height));
		uniforms.voxel_size = 0.5f;
		uniforms.region_size = 128.0f;
		uniforms.framebuffer_width = static_cast<int32>(extent.width);
		uniforms.framebuffer_height = static_cast<int32>(extent.height);
		uniforms.node_count = static_cast<int32>(planet_voxel_octree_node_count);
		uniforms.root_index = -1;
		uniforms.voxel_origin = glm::ivec4(0);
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
			uniforms.camera_position_relative_origin = glm::vec3(local_camera - snapshot->origin);
			uniforms.voxel_origin = glm::ivec4(glm::ivec3(glm::round(snapshot->origin / 0.5)), 0);
			uniforms.root_index = 0;
		}
		uniform_buffer.upload(frame_index, &uniforms, sizeof(uniforms));
	}
}

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstring>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/vulkan/vulkan_context.h>
#include <danikk_space_engine/render/planet_surface_renderer.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/material/system.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/planet_render/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	PlanetSurfaceRenderer& getPlanetSurfaceRenderer()
	{
		static PlanetSurfaceRenderer renderer;
		return renderer;
	}

	void PlanetSurfaceRenderer::init()
	{
		if(graphics_pipeline.isInitialized())
		{
			formatFatalError("PlanetSurfaceRenderer is already initialized");
		}
		const uint32 atlas_edge = PlanetRenderSystem::chunk_cache_slots_per_axis * PlanetRenderSystem::chunk_texture_size;
		terrain_density_texture.init(atlas_edge, atlas_edge, atlas_edge, VK_FORMAT_R32_SFLOAT, VK_FILTER_LINEAR);
		fluid_density_texture.init(atlas_edge, atlas_edge, atlas_edge, VK_FORMAT_R32_SFLOAT, VK_FILTER_LINEAR);
		material_texture.init(atlas_edge, atlas_edge, atlas_edge, VK_FORMAT_R8_UINT, VK_FILTER_NEAREST);
		gradient_texture.init(atlas_edge, atlas_edge, atlas_edge, VK_FORMAT_R32G32B32A32_SFLOAT, VK_FILTER_LINEAR);
		createTextureLodLevelBuffer();
		createLodChunkCacheBuffers();
		vertex_shader.init("shaders/planet_surface.vert.spv");
		fragment_shader.init("shaders/planet_surface.frag.spv");
		upscale_fragment_shader.init("shaders/planet_upscale.frag.spv");
		low_resolution_target.init(VK_FORMAT_R8G8B8A8_UNORM);
		createDescriptors();
		uniform_buffer.init(sizeof(PlanetRenderUniforms));
		texture_lod_level_compute_pass.init(descriptor_sets.getLayout());
		initializePipeline();
	}

	void PlanetSurfaceRenderer::shutdown()
	{
		graphics_pipeline.shutdown();
		upscale_pipeline.shutdown();
		texture_lod_level_compute_pass.shutdown();
		vertex_shader.shutdown();
		fragment_shader.shutdown();
		upscale_fragment_shader.shutdown();
		low_resolution_target.shutdown();
		uniform_buffer.shutdown();
		descriptor_sets.shutdown();
		terrain_density_texture.shutdown();
		fluid_density_texture.shutdown();
		material_texture.shutdown();
		gradient_texture.shutdown();
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			if(lod_chunk_cache_buffers[index] != VK_NULL_HANDLE)
			{
				vkDestroyBuffer(getVulkanContext().getDevice(), lod_chunk_cache_buffers[index], nullptr);
				lod_chunk_cache_buffers[index] = VK_NULL_HANDLE;
			}
			if(lod_chunk_cache_memories[index] != VK_NULL_HANDLE)
			{
				vkFreeMemory(getVulkanContext().getDevice(), lod_chunk_cache_memories[index], nullptr);
				lod_chunk_cache_memories[index] = VK_NULL_HANDLE;
			}
			if(texture_lod_level_buffers[index] != VK_NULL_HANDLE)
			{
				vkDestroyBuffer(getVulkanContext().getDevice(), texture_lod_level_buffers[index], nullptr);
				texture_lod_level_buffers[index] = VK_NULL_HANDLE;
			}
			if(texture_lod_level_memories[index] != VK_NULL_HANDLE)
			{
				vkFreeMemory(getVulkanContext().getDevice(), texture_lod_level_memories[index], nullptr);
				texture_lod_level_memories[index] = VK_NULL_HANDLE;
			}
		}
	}
	void PlanetSurfaceRenderer::createDescriptors()
	{
		if(!getMaterialSystem().isLoaded() || getMaterialSystem().getMaterialCount() != default_materials::count)
		{
			formatFatalError("PlanetRenderSystem requires a loaded material catalog");
		}
		VkDescriptorSetLayoutBinding bindings[descriptor_binding_count]{};
		for(uint32 index = 0; index < uniform_binding; ++index)
		{
			bindings[index].binding = index;
			bindings[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			bindings[index].descriptorCount = 1;
			bindings[index].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
		}
		bindings[uniform_binding].binding = uniform_binding;
		bindings[uniform_binding].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		bindings[uniform_binding].descriptorCount = 1;
		bindings[uniform_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
		bindings[upscale_texture_binding].binding = upscale_texture_binding;
		bindings[upscale_texture_binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		bindings[upscale_texture_binding].descriptorCount = 1;
		bindings[upscale_texture_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT;
		bindings[texture_lod_input_binding].binding = texture_lod_input_binding;
		bindings[texture_lod_input_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[texture_lod_input_binding].descriptorCount = 1;
		bindings[texture_lod_input_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
		bindings[texture_lod_output_binding].binding = texture_lod_output_binding;
		bindings[texture_lod_output_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[texture_lod_output_binding].descriptorCount = 1;
		bindings[texture_lod_output_binding].stageFlags = VK_SHADER_STAGE_COMPUTE_BIT;
		bindings[lod_chunk_cache_binding].binding = lod_chunk_cache_binding;
		bindings[lod_chunk_cache_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		bindings[lod_chunk_cache_binding].descriptorCount = 1;
		bindings[lod_chunk_cache_binding].stageFlags = VK_SHADER_STAGE_FRAGMENT_BIT | VK_SHADER_STAGE_COMPUTE_BIT;
		VkDescriptorPoolSize pool_sizes[3]{};
		pool_sizes[0].type = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		pool_sizes[0].descriptorCount = frames_in_flight * sampled_image_binding_count;
		pool_sizes[1].type = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		pool_sizes[1].descriptorCount = frames_in_flight;
		pool_sizes[2].type = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		pool_sizes[2].descriptorCount = frames_in_flight * 3;
		descriptor_sets.init(bindings, descriptor_binding_count, pool_sizes, 3);
	}

	void PlanetSurfaceRenderer::createTextureLodLevelBuffer()
	{
		const VkDevice device = getVulkanContext().getDevice();
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			VkBufferCreateInfo buffer_info{};
			buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
			buffer_info.size = sizeof(float) * 4;
			buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
			buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
			VkResult result = vkCreateBuffer(device, &buffer_info, nullptr, &texture_lod_level_buffers[index]);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot create planet texture LOD level buffer: VkResult %", static_cast<int32>(result));
			}
			VkMemoryRequirements requirements{};
			vkGetBufferMemoryRequirements(device, texture_lod_level_buffers[index], &requirements);
			VkMemoryAllocateInfo allocation_info{};
			allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
			allocation_info.allocationSize = requirements.size;
			allocation_info.memoryTypeIndex = getVulkanContext().findMemoryType(requirements.memoryTypeBits,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
			result = vkAllocateMemory(device, &allocation_info, nullptr, &texture_lod_level_memories[index]);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot allocate planet texture LOD level memory: VkResult %", static_cast<int32>(result));
			}
			result = vkBindBufferMemory(device, texture_lod_level_buffers[index], texture_lod_level_memories[index], 0);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot bind planet texture LOD level memory: VkResult %", static_cast<int32>(result));
			}
			float initial_values[4] = {};
			void* mapped_data = nullptr;
			result = vkMapMemory(device, texture_lod_level_memories[index], 0, sizeof(initial_values), 0, &mapped_data);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot map planet texture LOD level memory: VkResult %", static_cast<int32>(result));
			}
			std::memcpy(mapped_data, initial_values, sizeof(initial_values));
			vkUnmapMemory(device, texture_lod_level_memories[index]);
		}
	}

	void PlanetSurfaceRenderer::createLodChunkCacheBuffers()
	{
		const VkDevice device = getVulkanContext().getDevice();
		const VkDeviceSize buffer_size = sizeof(int32) * PlanetRenderSystem::lod_count * 27;
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			VkBufferCreateInfo buffer_info{};
			buffer_info.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
			buffer_info.size = buffer_size;
			buffer_info.usage = VK_BUFFER_USAGE_STORAGE_BUFFER_BIT;
			buffer_info.sharingMode = VK_SHARING_MODE_EXCLUSIVE;
			VkResult result = vkCreateBuffer(device, &buffer_info, nullptr, &lod_chunk_cache_buffers[index]);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot create planet LOD chunk-cache buffer: VkResult %", static_cast<int32>(result));
			}
			VkMemoryRequirements requirements{};
			vkGetBufferMemoryRequirements(device, lod_chunk_cache_buffers[index], &requirements);
			VkMemoryAllocateInfo allocation_info{};
			allocation_info.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
			allocation_info.allocationSize = requirements.size;
			allocation_info.memoryTypeIndex = getVulkanContext().findMemoryType(requirements.memoryTypeBits,
				VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT);
			result = vkAllocateMemory(device, &allocation_info, nullptr, &lod_chunk_cache_memories[index]);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot allocate planet LOD chunk-cache memory: VkResult %", static_cast<int32>(result));
			}
			result = vkBindBufferMemory(device, lod_chunk_cache_buffers[index], lod_chunk_cache_memories[index], 0);
			if(result != VK_SUCCESS)
			{
				formatFatalError("Cannot bind planet LOD chunk-cache buffer: VkResult %", static_cast<int32>(result));
			}
		}
	}

	void PlanetSurfaceRenderer::ensureLowResolutionTarget(const VkExtent2D& framebuffer_extent)
	{
		const VkExtent2D target_extent{
			glm::max(1u, framebuffer_extent.width / framebuffer_scale + (framebuffer_extent.width % framebuffer_scale != 0)),
			glm::max(1u, framebuffer_extent.height / framebuffer_scale + (framebuffer_extent.height % framebuffer_scale != 0))
		};
		if(low_resolution_target.ensureExtent(target_extent, VK_FORMAT_R8G8B8A8_UNORM, VK_FILTER_LINEAR))
		{
			updateLowResolutionTargetDescriptors();
		}
	}

	void PlanetSurfaceRenderer::updateLowResolutionTargetDescriptors()
	{
		VkDescriptorImageInfo image_info{
			low_resolution_target.getSampler(),
			low_resolution_target.getView(),
			VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
		};
		VkWriteDescriptorSet writes[frames_in_flight]{};
		for(uint32 index = 0; index < frames_in_flight; ++index)
		{
			writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[index].dstSet = descriptor_sets.getSet(index);
			writes[index].dstBinding = upscale_texture_binding;
			writes[index].descriptorCount = 1;
			writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[index].pImageInfo = &image_info;
		}
		descriptor_sets.update(writes, frames_in_flight);
	}

	void PlanetSurfaceRenderer::initializePipeline()
	{
		VkVertexInputBindingDescription vertex_binding{};
		vertex_binding.binding = 0;
		vertex_binding.stride = 0;
		vertex_binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;
		const VkDescriptorSetLayout descriptor_layout = descriptor_sets.getLayout();
		graphics_pipeline.init(vertex_shader, fragment_shader, vertex_binding, nullptr, 0,
			&descriptor_layout, 1, false, low_resolution_target.getRenderPass());
		upscale_pipeline.init(vertex_shader, upscale_fragment_shader, vertex_binding, nullptr, 0,
			&descriptor_layout, 1, false);
	}

	void PlanetSurfaceRenderer::releasePipeline()
	{
		graphics_pipeline.shutdown();
		upscale_pipeline.shutdown();
		texture_lod_level_compute_pass.releasePipeline();
	}

	void PlanetSurfaceRenderer::rebuildPipeline()
	{
		initializePipeline();
		texture_lod_level_compute_pass.rebuildPipeline(descriptor_sets.getLayout());
	}

	void PlanetSurfaceRenderer::uploadPendingChunks(PlanetRenderSystem& planet_system, VkCommandBuffer command_buffer, uint32 frame_index)
	{
		constexpr size_t chunk_sample_count = PlanetRenderSystem::chunk_texture_size
			* PlanetRenderSystem::chunk_texture_size * PlanetRenderSystem::chunk_texture_size;
		uint32 uploaded_chunk_count = 0;
		for(size_t slot = 0; slot < planet_system.lod_cache_entries.size()
			&& uploaded_chunk_count < PlanetRenderSystem::max_chunk_uploads_per_frame; ++slot)
		{
			PlanetRenderSystem::LodCacheEntry& entry = planet_system.lod_cache_entries[slot];
			if(entry.key.planet_id == 0 || entry.terrain_density.size() == 0)
			{
				continue;
			}
			if(entry.terrain_density.size() != chunk_sample_count || entry.fluid_density.size() != chunk_sample_count
				|| entry.materials.size() != chunk_sample_count || entry.gradient.size() != chunk_sample_count)
			{
				planet_system.removeLodCacheEntry(slot);
				continue;
			}
			const uint32 atlas_slot = static_cast<uint32>(slot);
			const uint32 x = (atlas_slot % PlanetRenderSystem::chunk_cache_slots_per_axis) * PlanetRenderSystem::chunk_texture_size;
			const uint32 y = ((atlas_slot / PlanetRenderSystem::chunk_cache_slots_per_axis)
				% PlanetRenderSystem::chunk_cache_slots_per_axis) * PlanetRenderSystem::chunk_texture_size;
			const uint32 z = (atlas_slot / (PlanetRenderSystem::chunk_cache_slots_per_axis
				* PlanetRenderSystem::chunk_cache_slots_per_axis)) * PlanetRenderSystem::chunk_texture_size;
			terrain_density_texture.recordUploadRegion(command_buffer, frame_index, x, y, z,
				PlanetRenderSystem::chunk_texture_size, PlanetRenderSystem::chunk_texture_size,
				PlanetRenderSystem::chunk_texture_size, entry.terrain_density.data(), entry.terrain_density.size() * sizeof(float));
			fluid_density_texture.recordUploadRegion(command_buffer, frame_index, x, y, z,
				PlanetRenderSystem::chunk_texture_size, PlanetRenderSystem::chunk_texture_size,
				PlanetRenderSystem::chunk_texture_size, entry.fluid_density.data(), entry.fluid_density.size() * sizeof(float));
			material_texture.recordUploadRegion(command_buffer, frame_index, x, y, z,
				PlanetRenderSystem::chunk_texture_size, PlanetRenderSystem::chunk_texture_size,
				PlanetRenderSystem::chunk_texture_size, entry.materials.data(), entry.materials.size() * sizeof(uint8));
			gradient_texture.recordUploadRegion(command_buffer, frame_index, x, y, z,
				PlanetRenderSystem::chunk_texture_size, PlanetRenderSystem::chunk_texture_size,
				PlanetRenderSystem::chunk_texture_size, entry.gradient.data(), entry.gradient.size() * sizeof(glm::vec4));
			entry.terrain_density.resize(0);
			entry.fluid_density.resize(0);
			entry.materials.resize(0);
			entry.gradient.resize(0);
			++uploaded_chunk_count;
		}
		for(uint32 lod_index = 0; lod_index < PlanetRenderSystem::lod_count; ++lod_index)
		{
			PlanetRenderSystem::LodWindow& lod = planet_system.lod_windows[lod_index];
			if(!lod.replacement_upload_pending)
			{
				continue;
			}
			const int expected_lod = planet_system.sampled_base_lod + static_cast<int>(lod_index);
			if(lod.replacement_planet_id != planet_system.sampled_planet_id
				|| lod.replacement_lod_level != expected_lod
				|| lod.replacement_origin != PlanetRenderSystem::lodOrigin(expected_lod,
					planet_system.sampled_camera_position, PlanetRenderSystem::block_samples))
			{
				lod.replacement_upload_pending = false;
				lod.replacement_lod_level = -1;
				continue;
			}
			bool all_chunks_ready = true;
			bool cache_entry_missing = false;
			bool has_positive_density = false;
			int32 chunk_index = 0;
			int32 resolved_chunk_slots[27];
			for(uint32 chunk_z = 0; chunk_z < PlanetRenderSystem::blocks_per_axis; ++chunk_z)
			{
				for(uint32 chunk_y = 0; chunk_y < PlanetRenderSystem::blocks_per_axis; ++chunk_y)
				{
					for(uint32 chunk_x = 0; chunk_x < PlanetRenderSystem::blocks_per_axis; ++chunk_x, ++chunk_index)
					{
						const PlanetRenderSystem::LodCacheKey key = PlanetRenderSystem::makeChunkCacheKey(
							lod.replacement_planet_id, expected_lod, lod.replacement_origin, chunk_x, chunk_y, chunk_z);
						const auto found = planet_system.lod_cache_index.find(key);
						if(found == planet_system.lod_cache_index.end()
							|| planet_system.lod_cache_entries[found->second].terrain_revision != lod.replacement_terrain_revision)
						{
							cache_entry_missing = true;
							all_chunks_ready = false;
							continue;
						}
						PlanetRenderSystem::LodCacheEntry& entry = planet_system.lod_cache_entries[found->second];
						all_chunks_ready &= entry.terrain_density.size() == 0;
						has_positive_density |= entry.has_positive_density;
						resolved_chunk_slots[chunk_index] = static_cast<int32>(found->second);
					}
				}
			}
			if(cache_entry_missing)
			{
				lod.replacement_upload_pending = false;
				lod.replacement_lod_level = -1;
				continue;
			}
			if(!all_chunks_ready)
			{
				continue;
			}
			std::memcpy(lod.chunk_cache_slots, resolved_chunk_slots, sizeof(resolved_chunk_slots));
			lod.origin = lod.replacement_origin;
			lod.lod_level = lod.replacement_lod_level;
			lod.planet_id = lod.replacement_planet_id;
			lod.terrain_revision = lod.replacement_terrain_revision;
			lod.has_positive_density = has_positive_density;
			lod.ready = true;
			lod.replacement_upload_pending = false;
		}
	}

	void PlanetSurfaceRenderer::prepareFrame(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index)
	{
		PlanetRenderSystem& planet_system = getPlanetRenderSystem();
		terrain_density_texture.releaseFrameUploads(frame_index);
		fluid_density_texture.releaseFrameUploads(frame_index);
		material_texture.releaseFrameUploads(frame_index);
		gradient_texture.releaseFrameUploads(frame_index);
		uploadPendingChunks(planet_system, command_buffer, frame_index);
		ensureLowResolutionTarget(extent);
		bool has_ready_lod = false;
		for(uint32 index = 0; index < PlanetRenderSystem::lod_count; ++index)
		{
			const PlanetRenderSystem::LodWindow& lod = planet_system.lod_windows[index];
			has_ready_lod |= lod.ready && lod.planet_id == planet_system.sampled_planet_id
				&& lod.lod_level == planet_system.sampled_base_lod + static_cast<int>(index);
		}
		if(planet_system.has_render_target && planet_system.sampled_planet_id != 0 && has_ready_lod)
		{
			updateUniforms(planet_system, extent, low_resolution_target.getExtent());
		}
		VkClearValue clear_value{};
		clear_value.color.float32[0] = 0.01f;
		clear_value.color.float32[1] = 0.02f;
		clear_value.color.float32[2] = 0.04f;
		clear_value.color.float32[3] = 1.0f;
		VkRenderPassBeginInfo render_pass_info{};
		render_pass_info.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
		render_pass_info.renderPass = low_resolution_target.getRenderPass();
		render_pass_info.framebuffer = low_resolution_target.getFramebuffer();
		render_pass_info.renderArea.offset = {0, 0};
		render_pass_info.renderArea.extent = low_resolution_target.getExtent();
		render_pass_info.clearValueCount = 1;
		render_pass_info.pClearValues = &clear_value;
		vkCmdBeginRenderPass(command_buffer, &render_pass_info, VK_SUBPASS_CONTENTS_INLINE);
		if(graphics_pipeline.isInitialized() && planet_system.has_render_target && planet_system.sampled_planet_id != 0 && has_ready_lod)
		{
			const VkExtent2D& target_extent = low_resolution_target.getExtent();
			const VkViewport viewport{0.0f, 0.0f, static_cast<float>(target_extent.width),
				static_cast<float>(target_extent.height), 0.0f, 1.0f};
			const VkRect2D scissor{{0, 0}, target_extent};
			vkCmdSetViewport(command_buffer, 0, 1, &viewport);
			vkCmdSetScissor(command_buffer, 0, 1, &scissor);
			graphics_pipeline.bind(command_buffer, descriptor_sets.getSet(frame_index));
			vkCmdDraw(command_buffer, 3, 1, 0, 0);
		}
		vkCmdEndRenderPass(command_buffer);
		if(graphics_pipeline.isInitialized() && planet_system.has_render_target && planet_system.sampled_planet_id != 0 && has_ready_lod)
		{
			texture_lod_level_compute_pass.record(command_buffer, descriptor_sets.getSet(frame_index),
				texture_lod_level_buffers[frame_index]);
		}
	}

	void PlanetSurfaceRenderer::updateUniforms(PlanetRenderSystem& planet_system, const VkExtent2D& framebuffer_extent, const VkExtent2D& raycast_extent)
	{
		const uint32 frame_index = getVulkanContext().getCurrentFrameIndex();
		PlanetRenderUniforms& uniforms = frame_uniforms[frame_index];
		uniforms = {};
		CameraSystem& camera = getCameraSystem();
		const WorldBody& planet_body = getWorldBodySystem().getWorldBody(getPlanetSystem().getPlanet(planet_system.sampled_planet_id).world_body_id);
		const WorldBody& camera_body = getWorldBodySystem().getWorldBody(camera.getWorldBodyId());
		const glm::dquat world_to_planet = glm::conjugate(planet_body.rotation);
		const glm::vec3 right = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getRight()));
		const glm::vec3 up = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getUp()));
		const glm::vec3 front = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getFront()));
		const double camera_height = planet_system.sampled_camera_height;
		constexpr double base_voxel_step = 1.0;
		const PlanetSettings& settings = getPlanetSystem().getPlanetSettings(getPlanetSystem().getPlanet(planet_system.sampled_planet_id).settings_id);
		const double relief = settings.maximum_terrain_relief * settings.radius / settings.terrain_noise_reference_radius;
		double outer_radius = settings.radius + relief;
		const PlanetData& planet = getPlanetSystem().getPlanet(planet_system.sampled_planet_id);
		for(PlanetTerrainEditId edit_id : planet.terrain_edits.ids)
		{
			if(planet.terrain_edits.records.isOccupied(edit_id))
			{
				outer_radius = glm::max(outer_radius,
					planet.terrain_edits.records[edit_id].getMaximumRadiusFromOrigin(1.0));
			}
		}
		const double lod_limit = 40.0 * std::ldexp(base_voxel_step,
			planet_system.sampled_base_lod + static_cast<int>(PlanetRenderSystem::lod_count) - 1);
		uniforms.camera_right_tan_fov = glm::vec4(right, std::tan(glm::radians(camera.vertical_fov_degrees) * 0.5f));
		uniforms.camera_up_aspect = glm::vec4(up,
			framebuffer_extent.width / static_cast<float>(glm::max(1u, framebuffer_extent.height)));
		uniforms.camera_front_max_distance = glm::vec4(front, static_cast<float>(lod_limit));
		uniforms.camera_position_radius = glm::vec4(glm::vec3(planet_system.sampled_camera_position), static_cast<float>(outer_radius));
		const double camera_radius = glm::length(planet_system.sampled_camera_position);
		const glm::dvec3 radial_up = camera_radius > 0.0
			? planet_system.sampled_camera_position / camera_radius : glm::dvec3(0.0, 1.0, 0.0);
		uniforms.camera_radial_height = glm::vec4(glm::vec3(radial_up),
			static_cast<float>(camera_radius - outer_radius));
		const glm::dvec3 material_origin = planet_system.sampled_camera_position
			- glm::floor(planet_system.sampled_camera_position / 32.0) * 32.0;
		uniforms.camera_altitude = glm::vec4(static_cast<float>(camera_height), glm::vec3(material_origin));
		int mask = 0;
		int minimum_active_lod = -1;
		int32 chunk_cache_slots[PlanetRenderSystem::lod_count * 27];
		for(int32& slot : chunk_cache_slots)
		{
			slot = -1;
		}
		for(uint32 index = 0; index < PlanetRenderSystem::lod_count; ++index)
		{
			const PlanetRenderSystem::LodWindow& lod = planet_system.lod_windows[index];
			const double step = std::ldexp(base_voxel_step, planet_system.sampled_base_lod + static_cast<int>(index));
			const glm::dvec3 relative_origin = lod.origin - planet_system.sampled_camera_position;
			uniforms.lod_origin_step[index] = glm::vec4(glm::vec3(relative_origin), static_cast<float>(step));
			if(lod.ready && lod.planet_id == planet_system.sampled_planet_id
				&& lod.lod_level == planet_system.sampled_base_lod + static_cast<int>(index)
				&& lod.has_positive_density)
			{
				mask |= (1 << index);
				if(minimum_active_lod < 0)
				{
					minimum_active_lod = static_cast<int>(index);
				}
				std::memcpy(&chunk_cache_slots[index * 27], lod.chunk_cache_slots, sizeof(lod.chunk_cache_slots));
			}
		}
		uniforms.active_lod_mask = mask;
		uniforms.minimum_active_lod = minimum_active_lod;
		uniforms.raycast_width = raycast_extent.width;
		uniforms.raycast_height = raycast_extent.height;
		uniform_buffer.upload(frame_index, &uniforms, sizeof(PlanetRenderUniforms));
		void* chunk_cache_data = nullptr;
		VkResult map_result = vkMapMemory(getVulkanContext().getDevice(), lod_chunk_cache_memories[frame_index],
			0, sizeof(chunk_cache_slots), 0, &chunk_cache_data);
		if(map_result != VK_SUCCESS)
		{
			formatFatalError("Cannot map planet LOD chunk-cache memory: VkResult %", static_cast<int32>(map_result));
		}
		std::memcpy(chunk_cache_data, chunk_cache_slots, sizeof(chunk_cache_slots));
		vkUnmapMemory(getVulkanContext().getDevice(), lod_chunk_cache_memories[frame_index]);

		VkDescriptorImageInfo image_infos[sampled_image_binding_count]{};
		image_infos[0] = {terrain_density_texture.getSampler(), terrain_density_texture.getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[1] = {material_texture.getSampler(), material_texture.getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[2] = {gradient_texture.getSampler(), gradient_texture.getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[3] = {fluid_density_texture.getSampler(), fluid_density_texture.getView(), VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		image_infos[uniform_binding] = {low_resolution_target.getSampler(), low_resolution_target.getView(),
			VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL};
		VkDescriptorBufferInfo buffer_info{uniform_buffer.getBuffer(frame_index), 0, sizeof(PlanetRenderUniforms)};
		const uint32 previous_frame_index = (frame_index + frames_in_flight - 1) % frames_in_flight;
		VkDescriptorBufferInfo texture_lod_input_info{texture_lod_level_buffers[previous_frame_index], 0, sizeof(float) * 4};
		VkDescriptorBufferInfo texture_lod_output_info{texture_lod_level_buffers[frame_index], 0, sizeof(float) * 4};
		VkDescriptorBufferInfo lod_chunk_cache_info{lod_chunk_cache_buffers[frame_index], 0, sizeof(chunk_cache_slots)};
		VkWriteDescriptorSet writes[descriptor_binding_count]{};
		for(uint32 index = 0; index < uniform_binding; ++index)
		{
			writes[index].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
			writes[index].dstSet = descriptor_sets.getSet(frame_index);
			writes[index].dstBinding = index;
			writes[index].descriptorCount = 1;
			writes[index].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
			writes[index].pImageInfo = &image_infos[index];
		}
		writes[uniform_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[uniform_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[uniform_binding].dstBinding = uniform_binding;
		writes[uniform_binding].descriptorCount = 1;
		writes[uniform_binding].descriptorType = VK_DESCRIPTOR_TYPE_UNIFORM_BUFFER;
		writes[uniform_binding].pBufferInfo = &buffer_info;
		writes[upscale_texture_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[upscale_texture_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[upscale_texture_binding].dstBinding = upscale_texture_binding;
		writes[upscale_texture_binding].descriptorCount = 1;
		writes[upscale_texture_binding].descriptorType = VK_DESCRIPTOR_TYPE_COMBINED_IMAGE_SAMPLER;
		writes[upscale_texture_binding].pImageInfo = &image_infos[uniform_binding];
		writes[texture_lod_input_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[texture_lod_input_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[texture_lod_input_binding].dstBinding = texture_lod_input_binding;
		writes[texture_lod_input_binding].descriptorCount = 1;
		writes[texture_lod_input_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		writes[texture_lod_input_binding].pBufferInfo = &texture_lod_input_info;
		writes[texture_lod_output_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[texture_lod_output_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[texture_lod_output_binding].dstBinding = texture_lod_output_binding;
		writes[texture_lod_output_binding].descriptorCount = 1;
		writes[texture_lod_output_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		writes[texture_lod_output_binding].pBufferInfo = &texture_lod_output_info;
		writes[lod_chunk_cache_binding].sType = VK_STRUCTURE_TYPE_WRITE_DESCRIPTOR_SET;
		writes[lod_chunk_cache_binding].dstSet = descriptor_sets.getSet(frame_index);
		writes[lod_chunk_cache_binding].dstBinding = lod_chunk_cache_binding;
		writes[lod_chunk_cache_binding].descriptorCount = 1;
		writes[lod_chunk_cache_binding].descriptorType = VK_DESCRIPTOR_TYPE_STORAGE_BUFFER;
		writes[lod_chunk_cache_binding].pBufferInfo = &lod_chunk_cache_info;
		descriptor_sets.update(writes, descriptor_binding_count);
	}

	void PlanetSurfaceRenderer::render(VkCommandBuffer command_buffer, const VkExtent2D& extent)
	{
		if(!upscale_pipeline.isInitialized() || low_resolution_target.getView() == VK_NULL_HANDLE
			|| extent.width == 0 || extent.height == 0)
		{
			return;
		}
		const VkViewport viewport{0.0f, 0.0f, static_cast<float>(extent.width), static_cast<float>(extent.height), 0.0f, 1.0f};
		const VkRect2D scissor{{0, 0}, extent};
		vkCmdSetViewport(command_buffer, 0, 1, &viewport);
		vkCmdSetScissor(command_buffer, 0, 1, &scissor);
		const uint32 frame_index = getVulkanContext().getCurrentFrameIndex();
		upscale_pipeline.bind(command_buffer, descriptor_sets.getSet(frame_index));
		vkCmdDraw(command_buffer, 3, 1, 0, 0);
	}
}

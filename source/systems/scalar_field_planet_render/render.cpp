#include <danikk_space_engine/core/window.h>
#include "internal.h"
#include <glad/glad.h>

#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	using namespace scalar_field_planet_render_internal;

	namespace
	{
		double terrainRayDistance(const PlanetData& planet, const PlanetSettings& settings, const glm::dvec3& camera_position)
		{
			// Allow for the procedural height range on both sides of the nominal sphere.
			const double relief = terrainReliefBound(settings);
			const double inner_radius = glm::max(0.0, settings.radius - relief);
			double outer_radius = glm::max(settings.radius, settings.core_radius) + relief;
			for(PlanetTerrainEditId id : planet.terrain_edits.ids)
			{
				if(planet.terrain_edits.records.isOccupied(id))
				{
					outer_radius = glm::max(outer_radius, planet.terrain_edits.records[id].getMaximumRadiusFromOrigin(1.0));
				}
			}
			const double camera_radius = glm::length(camera_position);
			const double camera_to_horizon = std::sqrt(glm::max(0.0, camera_radius - inner_radius) * (camera_radius + inner_radius));
			const double horizon_to_outer_surface = std::sqrt((outer_radius - inner_radius) * (outer_radius + inner_radius));
			return glm::min(camera_radius + outer_radius, camera_to_horizon + horizon_to_outer_surface);
		}

		int reclaimDetailSlot(DynamicArray<uint32>& entries, const glm::dvec3& center, const glm::dvec3& block)
		{
			const double distance = detailDistance(block - center);
			for(int shell = detail_radius; shell > distance; --shell)
			{
				for(int z = -shell; z <= shell; ++z)
				{
					for(int y = -shell; y <= shell; ++y)
					{
						for(int x = -shell; x <= shell; ++x)
						{
							const glm::dvec3 offset(x, y, z);
							if(detailDistance(offset) != shell)
							{
								continue;
							}
							uint32& entry = entries[detailIndex(center + offset)];
							if(detailHasSlot(entry) && !detailIsDirty(entry))
							{
								const int slot = detailSlot(entry);
								entry = detail_deferred;
								return slot;
							}
						}
					}
				}
			}
			return -1;
		}

		void configureTerrainFramebuffer(uint32 framebuffer, uint32 color_texture, const glm::ivec2& size, uint32 water_texture = 0)
		{
			glTextureParameteri(color_texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTextureParameteri(color_texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glNamedFramebufferTexture(framebuffer, GL_COLOR_ATTACHMENT0, color_texture, 0);
			if(water_texture != 0)
			{
				glTextureParameteri(water_texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
				glTextureParameteri(water_texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
				glNamedFramebufferTexture(framebuffer, GL_COLOR_ATTACHMENT1, water_texture, 0);
				constexpr GLenum attachments[] = {GL_COLOR_ATTACHMENT0, GL_COLOR_ATTACHMENT1};
				glNamedFramebufferDrawBuffers(framebuffer, 2, attachments);
			}
			else
			{
				glNamedFramebufferDrawBuffer(framebuffer, GL_COLOR_ATTACHMENT0);
			}
			const GLenum status = glCheckNamedFramebufferStatus(framebuffer, GL_DRAW_FRAMEBUFFER);
			if(status != GL_FRAMEBUFFER_COMPLETE)
			{
				danikk_space_engine::formatFatalError("Scalar field terrain framebuffer incomplete: % (%, %)", status, size.x, size.y);
			}
		}
	}

	void ScalarFieldPlanetRenderSystem::resizeTerrainFramebuffer(const glm::ivec2& size)
	{
		if(terrain_framebuffer_size == size)
		{
			return;
		}
		releaseTerrainFramebuffer();
		glCreateFramebuffers(1, &local_terrain_framebuffer);
		glCreateFramebuffers(1, &resolved_terrain_framebuffer);
		glCreateTextures(GL_TEXTURE_2D, 1, &terrain_hit_color_texture);
		glCreateTextures(GL_TEXTURE_2D, 1, &water_hit_texture);
		glCreateTextures(GL_TEXTURE_2D, 1, &terrain_resolved_color_texture);
		glCreateTextures(GL_TEXTURE_2D, 1, &terrain_depth_texture);
		// Local hits store shaded RGB and a linear hit distance in alpha. The resolve pass
		// writes opaque terrain depth before the transparent water composite.
		glTextureStorage2D(terrain_hit_color_texture, 1, GL_RGBA32F, size.x, size.y);
		glTextureStorage2D(water_hit_texture, 1, GL_RG32F, size.x, size.y);
		glTextureStorage2D(terrain_resolved_color_texture, 1, GL_RGBA8, size.x, size.y);
		glTextureStorage2D(terrain_depth_texture, 1, GL_DEPTH_COMPONENT24, size.x, size.y);
		glTextureParameteri(terrain_depth_texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTextureParameteri(terrain_depth_texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glNamedFramebufferTexture(resolved_terrain_framebuffer, GL_DEPTH_ATTACHMENT, terrain_depth_texture, 0);
		configureTerrainFramebuffer(local_terrain_framebuffer, terrain_hit_color_texture, size, water_hit_texture);
		configureTerrainFramebuffer(resolved_terrain_framebuffer, terrain_resolved_color_texture, size);
		terrain_framebuffer_size = size;
	}

	void ScalarFieldPlanetRenderSystem::releaseTerrainFramebuffer()
	{
		if(resolved_terrain_framebuffer == 0)
		{
			return;
		}
		glDeleteFramebuffers(1, &local_terrain_framebuffer);
		glDeleteFramebuffers(1, &resolved_terrain_framebuffer);
		glDeleteTextures(1, &terrain_hit_color_texture);
		glDeleteTextures(1, &water_hit_texture);
		glDeleteTextures(1, &terrain_resolved_color_texture);
		glDeleteTextures(1, &terrain_depth_texture);
		local_terrain_framebuffer = 0;
		resolved_terrain_framebuffer = 0;
		terrain_hit_color_texture = 0;
		water_hit_texture = 0;
		terrain_resolved_color_texture = 0;
		terrain_depth_texture = 0;
		terrain_framebuffer_size = glm::ivec2(0);
	}

	void ScalarFieldPlanetRenderSystem::uploadPendingLodSamples()
	{
		LodWindow& planet = lod_windows[planet_lod_slot];
		if(planet.gpu_upload_pending)
		{
			uploadLodSamples(local_density_texture, ocean_floor_depth_texture, local_material_texture,
				local_gradient_texture, planet.density, planet.ocean_floor_depth, planet.materials, planet.gradient);
			planet.gpu_upload_pending = false;
		}
		uploadDetail();
	}

	void ScalarFieldPlanetRenderSystem::uploadDetail()
	{
		LodWindow& window = lod_windows[0];
		LodGenerationJob& job = lod_generation_jobs[0];
		if(!window.ready || (!window.gpu_upload_pending && (job.is_active || job.detail_blocks.isEmpty())))
		{
			return;
		}
		GLint alignment, row_length, image_height;
		glGetIntegerv(GL_UNPACK_ALIGNMENT, &alignment);
		glGetIntegerv(GL_UNPACK_ROW_LENGTH, &row_length);
		glGetIntegerv(GL_UNPACK_IMAGE_HEIGHT, &image_height);
		glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
		if(!job.is_active && !job.detail_blocks.isEmpty())
		{
			if(job.planet_id == sampled_planet_id && job.terrain_revision == sampled_terrain_revision
				&& sameTerrainBasis(job.terrain_basis, terrain_basis))
			{
				bool used[detail_slot_count] = {};
				for(uint32 entry : detail_entries)
				{
					if(detailHasSlot(entry))
					{
						used[detailSlot(entry)] = true;
					}
				}
				int slot = 0;
				glPixelStorei(GL_UNPACK_ROW_LENGTH, block_sample_side);
				glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, block_sample_side);
				for(size_t i = 0; i < job.detail_blocks.size(); ++i)
				{
					const DetailBlock& block = job.detail_blocks[i];
					if(!detailContains(window.center_block, block.coordinate))
					{
						continue;
					}
					uint32& resident_entry = detail_entries[detailIndex(block.coordinate)];
					const int resident_slot = detailHasSlot(resident_entry) ? detailSlot(resident_entry) : -1;
					uint32 entry = block.entry;
					const bool mixed = (entry & 3u) == detail_mixed;
					const bool water = (entry & detail_water) != 0;
					if(mixed || water)
					{
						int available_slot = resident_slot;
						if(available_slot < 0)
						{
							while(slot < detail_slot_count && used[slot])
							{
								++slot;
							}
							available_slot = slot < detail_slot_count ? slot++ : reclaimDetailSlot(detail_entries, window.center_block, block.coordinate);
						}
						if(available_slot < 0)
						{
							resident_entry = detail_deferred;
							continue;
						}
						used[available_slot] = true;
						const int side = detail_slot_side;
						const int x = available_slot % slots_per_axis * side;
						const int y = available_slot / slots_per_axis % slots_per_axis * side;
						const int z = samples_per_lod + available_slot / (slots_per_axis * slots_per_axis) * side;
						const size_t offset = i * block_sample_count + blockSampleIndex(block_halo, block_halo, block_halo);
						if(mixed)
						{
							glTextureSubImage3D(local_density_texture, 0, x, y, z, side, side, side, GL_RED, GL_HALF_FLOAT, job.density.data() + offset);
							glTextureSubImage3D(local_material_texture, 0, x, y, z, side, side, side, GL_RED_INTEGER, GL_UNSIGNED_BYTE, job.materials.data() + offset);
							glTextureSubImage3D(local_gradient_texture, 0, x, y, z, side, side, side, GL_RGB, GL_HALF_FLOAT, job.gradient.data() + offset * 3);
						}
						if(water)
						{
							glTextureSubImage3D(ocean_floor_depth_texture, 0, x, y, z, side, side, side, GL_RED, GL_HALF_FLOAT, job.ocean_floor_depth.data() + offset);
						}
						entry |= uint32(available_slot) << detail_slot_shift;
					}
					else if(resident_slot >= 0)
					{
						used[resident_slot] = false;
						slot = glm::min(slot, resident_slot);
					}
					resident_entry = entry;
				}
			}
			job.detail_blocks.clear();
		}
		// Publish table entries after any new slots they reference have been uploaded.
		glPixelStorei(GL_UNPACK_ROW_LENGTH, 0);
		glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, 0);
		uint32 gpu_entries[detail_count];
		for(size_t i = 0; i < detail_entries.size(); ++i)
		{
			gpu_entries[i] = detail_entries[i] & ~(detail_dirty | detail_deferred);
		}
		glTextureSubImage3D(detail_table_texture, 0, 0, 0, 0, detail_side, detail_side, detail_side, GL_RED_INTEGER, GL_UNSIGNED_INT, gpu_entries);
		glPixelStorei(GL_UNPACK_ALIGNMENT, alignment);
		glPixelStorei(GL_UNPACK_ROW_LENGTH, row_length);
		glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, image_height);
		window.gpu_upload_pending = false;
	}

	void ScalarFieldPlanetRenderSystem::render()
	{
		PROFILER_WATCH();
		CameraSystem& camera = getCameraSystem();
		camera.setProjectionMode(CameraProjectionMode::near_clip, camera.near_clip_distance, camera.far_clip_distance);
		glDepthRange(0.0, 1.0);
		GLint viewport[4];
		glGetIntegerv(GL_VIEWPORT, viewport);
		const glm::ivec2 viewport_size(viewport[2], viewport[3]);
		std::unique_lock publication_lock(lodPublicationMutex());
		const PlanetData* planet = getPlanetSystem().findPlanet(sampled_planet_id);
		if(planet != nullptr && viewport_size.x > 0 && viewport_size.y > 0)
		{
			uploadPendingLodSamples();
			const WorldBody& body = getWorldBodySystem().getWorldBody(planet->world_body_id);
			const glm::dquat inverse_rotation = glm::conjugate(body.rotation);
			const glm::dvec3 camera_position = inverse_rotation * (camera.getWorldPosition() - body.position);
			const glm::vec3 front(inverse_rotation * glm::dvec3(camera.getFront()));
			const glm::vec3 up(inverse_rotation * glm::dvec3(camera.getUp()));
			const glm::vec3 right = glm::normalize(glm::cross(front, up));
			const glm::mat3 shader_terrain_basis(terrain_basis);
			const float vertical_scale = std::tan(glm::radians(camera.vertical_fov_degrees) * 0.5f);
			const glm::vec3 ray_right = right * (vertical_scale * getWindow().getRatio());
			const glm::vec3 ray_up = up * vertical_scale;
			const PlanetSettings& planet_settings = getPlanetSystem().getPlanetSettings(planet->settings_id);
			const bool camera_inside_terrain = getPlanetSystem().getPlanetDensity(planet->id, camera_position,
				PlanetTerrainMode::cave_field_with_edits) > 0.0;
			const double terrain_ray_distance = terrainRayDistance(*planet, planet_settings, camera_position);
			constexpr int lod_count = active_lod_count;
			glm::vec4 windows[maximum_lod_count] = {};
			glm::vec3 window_minimums[maximum_lod_count] = {};
			glm::vec3 window_maximums[maximum_lod_count] = {};
			GLint states[maximum_lod_count] = {};
			int first_raycast_lod = lod_count;
			glm::ivec3 detail_ring_origin(0);
			const int planet_lod_level = planetLodLevel(planet_settings);
			if(lod_windows[planet_lod_slot].ready)
			{
				const double step = lodStep(planet_lod_level);
				windows[planet_lod_slot] = glm::vec4(glm::vec3(camera_position / step + glm::dvec3(half_side)), static_cast<float>(step));
				window_maximums[planet_lod_slot] = glm::vec3(cells_per_lod);
				states[planet_lod_slot] = 1;
				first_raycast_lod = planet_lod_slot;
			}
			const LodWindow& detail = lod_windows[0];
			if(detail.ready)
			{
				const glm::dvec3 first_block = detail.center_block - double(detail_radius);
				const glm::dvec3 origin = glm::transpose(terrain_basis) * camera_position - first_block * double(samples_per_block);
				if(glm::all(glm::greaterThanEqual(origin, glm::dvec3(0.0)))
					&& glm::all(glm::lessThan(origin, glm::dvec3(detail_side * samples_per_block))))
				{
					windows[0] = glm::vec4(glm::vec3(origin), 1.0f);
					window_maximums[0] = glm::vec3(detail_side * samples_per_block);
					detail_ring_origin = detailTablePosition(first_block);
					states[0] = 1;
					first_raycast_lod = 0;
				}
			}

			publication_lock.unlock();
			resizeTerrainFramebuffer(glm::max(viewport_size / 2, glm::ivec2(1)));
			glViewport(0, 0, terrain_framebuffer_size.x, terrain_framebuffer_size.y);
			const GLfloat empty_color[4] = {};
			const GLfloat far_depth = 1.0f;
			const double camera_radius = glm::length(camera_position);
			const glm::vec3 sea_up(camera_radius > 0.0 ? camera_position / camera_radius : glm::dvec3(0.0, 0.0, 1.0));
			glBindTextureUnit(0, local_density_texture);
			glBindTextureUnit(1, local_material_texture);
			glBindTextureUnit(11, local_gradient_texture);
			glBindTextureUnit(13, ocean_floor_depth_texture);
			glBindTextureUnit(15, detail_table_texture);
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER, local_terrain_framebuffer);
			glClearBufferfv(GL_COLOR, 0, empty_color);
			glClearBufferfv(GL_COLOR, 1, empty_color);
			const bool blend_was_enabled = glIsEnabled(GL_BLEND);
			glDisable(GL_BLEND);
			glDepthFunc(GL_LEQUAL);
			if(first_raycast_lod < lod_count)
			{
				surface_raycast_shader.use();
				glUniform3f(11, front.x, front.y, front.z);
				glUniform3f(12, ray_right.x, ray_right.y, ray_right.z);
				glUniform3f(13, ray_up.x, ray_up.y, ray_up.z);
				glUniform1f(16, camera.far_clip_distance);
				glUniform1iv(57, lod_count, states);
				glUniform1i(89, first_raycast_lod);
				glUniform1i(90, lod_count);
				glUniform3i(176, detail_ring_origin.x, detail_ring_origin.y, detail_ring_origin.z);
				glUniform1f(157, static_cast<float>(camera_radius - planet_settings.radius));
				glUniform4f(156, sea_up.x, sea_up.y, sea_up.z, static_cast<float>(camera_radius));
				glUniform1f(174, static_cast<float>(radial_density_step));
				glUniform1i(154, camera_inside_terrain ? 1 : 0);
				glUniform4f(175, sea_up.x, sea_up.y, sea_up.z, static_cast<float>(planet_settings.radius));
				glUniform1f(15, camera.near_clip_distance);
				glUniform4fv(26, lod_count, &windows[0].x);
				glUniform3fv(91, lod_count, &window_minimums[0].x);
				glUniform3fv(123, lod_count, &window_maximums[0].x);
				glUniform1f(155, static_cast<float>(terrain_ray_distance));
				glUniformMatrix3fv(171, 1, GL_FALSE, &shader_terrain_basis[0][0]);
				for(unsigned id = 0; id < material_layer_count; ++id)
				{
					MaterialDefinition& material = getMaterial(id);
					Texture& texture = material.texture == nullptr ? getStaticAssetCollection().white_texture : *material.texture;
					glBindTextureUnit(2 + id, texture.handle());
					glUniform3f(17 + id, material.color.r, material.color.g, material.color.b);
				}
				fullscreen_mesh.draw();

				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolved_terrain_framebuffer);
				glClearBufferfv(GL_COLOR, 0, empty_color);
				glClearBufferfv(GL_DEPTH, 0, &far_depth);
				terrain_hit_resolve_shader.use();
				glUniform3f(11, front.x, front.y, front.z);
				glUniform3f(12, ray_right.x, ray_right.y, ray_right.z);
				glUniform3f(13, ray_up.x, ray_up.y, ray_up.z);
				glUniform1f(16, camera.far_clip_distance);
				camera.applyProjection();
				glBindTextureUnit(12, terrain_hit_color_texture);
				fullscreen_mesh.draw();

				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
				glViewport(viewport[0], viewport[1], viewport_size.x, viewport_size.y);
				terrain_upscale_shader.use();
				glEnable(GL_BLEND);
				glBindTextureUnit(0, terrain_resolved_color_texture);
				glBindTextureUnit(1, terrain_depth_texture);
				fullscreen_mesh.draw();
			}
			glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER, resolved_terrain_framebuffer);
			glBlitFramebuffer(viewport[0], viewport[1], viewport[0] + viewport_size.x, viewport[1] + viewport_size.y,
				0, 0, terrain_framebuffer_size.x, terrain_framebuffer_size.y, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
			glViewport(viewport[0], viewport[1], viewport_size.x, viewport_size.y);
			water_composite_shader.use();
			GLint composite_program = 0;
			glGetIntegerv(GL_CURRENT_PROGRAM, &composite_program);
			// The depth-map variant reads the copied depth without reconstructing a water ray.
			if(glGetUniformLocation(composite_program, "ray_forward") >= 0)
			{
				camera.applyProjection();
				glUniform3f(11, front.x, front.y, front.z);
				glUniform3f(12, ray_right.x, ray_right.y, ray_right.z);
				glUniform3f(13, ray_up.x, ray_up.y, ray_up.z);
				glUniform4f(175, sea_up.x, sea_up.y, sea_up.z, static_cast<float>(planet_settings.radius));
				glUniform1f(157, static_cast<float>(camera_radius - planet_settings.radius));
			}
			glUniform1f(15, camera.near_clip_distance);
			glUniform1f(16, camera.far_clip_distance);
			glBindTextureUnit(12, terrain_hit_color_texture);
			glBindTextureUnit(13, water_hit_texture);
			glBindTextureUnit(14, terrain_depth_texture);
			GLint blend_source_rgb = GL_ONE;
			GLint blend_destination_rgb = GL_ZERO;
			GLint blend_source_alpha = GL_ONE;
			GLint blend_destination_alpha = GL_ZERO;
			GLboolean depth_write_enabled = GL_TRUE;
			glGetIntegerv(GL_BLEND_SRC_RGB, &blend_source_rgb);
			glGetIntegerv(GL_BLEND_DST_RGB, &blend_destination_rgb);
			glGetIntegerv(GL_BLEND_SRC_ALPHA, &blend_source_alpha);
			glGetIntegerv(GL_BLEND_DST_ALPHA, &blend_destination_alpha);
			glGetBooleanv(GL_DEPTH_WRITEMASK, &depth_write_enabled);
			glEnable(GL_BLEND);
			glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
			// The shader orders water and terrain by linear hit distance.
			// Allow equal depth for distant hits that round to the same depth value.
			glDepthFunc(GL_LEQUAL);
			glDepthMask(GL_FALSE);
			fullscreen_mesh.draw();
			glBlendFuncSeparate(blend_source_rgb, blend_destination_rgb, blend_source_alpha, blend_destination_alpha);
			glDepthMask(depth_write_enabled);
			glDepthFunc(GL_LESS);
			if(!blend_was_enabled)
			{
				glDisable(GL_BLEND);
			}
		}
		getStaticAssetCollection().base3d_shader.use();
		camera.applyProjection();
		camera.applyViewMatrix();
	}
}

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
		double terrainRayDistance(const PlanetData& planet, const PlanetSettings& settings, const glm::dvec3& camera_position, double& outer_radius)
		{
			// Allow for the procedural height range on both sides of the nominal sphere.
			const double relief = terrainReliefBound(settings);
			const double inner_radius = glm::max(0.0, settings.radius - relief);
			outer_radius = glm::max(settings.radius, settings.core_radius) + relief;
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
		for(int index = 0; index < planet_lod_slot; ++index)
		{
			LodWindow& lod = lod_windows[index];
			if(!lod.gpu_upload_pending)
			{
				continue;
			}
			uploadLodSamples(local_density_texture, ocean_floor_depth_texture, local_material_texture,
				local_gradient_texture, index, lod.density, lod.ocean_floor_depth, lod.materials, lod.gradient);
			lod.gpu_upload_pending = false;
		}
		LodWindow& planet = lod_windows[planet_lod_slot];
		if(planet.gpu_upload_pending)
		{
			constexpr int slices_per_frame = 8;
			const int count = glm::min(slices_per_frame, planet_samples_per_axis - planet.uploaded_planet_slices);
			uploadPlanetLod(planet_density_ocean_texture, planet_gradient_material_texture,
				planet.density, planet.gradient, planet.uploaded_planet_slices, count);
			planet.uploaded_planet_slices += count;
			if(planet.uploaded_planet_slices == planet_samples_per_axis)
			{
				planet.density = DynamicArray<uint16>{};
				planet.gradient = DynamicArray<uint16>{};
				planet.ready = true;
				planet.gpu_upload_pending = false;
			}
		}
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
			double terrain_outer_radius = 0.0;
			const double terrain_ray_distance = terrainRayDistance(*planet, planet_settings, camera_position, terrain_outer_radius);
			const int base_lod_level = glm::max(sampled_lod_base_level, 0);
			constexpr int lod_count = active_lod_count;
			glm::vec4 windows[maximum_lod_count] = {};
			glm::vec3 window_minimums[maximum_lod_count] = {};
			glm::vec3 window_maximums[maximum_lod_count] = {};
			GLint states[maximum_lod_count] = {};
			int first_raycast_lod = lod_count;
			int parent = lod_count;
			glm::dvec3 parent_inner_minimum(0.0);
			glm::dvec3 parent_inner_maximum(0.0);
			const int planet_lod_level = planetLodLevel(planet_settings);
			if(lod_windows[planet_lod_slot].ready)
			{
				const double step = lodStep(planet_lod_level);
				windows[planet_lod_slot] = glm::vec4(glm::vec3(camera_position / step + glm::dvec3(planet_half_side)), static_cast<float>(step));
				window_maximums[planet_lod_slot] = glm::vec3(planet_cells_per_axis);
				states[planet_lod_slot] = 1;
				first_raycast_lod = planet_lod_slot;
			}
			const int local_lod_count = sampled_lod_base_level < 0
				? 0 : glm::min(planet_lod_slot, planet_lod_level - base_lod_level);
			for(int index = local_lod_count - 1; index >= 0; --index)
			{
				const LodWindow& lod = lod_windows[index];
				const double step = lodStep(base_lod_level + index);
				const glm::dvec3 offset = glm::transpose(terrain_basis) * (camera_position - lodWindowCenter(lod.center_block, terrain_basis, step));
				if(!lod.ready || glm::any(glm::greaterThanEqual(glm::abs(offset), glm::dvec3(half_side * step))))
				{
					continue;
				}
				const glm::dvec3 origin = offset / step + glm::dvec3(half_side);
				glm::dvec3 minimum(0.0);
				glm::dvec3 maximum(cells_per_lod);
				if(parent < planet_lod_slot)
				{
					// Restrict the child to the region where the parent's raw field is used.
					minimum = glm::max(minimum, origin + parent_inner_minimum / step);
					maximum = glm::min(maximum, origin + parent_inner_maximum / step);
					if(glm::any(glm::greaterThanEqual(minimum, origin)) || glm::any(glm::lessThanEqual(maximum, origin)))
					{
						continue;
					}
				}
				windows[index] = glm::vec4(glm::vec3(origin), static_cast<float>(step));
				window_minimums[index] = glm::vec3(minimum);
				window_maximums[index] = glm::vec3(maximum);
				states[index] = 1;
				first_raycast_lod = index;
				parent = index;
				parent_inner_minimum = (minimum + glm::dvec3(transition_cells) - origin) * step;
				parent_inner_maximum = (maximum - glm::dvec3(transition_cells) - origin) * step;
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
			glBindTextureUnit(12, planet_density_ocean_texture);
			glBindTextureUnit(13, ocean_floor_depth_texture);
			glBindTextureUnit(14, planet_gradient_material_texture);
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
				const double outer_altitude = terrain_outer_radius - planet_settings.radius + 2.0 * lodStep(planet_lod_level);
				glUniform1f(187, static_cast<float>(outer_altitude));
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

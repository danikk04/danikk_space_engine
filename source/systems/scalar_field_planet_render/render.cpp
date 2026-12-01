#include "internal.h"
#include <glad/glad.h>

#include <danikk_engine/profiler.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	using namespace scalar_field_planet_render_internal;

	namespace
	{
		double terrainReliefBound(const PlanetSettings& settings)
		{
			return 24000.0 * settings.radius / default_planet_radius;
		}

		double terrainRayDistance(const PlanetData& planet, const PlanetSettings& settings, const glm::dvec3& camera_position)
		{
			// Allow for the procedural height range on both sides of the nominal sphere.
			const double relief = terrainReliefBound(settings);
			const double inner_radius = glm::max(0.0, settings.radius - relief);
			double outer_radius = glm::max(settings.radius, settings.core_radius) + relief;
			for(PlanetTerrainEditId id : planet.terrain_edits.ids)
			{
				if(planet.terrain_edits.pool->isActive(id))
				{
					outer_radius = glm::max(outer_radius, (*planet.terrain_edits.pool)[id].getMaximumRadiusFromOrigin(1.0));
				}
			}
			const double camera_radius = glm::length(camera_position);
			const double camera_to_horizon = std::sqrt(glm::max(0.0, camera_radius - inner_radius) * (camera_radius + inner_radius));
			const double horizon_to_outer_surface = std::sqrt((outer_radius - inner_radius) * (outer_radius + inner_radius));
			return glm::min(camera_radius + outer_radius, camera_to_horizon + horizon_to_outer_surface);
		}
	}

	void ScalarFieldPlanetRenderSystem::resizeTerrainFramebuffer(const glm::ivec2& size)
	{
		if(terrain_framebuffer_size == size)
		{
			return;
		}
		releaseTerrainFramebuffer();
		glCreateFramebuffers(2, terrain_framebuffers);
		glCreateTextures(GL_TEXTURE_2D, 2, terrain_color_textures);
		glCreateTextures(GL_TEXTURE_2D, 1, &terrain_depth_texture);
		// Local hits store shaded RGB and a linear hit distance in alpha. The resolve pass
		// writes opaque depth, then the water shader blends against the completed scene.
		glTextureStorage2D(terrain_color_textures[local_terrain_pass], 1, GL_RGBA32F, size.x, size.y);
		glTextureStorage2D(terrain_color_textures[resolve_terrain_pass], 1, GL_RGBA8, size.x, size.y);
		glTextureStorage2D(terrain_depth_texture, 1, GL_DEPTH_COMPONENT24, size.x, size.y);
		glTextureParameteri(terrain_depth_texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTextureParameteri(terrain_depth_texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glNamedFramebufferTexture(terrain_framebuffers[resolve_terrain_pass], GL_DEPTH_ATTACHMENT, terrain_depth_texture, 0);
		for(int pass = local_terrain_pass; pass <= resolve_terrain_pass; ++pass)
		{
			const uint32 color = terrain_color_textures[pass];
			const uint32 framebuffer = terrain_framebuffers[pass];
			glTextureParameteri(color, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
			glTextureParameteri(color, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
			glNamedFramebufferTexture(framebuffer, GL_COLOR_ATTACHMENT0, color, 0);
			glNamedFramebufferDrawBuffer(framebuffer, GL_COLOR_ATTACHMENT0);
			const GLenum status = glCheckNamedFramebufferStatus(framebuffer, GL_DRAW_FRAMEBUFFER);
			if(status != GL_FRAMEBUFFER_COMPLETE)
			{
				danikk_engine::formatFatalError("Scalar field terrain framebuffer incomplete: % (%, %)", status, size.x, size.y);
			}
		}
		terrain_framebuffer_size = size;
	}

	void ScalarFieldPlanetRenderSystem::releaseTerrainFramebuffer()
	{
		if(terrain_framebuffers[resolve_terrain_pass] == 0)
		{
			return;
		}
		glDeleteFramebuffers(2, terrain_framebuffers);
		glDeleteTextures(2, terrain_color_textures);
		glDeleteTextures(1, &terrain_depth_texture);
		for(int pass = local_terrain_pass; pass <= resolve_terrain_pass; ++pass)
		{
			terrain_framebuffers[pass] = 0;
			terrain_color_textures[pass] = 0;
		}
		terrain_depth_texture = 0;
		terrain_framebuffer_size = glm::ivec2(0);
	}

	void ScalarFieldPlanetRenderSystem::render()
	{
		PROFILER_WATCH();
		CameraSystem& camera = world.getCameraSystem();
		camera.setProjectionMode(CameraProjectionMode::near_clip, camera.near_clip_distance, camera.far_clip_distance);
		setDepthRange(0.0f, 1.0f);
		const PlanetData* planet = world.getPlanetSystem().findPlanet(sampled_planet_id);
		GLint viewport[4];
		glGetIntegerv(GL_VIEWPORT, viewport);
		const glm::ivec2 viewport_size(viewport[2], viewport[3]);
		if(planet != nullptr && viewport_size.x > 0 && viewport_size.y > 0)
		{
			const WorldBody& body = world.getWorldBodySystem().getWorldBody(planet->world_body_id);
			const glm::dquat inverse_rotation = glm::conjugate(body.rotation);
			const glm::dvec3 camera_position = inverse_rotation * (camera.getWorldPosition() - body.position);
			const glm::vec3 front(inverse_rotation * glm::dvec3(camera.getFront()));
			const glm::vec3 up(inverse_rotation * glm::dvec3(camera.getUp()));
			const glm::vec3 right = glm::normalize(glm::cross(front, up));
			const glm::mat3 shader_terrain_basis(terrain_basis);
			const float vertical_scale = std::tan(glm::radians(camera.vertical_fov_degrees) * 0.5f);
			const glm::vec3 ray_right = right * (vertical_scale * screen_ratio_gz);
			const glm::vec3 ray_up = up * vertical_scale;
			const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet->settings_id);
			const bool camera_inside_terrain = world.getPlanetSystem().getPlanetDensity(planet->id, camera_position,
				PlanetTerrainMode::cave_field_with_edits) > 0.0;
			const double terrain_ray_distance = terrainRayDistance(*planet, planet_settings, camera_position);
			const double height_above_surface = world.getPlanetSystem().getPlanetHeightAboveSurface(planet->id, camera_position);
		const int base_lod_level = targetLodBaseLevel(height_above_surface);
		constexpr int lod_count = active_lod_count;
			glm::vec4 windows[maximum_lod_count] = {};
			glm::vec3 window_minimums[maximum_lod_count] = {};
			glm::vec3 window_maximums[maximum_lod_count] = {};
			GLint states[maximum_lod_count] = {};
			int first_raycast_lod = lod_count;
			int parent = lod_count;
			glm::dvec3 parent_inner_minimum(0.0);
			glm::dvec3 parent_inner_maximum(0.0);
			for(int index = lod_count - 1; index >= 0; --index)
			{
				const LodWindow& lod = lod_windows[index];
				const double step = lodStep(base_lod_level + index);
				const glm::dvec3 offset = glm::transpose(terrain_basis) * (camera_position - lod.center);
				if(lod.density_state == 0 || glm::any(glm::greaterThanEqual(glm::abs(offset), glm::dvec3(half_side * step))))
				{
					continue;
				}
				const glm::dvec3 origin = offset / step + glm::dvec3(half_side);
				glm::dvec3 minimum(0.0);
				glm::dvec3 maximum(cells_per_lod);
				if(parent < lod_count)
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
				states[index] = lod.density_state;
				// A homogeneous window can still contain a surface in its transition band.
				if(lod.density_state == mixed_density || parent == lod_count || states[parent] != states[index])
				{
					first_raycast_lod = index;
				}
				parent = index;
				parent_inner_minimum = (minimum + glm::dvec3(transition_cells) - origin) * step;
				parent_inner_maximum = (maximum - glm::dvec3(transition_cells) - origin) * step;
			}

			if(first_raycast_lod < lod_count)
			{
				resizeTerrainFramebuffer(glm::max(viewport_size / 2, glm::ivec2(1)));
				glViewport(0, 0, terrain_framebuffer_size.x, terrain_framebuffer_size.y);
				const GLfloat empty_color[4] = {};
				const GLfloat far_depth = 1.0f;
				glDepthFunc(GL_LEQUAL);
				const bool blend_was_enabled = glIsEnabled(GL_BLEND);
				glDisable(GL_BLEND);

				const double camera_radius = glm::length(camera_position);
				const glm::vec3 sea_up(camera_radius > 0.0 ? camera_position / camera_radius : glm::dvec3(0.0, 0.0, 1.0));
				glBindTextureUnit(0, local_terrain_textures.x);
				glBindTextureUnit(1, local_terrain_textures.y);
				glBindTextureUnit(10, local_gradient_texture);
				for(int pass = local_terrain_pass; pass <= resolve_terrain_pass; ++pass)
				{
					glBindFramebuffer(GL_DRAW_FRAMEBUFFER, terrain_framebuffers[pass]);
					glClearBufferfv(GL_COLOR, 0, empty_color);
					terrain_raycast_shaders[pass].use();
					glUniform3f(11, front.x, front.y, front.z);
					glUniform3f(12, ray_right.x, ray_right.y, ray_right.z);
					glUniform3f(13, ray_up.x, ray_up.y, ray_up.z);
					glUniform1f(16, camera.far_clip_distance);
					glUniform1iv(57, lod_count, states);
					glUniform1i(89, first_raycast_lod);
					glUniform1i(90, lod_count);
					glUniform1f(157, static_cast<float>(camera_radius - planet_settings.radius));
					if(pass == local_terrain_pass)
					{
						glUniform1f(15, camera.near_clip_distance);
						glUniform4fv(25, lod_count, &windows[0].x);
						glUniform3fv(91, lod_count, &window_minimums[0].x);
						glUniform3fv(123, lod_count, &window_maximums[0].x);
						glUniform1f(155, static_cast<float>(terrain_ray_distance));
						glUniformMatrix3fv(170, 1, GL_FALSE, &shader_terrain_basis[0][0]);
						for(unsigned id = 0; id < material_layer_count; ++id)
						{
							MaterialDefinition& material = getMaterial(id);
							Texture& texture = material.texture.isNull() ? white_texture : material.texture;
							glBindTextureUnit(2 + id, texture.handle());
							glUniform3f(17 + id, material.color.r, material.color.g, material.color.b);
						}
					}
					else
					{
						glClearBufferfv(GL_DEPTH, 0, &far_depth);
						camera.applyProjection();
						glBindTextureUnit(12, terrain_color_textures[local_terrain_pass]);
					}
					fullscreen_mesh.draw();
				}

				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
				glViewport(viewport[0], viewport[1], viewport_size.x, viewport_size.y);
				terrain_composite_shader.use();
				glEnable(GL_BLEND);
				glBindTextureUnit(0, terrain_color_textures[resolve_terrain_pass]);
				glBindTextureUnit(1, terrain_depth_texture);
				fullscreen_mesh.draw();
				if(!blend_was_enabled)
				{
					glDisable(GL_BLEND);
				}
				glDepthFunc(GL_LESS);

				glBindFramebuffer(GL_READ_FRAMEBUFFER, 0);
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, terrain_framebuffers[resolve_terrain_pass]);
				glBlitFramebuffer(viewport[0], viewport[1], viewport[0] + viewport_size.x, viewport[1] + viewport_size.y,
					0, 0, terrain_framebuffer_size.x, terrain_framebuffer_size.y, GL_DEPTH_BUFFER_BIT, GL_NEAREST);
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
				glViewport(viewport[0], viewport[1], viewport_size.x, viewport_size.y);
				terrain_raycast_shaders[water_terrain_pass].use();
				camera.applyProjection();
				glUniform3f(11, front.x, front.y, front.z);
				glUniform3f(12, ray_right.x, ray_right.y, ray_right.z);
				glUniform3f(13, ray_up.x, ray_up.y, ray_up.z);
				glUniform1f(15, camera.near_clip_distance);
				glUniform1f(16, camera.far_clip_distance);
				glUniform1iv(57, lod_count, states);
				glUniform1i(89, first_raycast_lod);
				glUniform1i(90, lod_count);
				glUniform1i(154, camera_inside_terrain ? 1 : 0);
				glUniform1f(155, static_cast<float>(terrain_ray_distance));
				glUniform4f(156, sea_up.x, sea_up.y, sea_up.z, static_cast<float>(planet_settings.radius));
				glUniform1f(157, static_cast<float>(camera_radius - planet_settings.radius));
				glBindTextureUnit(12, terrain_color_textures[local_terrain_pass]);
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
		}
		static_asset_collection.base3d_shader.use();
		camera.applyProjection();
		camera.applyViewMatrix();
	}
}

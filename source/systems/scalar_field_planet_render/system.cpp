#include "internal.h"
#include <glad/glad.h>

#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	using namespace scalar_field_planet_render_internal;

	namespace
	{
		glm::vec3 averageMaterialColor(MaterialDefinition& material)
		{
			if(material.texture == nullptr)
			{
				return material.color;
			}
			const uint32 texture = material.texture->handle();
			GLint width = 0;
			GLint height = 0;
			glGetTextureLevelParameteriv(texture, 0, GL_TEXTURE_WIDTH, &width);
			glGetTextureLevelParameteriv(texture, 0, GL_TEXTURE_HEIGHT, &height);
			if(width <= 0 || height <= 0)
			{
				return material.color;
			}
			const size_t pixel_count = size_t(width) * height;
			DynamicArray<uint8> pixels(pixel_count * 4, uint8(0));
			glGetTextureImage(texture, 0, GL_RGBA, GL_UNSIGNED_BYTE, static_cast<GLsizei>(pixels.size()), pixels.data());
			glm::dvec3 total(0.0);
			for(size_t pixel = 0; pixel < pixels.size(); pixel += 4)
			{
				total += glm::dvec3(pixels[pixel], pixels[pixel + 1], pixels[pixel + 2]);
			}
			return material.color * glm::vec3(total / (255.0 * pixel_count));
		}

		void allocateVolume(uint32& texture, GLenum format, GLint filter, const glm::ivec3& dimensions)
		{
			glCreateTextures(GL_TEXTURE_3D, 1, &texture);
			glTextureStorage3D(texture, 1, format, dimensions.x, dimensions.y, dimensions.z);
			glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, filter);
			glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, filter);
			glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glTextureParameteri(texture, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
		}

		void releaseTerrainTexture(uint32& texture)
		{
			if(texture != 0)
			{
				glDeleteTextures(1, &texture);
				texture = 0;
			}
		}
	}

	void ScalarFieldPlanetRenderSystem::init()
	{
		resetWindow();
		if(local_density_texture != 0)
		{
			return;
		}
		GLint maximum_atlas_side = 0;
		glGetIntegerv(GL_MAX_3D_TEXTURE_SIZE, &maximum_atlas_side);
		const int required_volume_side = glm::max(planet_samples_per_axis, samples_per_lod * planet_lod_slot);
		if(maximum_atlas_side < required_volume_side)
		{
			danikk_space_engine::formatFatalError("Scalar field renderer requires 3D textures of at least % texels per axis", required_volume_side);
		}

		surface_raycast_shader.load("planet_surface_raycast");
		terrain_hit_resolve_shader.load("planet_terrain_resolve");
		water_composite_shader.load("planet_water_composite");
		terrain_upscale_shader.load("planet_terrain_upscale");
		surface_raycast_shader.use();
		for(unsigned id = 0; id < material_layer_count; ++id)
		{
			const glm::vec3 color = averageMaterialColor(getMaterial(id));
			glUniform3f(162 + id, color.r, color.g, color.b);
		}
		const DefaultVertex vertices[] = {
			{vec3(-1, -1, 0), vec3(0), vec2(0)},
			{vec3(3, -1, 0), vec3(0), vec2(0)},
			{vec3(-1, 3, 0), vec3(0), vec2(0)},
		};
		const gl_point_index_t indices[] = {0, 1, 2};
		fullscreen_mesh.setData(reinterpret_cast<const float*>(vertices), 3 * sizeof(DefaultVertex) / sizeof(float), indices, 3);
		DefaultVertex::setAttributes();
		const glm::ivec3 atlas_size(samples_per_lod, samples_per_lod, samples_per_lod * planet_lod_slot);
		allocateVolume(local_density_texture, GL_R16F, GL_LINEAR, atlas_size);
		allocateVolume(ocean_floor_depth_texture, GL_R16F, GL_LINEAR, atlas_size);
		allocateVolume(local_material_texture, GL_R8UI, GL_NEAREST, atlas_size);
		allocateVolume(local_gradient_texture, GL_RGB16F, GL_LINEAR, atlas_size);
		const glm::ivec3 planet_size(planet_samples_per_axis);
		allocateVolume(planet_density_ocean_texture, GL_RG16F, GL_LINEAR, planet_size);
		allocateVolume(planet_gradient_material_texture, GL_RGBA16F, GL_LINEAR, planet_size);
	}

	void ScalarFieldPlanetRenderSystem::resetWindow()
	{
		sampled_planet_id = 0;
		sampled_terrain_revision = 0;
		sampled_lod_base_level = -1;
		for(LodWindow& lod : lod_windows)
		{
			lod = LodWindow{};
		}
		pending_dirty_regions.clear();
	}

	void ScalarFieldPlanetRenderSystem::shutdown()
	{
		for(LodGenerationJob& job : lod_generation_jobs)
		{
			if(job.is_active)
			{
				try
				{
					job.task.waitFor();
				}
				catch(...)
				{
				}
				job.is_active = false;
			}
			job.task = danikk_framework::Task{};
			job.planet_id = 0;
			job.planet = nullptr;
			job.lod_index = -1;
		}
		resetWindow();
		releaseTerrainFramebuffer();
		releaseTerrainTexture(local_density_texture);
		releaseTerrainTexture(ocean_floor_depth_texture);
		releaseTerrainTexture(local_material_texture);
		releaseTerrainTexture(planet_density_ocean_texture);
		releaseTerrainTexture(planet_gradient_material_texture);
		if(local_gradient_texture != 0)
		{
			glDeleteTextures(1, &local_gradient_texture);
			local_gradient_texture = 0;
		}
		fullscreen_mesh.free();
	}

	void ScalarFieldPlanetRenderSystem::markTerrainDirty(PlanetId planet_id, const PlanetTerrainDirtyRegion& region)
	{
		if(planet_id == sampled_planet_id)
		{
			pending_dirty_regions.push(region);
		}
	}

	void ScalarFieldPlanetRenderSystem::forgetPlanet(PlanetId planet_id)
	{
		waitForPlanetGeneration(planet_id);
		const std::lock_guard publication_lock(lodPublicationMutex());
		if(planet_id == sampled_planet_id)
		{
			resetWindow();
		}
	}

	void ScalarFieldPlanetRenderSystem::waitForPlanetGeneration(PlanetId planet_id)
	{
		for(LodGenerationJob& job : lod_generation_jobs)
		{
			if(job.planet_id != planet_id)
			{
				continue;
			}
			if(job.is_active)
			{
				try
				{
					job.task.waitFor();
				}
				catch(...)
				{
				}
			}
			job.task = danikk_framework::Task{};
			job.is_active = false;
			job.planet_id = 0;
			job.lod_index = -1;
			job.planet = nullptr;
			job.density.clear();
			job.ocean_floor_depth.clear();
			job.materials.clear();
			job.gradient.clear();
		}
	}

	ScalarFieldPlanetRenderSystem& getScalarFieldPlanetRenderSystem() { static ScalarFieldPlanetRenderSystem system; return system; }
}

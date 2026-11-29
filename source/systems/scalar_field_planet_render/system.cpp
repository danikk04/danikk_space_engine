#include <cmath>
#include <limits>

#include <glad/glad.h>

#include <danikk_engine/texture_methods.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/scalar_field_planet_render/system.h>
#include <danikk_engine/profiler.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	namespace
	{
		// The raycast shader uses the same window dimensions and texture bindings.
		constexpr int chunks_per_axis = 3;
		constexpr int cells_per_chunk = 32;
		constexpr int samples_per_chunk = cells_per_chunk + 1;
		constexpr int atlas_side = chunks_per_axis * samples_per_chunk;
		constexpr size_t chunk_sample_count = samples_per_chunk * samples_per_chunk * samples_per_chunk;
		constexpr unsigned material_layer_count = default_materials::dirt + 1;
		constexpr double window_shift_margin = 4.0;

		glm::ivec3 wrapChunk(const glm::ivec3& chunk)
		{
			return (chunk % chunks_per_axis + chunks_per_axis) % chunks_per_axis;
		}

		bool isChunkInWindow(const glm::ivec3& chunk, const glm::ivec3& minimum)
		{
			const glm::ivec3 offset = chunk - minimum;
			return glm::all(glm::greaterThanEqual(offset, glm::ivec3(0))) && glm::all(glm::lessThan(offset, glm::ivec3(chunks_per_axis)));
		}

		glm::ivec3 selectWindowMinimum(const glm::dvec3& center, const glm::ivec3& current_minimum, bool planet_changed)
		{
			glm::ivec3 result = glm::ivec3(glm::floor(center / static_cast<double>(cells_per_chunk))) - glm::ivec3(chunks_per_axis / 2);
			if(!planet_changed)
			{
				const glm::dvec3 central_chunk_minimum = glm::dvec3(current_minimum + chunks_per_axis / 2) * static_cast<double>(cells_per_chunk);
				for(uint8 axis = 0; axis < 3; ++axis)
				{
					const double offset = center[axis] - central_chunk_minimum[axis];
					if(offset >= -window_shift_margin && offset < cells_per_chunk + window_shift_margin)
					{
						result[axis] = current_minimum[axis];
					}
				}
			}
			return result;
		}

		bool accumulateAffectedSamples(const glm::ivec3& chunk, const PlanetTerrainDirtyRegion& region, glm::ivec3& first, glm::ivec3& last)
		{
			const glm::dvec3 minimum = glm::dvec3(chunk) * static_cast<double>(cells_per_chunk);
			const glm::dvec3 maximum = minimum + glm::dvec3(cells_per_chunk);
			const glm::dvec3 delta = region.center - glm::clamp(region.center, minimum, maximum);
			if(glm::dot(delta, delta) > region.radius * region.radius)
			{
				return false;
			}
			const glm::dvec3 local_center = region.center - minimum;
			// Include neighboring material samples when a formerly solid or empty cell gains a surface.
			const glm::dvec3 radius(region.radius + 1.0);
			const glm::dvec3 sample_maximum(cells_per_chunk);
			const glm::ivec3 edit_first(glm::clamp(glm::floor(local_center - radius), glm::dvec3(0.0), sample_maximum));
			const glm::ivec3 edit_last(glm::clamp(glm::ceil(local_center + radius), glm::dvec3(0.0), sample_maximum));
			first = glm::min(first, edit_first);
			last = glm::max(last, edit_last);
			return true;
		}

		size_t sampleIndex(int x, int y, int z)
		{
			return static_cast<size_t>((z * samples_per_chunk + y) * samples_per_chunk + x);
		}

		void allocateAtlas(uint32& texture, GLenum format, GLint filter)
		{
			glCreateTextures(GL_TEXTURE_3D, 1, &texture);
			glTextureStorage3D(texture, 1, format, atlas_side, atlas_side, atlas_side);
			glTextureParameteri(texture, GL_TEXTURE_MIN_FILTER, filter);
			glTextureParameteri(texture, GL_TEXTURE_MAG_FILTER, filter);
			glTextureParameteri(texture, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
			glTextureParameteri(texture, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
			glTextureParameteri(texture, GL_TEXTURE_WRAP_R, GL_CLAMP_TO_EDGE);
		}

		void markSurfaceSamples(const DynamicArray<float>& density, DynamicArray<uint8>& sample_mask)
		{
			constexpr size_t row = samples_per_chunk;
			constexpr size_t plane = row * row;
			constexpr size_t corner_offsets[8] = {0, 1, row, row + 1, plane, plane + 1, plane + row, plane + row + 1};
			for(int z = 0; z < cells_per_chunk; ++z)
			{
				for(int y = 0; y < cells_per_chunk; ++y)
				{
					for(int x = 0; x < cells_per_chunk; ++x)
					{
						const size_t base = sampleIndex(x, y, z);
						unsigned solid_corners = 0;
						for(unsigned corner = 0; corner < 8; ++corner)
						{
							if(density[base + corner_offsets[corner]] >= 0.0f)
							{
								solid_corners |= 1U << corner;
							}
						}
						if(solid_corners == 0 || solid_corners == 0xff)
						{
							continue;
						}
						// Only solid corners in cells crossed by the surface participate in material lookup.
						for(unsigned corner = 0; corner < 8; ++corner)
						{
							const size_t index = base + corner_offsets[corner];
							if((solid_corners & (1U << corner)) != 0)
							{
								sample_mask[index] = 1;
							}
						}
					}
				}
			}
		}

		bool sampleChunkDensity(const PlanetSystem& planets, PlanetId planet_id, const glm::dvec3& minimum,
			const glm::ivec3& first_sample, const glm::ivec3& last_sample, bool full_chunk,
			DynamicArray<float>& density, DynamicArray<uint8>& sample_mask)
		{
			PROFILER_WATCH();
			bool has_solid_samples = false;
			bool has_empty_samples = false;
			size_t index = 0;
			for(int z = first_sample.z; z <= last_sample.z; ++z)
			{
				for(int y = first_sample.y; y <= last_sample.y; ++y)
				{
					for(int x = first_sample.x; x <= last_sample.x; ++x)
					{
						const glm::dvec3 position = minimum + glm::dvec3(x, y, z);
						const double value = planets.getPlanetDensity(planet_id, position, PlanetTerrainMode::cave_field_with_edits);
						const float sample = static_cast<float>(glm::clamp(value, -65504.0, 65504.0));
						density[index] = sample;
						has_solid_samples |= sample >= 0.0f;
						has_empty_samples |= sample < 0.0f;
						if(!full_chunk)
						{
							sample_mask[index] = value >= 0.0;
						}
						++index;
					}
				}
			}
			return has_solid_samples && (!full_chunk || has_empty_samples);
		}

		void sampleChunkMaterials(const PlanetSystem& planets, PlanetId planet_id, const glm::dvec3& first_position,
			const glm::ivec3& extent, bool full_chunk, const DynamicArray<float>& density, DynamicArray<uint8>& materials)
		{
			PROFILER_WATCH();
			if(full_chunk)
			{
				markSurfaceSamples(density, materials);
			}
			const std::span<const uint8> sample_mask(materials.data(), materials.size());
			const auto sampled = planets.getPlanetMaterialChunk(planet_id, first_position, extent, 1.0, PlanetTerrainMode::heightmap_with_edits, sample_mask);
			for(size_t index = 0; index < materials.size(); ++index)
			{
				if(materials[index] != 0)
				{
					const MaterialId material = sampled[index];
					materials[index] = static_cast<uint8>(material > 0 && material < material_layer_count ? material : default_materials::stone);
				}
			}
		}

		void uploadChunkTextures(uint32 density_texture, uint32 material_texture, const glm::ivec3& slot,
			const glm::ivec3& extent, const DynamicArray<float>& density, const DynamicArray<uint8>& materials)
		{
			PROFILER_WATCH();
			glTextureSubImage3D(density_texture, 0, slot.x, slot.y, slot.z, extent.x, extent.y, extent.z, GL_RED, GL_FLOAT, density.data());
			glTextureSubImage3D(material_texture, 0, slot.x, slot.y, slot.z, extent.x, extent.y, extent.z, GL_RED_INTEGER, GL_UNSIGNED_BYTE, materials.data());
		}
	}

	ScalarFieldPlanetRenderSystem::ScalarFieldPlanetRenderSystem(World& world) : world(world)
	{
	}

	void ScalarFieldPlanetRenderSystem::init()
	{
		resetWindow();
		if(density_texture != 0)
		{
			return;
		}
		GLint maximum_atlas_side = 0;
		glGetIntegerv(GL_MAX_3D_TEXTURE_SIZE, &maximum_atlas_side);
		if(maximum_atlas_side < atlas_side)
		{
			danikk_engine::formatFatalError("Scalar field renderer requires 3D textures of at least % texels per axis", atlas_side);
		}

		raycast_shader.load("scalar_field_planet");
		terrain_composite_shader.load("scalar_field_planet_composite");
		const DefaultVertex vertices[] = {
			{vec3(-1, -1, 0), vec3(0), vec2(0)},
			{vec3(3, -1, 0), vec3(0), vec2(0)},
			{vec3(-1, 3, 0), vec3(0), vec2(0)},
		};
		const gl_point_index_t indices[] = {0, 1, 2};
		fullscreen_mesh.setData(reinterpret_cast<const float*>(vertices), 3 * sizeof(DefaultVertex) / sizeof(float), indices, 3);
		DefaultVertex::setAttributes();
		allocateAtlas(density_texture, GL_R16F, GL_LINEAR);
		allocateAtlas(material_texture, GL_R8UI, GL_NEAREST);
	}

	void ScalarFieldPlanetRenderSystem::resetWindow()
	{
		sampled_planet_id = 0;
		sampled_terrain_revision = 0;
		window_minimum_chunk = glm::ivec3(0);
		pending_dirty_regions.clear();
	}

	void ScalarFieldPlanetRenderSystem::shutdown()
	{
		resetWindow();
		releaseTerrainFramebuffer();
		if(density_texture != 0)
		{
			glDeleteTextures(1, &density_texture);
			glDeleteTextures(1, &material_texture);
			fullscreen_mesh.free();
			density_texture = 0;
			material_texture = 0;
		}
	}

	void ScalarFieldPlanetRenderSystem::resizeTerrainFramebuffer(const glm::ivec2& size)
	{
		if(terrain_framebuffer_size == size)
		{
			return;
		}
		releaseTerrainFramebuffer();
		glCreateFramebuffers(1, &terrain_framebuffer);
		glCreateTextures(GL_TEXTURE_2D, 1, &terrain_color_texture);
		glCreateTextures(GL_TEXTURE_2D, 1, &terrain_depth_texture);
		glTextureStorage2D(terrain_color_texture, 1, GL_RGBA8, size.x, size.y);
		glTextureStorage2D(terrain_depth_texture, 1, GL_DEPTH_COMPONENT24, size.x, size.y);
		glTextureParameteri(terrain_color_texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTextureParameteri(terrain_color_texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glTextureParameteri(terrain_depth_texture, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
		glTextureParameteri(terrain_depth_texture, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
		glNamedFramebufferTexture(terrain_framebuffer, GL_COLOR_ATTACHMENT0, terrain_color_texture, 0);
		glNamedFramebufferTexture(terrain_framebuffer, GL_DEPTH_ATTACHMENT, terrain_depth_texture, 0);
		glNamedFramebufferDrawBuffer(terrain_framebuffer, GL_COLOR_ATTACHMENT0);
		const GLenum status = glCheckNamedFramebufferStatus(terrain_framebuffer, GL_DRAW_FRAMEBUFFER);
		if(status != GL_FRAMEBUFFER_COMPLETE)
		{
			danikk_engine::formatFatalError("Scalar field terrain framebuffer incomplete: % (%, %)", status, size.x, size.y);
		}
		terrain_framebuffer_size = size;
	}

	void ScalarFieldPlanetRenderSystem::releaseTerrainFramebuffer()
	{
		if(terrain_framebuffer == 0)
		{
			return;
		}
		glDeleteFramebuffers(1, &terrain_framebuffer);
		glDeleteTextures(1, &terrain_color_texture);
		glDeleteTextures(1, &terrain_depth_texture);
		terrain_framebuffer = 0;
		terrain_color_texture = 0;
		terrain_depth_texture = 0;
		terrain_framebuffer_size = glm::ivec2(0);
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
		if(planet_id == sampled_planet_id)
		{
			resetWindow();
		}
	}

	void ScalarFieldPlanetRenderSystem::uploadChunk(PlanetId planet_id, const glm::ivec3& chunk, const glm::ivec3& first_sample, const glm::ivec3& last_sample)
	{
		PROFILER_WATCH();
		const PlanetSystem& planets = world.getPlanetSystem();
		const glm::dvec3 minimum = glm::dvec3(chunk) * static_cast<double>(cells_per_chunk);
		const glm::ivec3 extent = last_sample - first_sample + glm::ivec3(1);
		const size_t sample_count = static_cast<size_t>(extent.x) * extent.y * extent.z;
		const bool full_chunk = sample_count == chunk_sample_count;
		DynamicArray<float> density;
		DynamicArray<uint8> materials;
		density.resize(sample_count);
		materials.resize(sample_count, uint8(0));
		const bool needs_materials = sampleChunkDensity(planets, planet_id, minimum, first_sample, last_sample, full_chunk, density, materials);
		if(needs_materials)
		{
			sampleChunkMaterials(planets, planet_id, minimum + glm::dvec3(first_sample), extent, full_chunk, density, materials);
		}
		const glm::ivec3 slot = wrapChunk(chunk) * samples_per_chunk + first_sample;
		uploadChunkTextures(density_texture, material_texture, slot, extent, density, materials);
	}

	void ScalarFieldPlanetRenderSystem::tick()
	{
		PROFILER_WATCH();
		const PlanetSystem& planets = world.getPlanetSystem();
		const WorldBodySystem& bodies = world.getWorldBodySystem();
		const glm::dvec3 camera_position = world.getCameraSystem().getWorldPosition();
		const PlanetData* selected_planet = nullptr;
		glm::dvec3 window_center(0.0);
		double nearest_surface = std::numeric_limits<double>::infinity();
		for(const PlanetData& planet : planets.getPlanets())
		{
			const WorldBody& body = bodies.getWorldBody(planet.world_body_id);
			const glm::dvec3 camera_local = glm::conjugate(body.rotation) * (camera_position - body.position);
			const double height = planets.getPlanetHeightAboveSurface(planet.id, camera_local);
			if(std::abs(height) >= nearest_surface)
			{
				continue;
			}
			nearest_surface = std::abs(height);
			selected_planet = &planet;
			window_center = camera_local;
			const double radial_distance = glm::length(camera_local);
			if(height > 0.0 && radial_distance > 1e-9)
			{
				window_center -= camera_local * (height / radial_distance);
			}
		}
		if(selected_planet == nullptr)
		{
			resetWindow();
			return;
		}

		const bool planet_changed = selected_planet->id != sampled_planet_id;
		const glm::ivec3 next_minimum = selectWindowMinimum(window_center, window_minimum_chunk, planet_changed);
		const bool terrain_changed = selected_planet->terrain_revision != sampled_terrain_revision;
		if(!planet_changed && !terrain_changed && next_minimum == window_minimum_chunk)
		{
			return;
		}
		const bool refresh_all = planet_changed || (terrain_changed && pending_dirty_regions.empty());
		GLint unpack_alignment = 0;
		for(int z = 0; z < chunks_per_axis; ++z)
		{
			for(int y = 0; y < chunks_per_axis; ++y)
			{
				for(int x = 0; x < chunks_per_axis; ++x)
				{
					const glm::ivec3 chunk = next_minimum + glm::ivec3(x, y, z);
					const bool new_chunk = refresh_all || !isChunkInWindow(chunk, window_minimum_chunk);
					glm::ivec3 first_sample(new_chunk ? 0 : samples_per_chunk);
					glm::ivec3 last_sample(new_chunk ? cells_per_chunk : -1);
					bool refresh = new_chunk;
					if(!new_chunk && terrain_changed)
					{
						for(const PlanetTerrainDirtyRegion& region : pending_dirty_regions)
						{
							refresh |= accumulateAffectedSamples(chunk, region, first_sample, last_sample);
						}
					}
					if(refresh)
					{
						if(unpack_alignment == 0)
						{
							glGetIntegerv(GL_UNPACK_ALIGNMENT, &unpack_alignment);
							glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
						}
						uploadChunk(selected_planet->id, chunk, first_sample, last_sample);
					}
				}
			}
		}
		if(unpack_alignment != 0)
		{
			glPixelStorei(GL_UNPACK_ALIGNMENT, unpack_alignment);
		}
		sampled_planet_id = selected_planet->id;
		sampled_terrain_revision = selected_planet->terrain_revision;
		window_minimum_chunk = next_minimum;
		pending_dirty_regions.clear();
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
			const glm::dvec3 minimum = glm::dvec3(window_minimum_chunk) * static_cast<double>(cells_per_chunk);
			const glm::vec3 ray_origin(inverse_rotation * (camera.getWorldPosition() - body.position) - minimum);
			const glm::vec3 front(inverse_rotation * glm::dvec3(camera.getFront()));
			const glm::vec3 up(inverse_rotation * glm::dvec3(camera.getUp()));
			const glm::vec3 right = glm::normalize(glm::cross(front, up));
			const float vertical_scale = std::tan(glm::radians(camera.vertical_fov_degrees) * 0.5f);
			const glm::vec3 ray_right = right * (vertical_scale * screen_ratio_gz);
			const glm::vec3 ray_up = up * vertical_scale;
			const glm::ivec3 first_slot = wrapChunk(window_minimum_chunk);

			resizeTerrainFramebuffer(glm::max(viewport_size / 2, glm::ivec2(1)));
			glBindFramebuffer(GL_DRAW_FRAMEBUFFER, terrain_framebuffer);
			glViewport(0, 0, terrain_framebuffer_size.x, terrain_framebuffer_size.y);
			const GLfloat empty_color[4] = {};
			const GLfloat far_depth = 1.0f;
			glClearBufferfv(GL_COLOR, 0, empty_color);
			glClearBufferfv(GL_DEPTH, 0, &far_depth);

			raycast_shader.use();
			camera.applyProjection();
			glUniform3f(10, ray_origin.x, ray_origin.y, ray_origin.z);
			glUniform3f(11, front.x, front.y, front.z);
			glUniform3f(12, ray_right.x, ray_right.y, ray_right.z);
			glUniform3f(13, ray_up.x, ray_up.y, ray_up.z);
			glUniform3i(14, first_slot.x, first_slot.y, first_slot.z);
			glUniform1f(15, camera.near_clip_distance);
			glUniform1f(16, camera.far_clip_distance);
			glBindTextureUnit(0, density_texture);
			glBindTextureUnit(1, material_texture);
			for(unsigned id = 0; id < material_layer_count; ++id)
			{
				MaterialDefinition& material = getMaterial(id);
				Texture& texture = material.texture.isNull() ? white_texture : material.texture;
				glBindTextureUnit(2 + id, texture.handle());
				glUniform3f(17 + id, material.color.r, material.color.g, material.color.b);
			}
			fullscreen_mesh.draw();

			glBindFramebuffer(GL_DRAW_FRAMEBUFFER, 0);
			glViewport(viewport[0], viewport[1], viewport_size.x, viewport_size.y);
			terrain_composite_shader.use();
			glBindTextureUnit(0, terrain_color_texture);
			glBindTextureUnit(1, terrain_depth_texture);
			fullscreen_mesh.draw();
		}
		static_asset_collection.base3d_shader.use();
		camera.applyProjection();
		camera.applyViewMatrix();
	}
}

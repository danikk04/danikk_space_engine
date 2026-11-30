#include <cmath>
#include <limits>

#include <glad/glad.h>
#include <glm/gtc/packing.hpp>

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
		// Layout shared with the raycast shader. Levels are stacked along the atlas Z axis.
		constexpr int cells_per_lod = 32;
		constexpr int samples_per_lod = cells_per_lod + 1;
		constexpr int half_side = cells_per_lod / 2;
		constexpr int movement_threshold = cells_per_lod / 4;
		constexpr int transition_cells = 1;
		constexpr size_t lod_sample_count = samples_per_lod * samples_per_lod * samples_per_lod;
		constexpr unsigned material_layer_count = default_materials::dirt + 1;
		constexpr int local_terrain_pass = 0;
		constexpr int resolve_terrain_pass = 1;
		constexpr int water_terrain_pass = 2;
		constexpr int empty_density = 1;
		constexpr int solid_density = 2;
		constexpr int mixed_density = empty_density | solid_density;

		double lodStep(int lod_level)
		{
			return std::ldexp(1.0, lod_level);
		}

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

		int targetLodBaseLevel(double height_above_surface)
		{
			const double lod_window_distance = glm::max(std::abs(height_above_surface), double(cells_per_lod)) / cells_per_lod;
			return glm::clamp(static_cast<int>(std::floor(std::log2(lod_window_distance))), 0, 52);
		}

		size_t sampleIndex(int x, int y, int z)
		{
			return static_cast<size_t>((z * samples_per_lod + y) * samples_per_lod + x);
		}

		int densityState(uint16 sample)
		{
			if((sample & 0x7fff) == 0)
			{
				return mixed_density;
			}
			return (sample & 0x8000) != 0 ? empty_density : solid_density;
		}

		uint16 encodeDensity(double value, double step)
		{
			// Store in units of this LOD's cells to keep large distances representable in R16F.
			return glm::packHalf1x16(static_cast<float>(glm::clamp(value / step, -65504.0, 65504.0)));
		}

		glm::vec3 averageMaterialColor(MaterialDefinition& material)
		{
			if(material.texture.isNull())
			{
				return material.color;
			}
			const uint32 texture = material.texture.handle();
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

		bool hasChangedSamples(const glm::ivec3& first, const glm::ivec3& last)
		{
			return glm::all(glm::lessThanEqual(first, last));
		}

		void buildDensityGradient(const DynamicArray<uint16>& density, const glm::ivec3& density_first,
			const glm::ivec3& density_last, DynamicArray<uint16>& gradient,
			glm::ivec3& gradient_first, glm::ivec3& gradient_last)
		{
			gradient_first = glm::max(density_first - glm::ivec3(1), glm::ivec3(0));
			gradient_last = glm::min(density_last + glm::ivec3(1), glm::ivec3(cells_per_lod));
			gradient.resize(lod_sample_count * 3, uint16(0));
			for(int z = gradient_first.z; z <= gradient_last.z; ++z)
			{
				for(int y = gradient_first.y; y <= gradient_last.y; ++y)
				{
					for(int x = gradient_first.x; x <= gradient_last.x; ++x)
					{
						const int left_x = glm::max(0, x - 1);
						const int right_x = glm::min(cells_per_lod, x + 1);
						const int lower_y = glm::max(0, y - 1);
						const int upper_y = glm::min(cells_per_lod, y + 1);
						const int lower_z = glm::max(0, z - 1);
						const int upper_z = glm::min(cells_per_lod, z + 1);
						// Density is stored divided by the LOD step, which cancels the spacing in world units.
						const float gradient_x = (glm::unpackHalf1x16(density[sampleIndex(right_x, y, z)])
							- glm::unpackHalf1x16(density[sampleIndex(left_x, y, z)])) / float(right_x - left_x);
						const float gradient_y = (glm::unpackHalf1x16(density[sampleIndex(x, upper_y, z)])
							- glm::unpackHalf1x16(density[sampleIndex(x, lower_y, z)])) / float(upper_y - lower_y);
						const float gradient_z = (glm::unpackHalf1x16(density[sampleIndex(x, y, upper_z)])
							- glm::unpackHalf1x16(density[sampleIndex(x, y, lower_z)])) / float(upper_z - lower_z);
						const size_t index = sampleIndex(x, y, z) * 3;
						gradient[index] = glm::packHalf1x16(glm::clamp(gradient_x, -65504.0f, 65504.0f));
						gradient[index + 1] = glm::packHalf1x16(glm::clamp(gradient_y, -65504.0f, 65504.0f));
						gradient[index + 2] = glm::packHalf1x16(glm::clamp(gradient_z, -65504.0f, 65504.0f));
					}
				}
			}
		}

		void releaseTerrainTextures(glm::uvec2& textures)
		{
			if(textures.x != 0 || textures.y != 0)
			{
				const uint32 handles[] = {textures.x, textures.y};
				glDeleteTextures(2, handles);
				textures = glm::uvec2(0);
			}
		}

		bool markAffectedSamples(const PlanetTerrainDirtyRegion& region, const glm::dvec3& minimum, double step, DynamicArray<uint8>& affected)
		{
			const glm::dvec3 center = (region.center - minimum) / step;
			const double radius = region.radius / step;
			const glm::dvec3 lower = glm::max(glm::floor(center - radius), glm::dvec3(0.0));
			const glm::dvec3 upper = glm::min(glm::ceil(center + radius), glm::dvec3(cells_per_lod));
			if(glm::any(glm::greaterThan(lower, upper)))
			{
				return false;
			}
			const glm::ivec3 first(lower);
			const glm::ivec3 last(upper);
			bool changed = false;
			for(int z = first.z; z <= last.z; ++z)
			{
				for(int y = first.y; y <= last.y; ++y)
				{
					for(int x = first.x; x <= last.x; ++x)
					{
						const glm::dvec3 delta = minimum + glm::dvec3(x, y, z) * step - region.center;
						if(glm::dot(delta, delta) <= region.radius * region.radius)
						{
							affected[sampleIndex(x, y, z)] = 1;
							changed = true;
						}
					}
				}
			}
			return changed;
		}

		DynamicArray<uint8> classifyExcavatedSamples(const PlanetSystem& planets, PlanetId planet_id, const glm::dvec3& minimum,
			double step, const DynamicArray<uint16>& density)
		{
			DynamicArray<uint8> excavated(lod_sample_count, uint8(0));
			const PlanetTerrainEdits& edits = planets.getPlanet(planet_id).terrain_edits;
			const auto candidates = edits.collectIntersectingEdits(minimum, minimum + glm::dvec3(cells_per_lod * step));
			for(const PlanetTerrainEditReference& reference : candidates)
			{
				const PlanetTerrainEdit& edit = (*edits.pool)[reference.edit_id];
				if(edit.getForce() > 0.0 && !edit.hasMaterialOverride())
				{
					markAffectedSamples({edit.getCenter(), edit.getRadius()}, minimum, step, excavated);
				}
			}
			for(int z = 0; z < samples_per_lod; ++z)
			{
				for(int y = 0; y < samples_per_lod; ++y)
				{
					for(int x = 0; x < samples_per_lod; ++x)
					{
						const size_t sample = sampleIndex(x, y, z);
						if(excavated[sample] == 0 || densityState(density[sample]) != empty_density)
						{
							continue;
						}
						const glm::dvec3 position = minimum + glm::dvec3(x, y, z) * step;
						const double unedited = planets.getPlanetDensity(planet_id, position, PlanetTerrainMode::heightmap, step);
						excavated[sample] = densityState(encodeDensity(unedited, step)) != empty_density;
					}
				}
			}
			return excavated;
		}

		void markSurfaceSamples(const DynamicArray<uint16>& density, const DynamicArray<uint8>& affected,
			const DynamicArray<uint8>& excavated, DynamicArray<uint8>& sample_mask, DynamicArray<uint8>& exterior_mask,
			DynamicArray<uint8>& dirty_materials)
		{
			constexpr size_t row = samples_per_lod;
			constexpr size_t plane = row * row;
			constexpr size_t corner_offsets[8] = {0, 1, row, row + 1, plane, plane + 1, plane + row, plane + row + 1};
			for(int z = 0; z < cells_per_lod; ++z)
			{
				for(int y = 0; y < cells_per_lod; ++y)
				{
					for(int x = 0; x < cells_per_lod; ++x)
					{
						const size_t base = sampleIndex(x, y, z);
						unsigned solid_corners = 0;
						uint8 empty_corner_types = 0;
						bool cell_affected = false;
						for(unsigned corner = 0; corner < 8; ++corner)
						{
							const size_t sample = base + corner_offsets[corner];
							cell_affected |= !affected.empty() && affected[sample] != 0;
							if(densityState(density[sample]) != empty_density)
							{
								solid_corners |= 1U << corner;
							}
							else if(!excavated.empty())
							{
								empty_corner_types |= excavated[sample] != 0 ? solid_density : empty_density;
							}
						}
						const bool mixed_cell = solid_corners != 0 && solid_corners != 0xff;
						for(unsigned corner = 0; corner < 8; ++corner)
						{
							const size_t sample = base + corner_offsets[corner];
							dirty_materials[sample] |= cell_affected;
							if(mixed_cell && (solid_corners & (1U << corner)) != 0)
							{
								sample_mask[sample] = 1;
								exterior_mask[sample] |= empty_corner_types;
							}
						}
					}
				}
			}
			for(uint8& flags : exterior_mask)
			{
				// A corner shared with an excavated face keeps its underground material.
				flags = flags == empty_density;
			}
		}

		void uploadLodSamples(uint32 density_texture, uint32 material_texture, uint32 gradient_texture, int lod,
			const glm::ivec3& first, const glm::ivec3& last, const DynamicArray<uint16>& density,
			const DynamicArray<uint8>& materials, const DynamicArray<uint16>& gradient,
			const glm::ivec3& gradient_first, const glm::ivec3& gradient_last)
		{
			PROFILER_WATCH();
			const glm::ivec3 extent = last - first + glm::ivec3(1);
			const size_t first_index = sampleIndex(first.x, first.y, first.z);
			GLint old_alignment;
			GLint old_row_length;
			GLint old_image_height;
			glGetIntegerv(GL_UNPACK_ALIGNMENT, &old_alignment);
			glGetIntegerv(GL_UNPACK_ROW_LENGTH, &old_row_length);
			glGetIntegerv(GL_UNPACK_IMAGE_HEIGHT, &old_image_height);
			glPixelStorei(GL_UNPACK_ALIGNMENT, 1);
			glPixelStorei(GL_UNPACK_ROW_LENGTH, samples_per_lod);
			glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, samples_per_lod);
			const int atlas_z = lod * samples_per_lod + first.z;
			glTextureSubImage3D(density_texture, 0, first.x, first.y, atlas_z, extent.x, extent.y, extent.z, GL_RED, GL_HALF_FLOAT, density.data() + first_index);
			glTextureSubImage3D(material_texture, 0, first.x, first.y, atlas_z, extent.x, extent.y, extent.z, GL_RED_INTEGER, GL_UNSIGNED_BYTE, materials.data() + first_index);
			if(!gradient.empty() && hasChangedSamples(gradient_first, gradient_last))
			{
				const glm::ivec3 gradient_extent = gradient_last - gradient_first + glm::ivec3(1);
				const size_t gradient_first_index = sampleIndex(gradient_first.x, gradient_first.y, gradient_first.z) * 3;
				const int gradient_atlas_z = lod * samples_per_lod + gradient_first.z;
				glTextureSubImage3D(gradient_texture, 0, gradient_first.x, gradient_first.y, gradient_atlas_z,
					gradient_extent.x, gradient_extent.y, gradient_extent.z, GL_RGB, GL_HALF_FLOAT,
					gradient.data() + gradient_first_index);
			}
			glPixelStorei(GL_UNPACK_ALIGNMENT, old_alignment);
			glPixelStorei(GL_UNPACK_ROW_LENGTH, old_row_length);
			glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, old_image_height);
		}
	}

	ScalarFieldPlanetRenderSystem::ScalarFieldPlanetRenderSystem(World& world) : world(world)
	{
	}

	void ScalarFieldPlanetRenderSystem::init()
	{
		resetWindow();
		if(local_terrain_textures.x != 0)
		{
			return;
		}
		GLint maximum_atlas_side = 0;
		glGetIntegerv(GL_MAX_3D_TEXTURE_SIZE, &maximum_atlas_side);
		const int required_volume_side = samples_per_lod * maximum_lod_count;
		if(maximum_atlas_side < required_volume_side)
		{
			danikk_engine::formatFatalError("Scalar field renderer requires 3D textures of at least % texels per axis", required_volume_side);
		}

		terrain_raycast_shaders[local_terrain_pass].load("scalar_field_planet_lod");
		terrain_raycast_shaders[resolve_terrain_pass].load("scalar_field_planet");
		terrain_raycast_shaders[water_terrain_pass].load("scalar_field_planet_water");
		terrain_composite_shader.load("scalar_field_planet_composite");
		terrain_raycast_shaders[local_terrain_pass].use();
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
		const glm::ivec3 atlas_size(samples_per_lod, samples_per_lod, samples_per_lod * maximum_lod_count);
		allocateVolume(local_terrain_textures.x, GL_R16F, GL_LINEAR, atlas_size);
		allocateVolume(local_terrain_textures.y, GL_R8UI, GL_NEAREST, atlas_size);
		allocateVolume(local_gradient_texture, GL_RGB16F, GL_LINEAR, atlas_size);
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
		resetWindow();
		releaseTerrainFramebuffer();
		releaseTerrainTextures(local_terrain_textures);
		if(local_gradient_texture != 0)
		{
			glDeleteTextures(1, &local_gradient_texture);
			local_gradient_texture = 0;
		}
		fullscreen_mesh.free();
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

	void ScalarFieldPlanetRenderSystem::refreshLod(const PlanetSystem& planets, PlanetId planet_id, int index, int base_lod_level, const glm::dvec3& center, bool rebuild)
	{
		PROFILER_WATCH();
		LodWindow& lod = lod_windows[index];
		const double step = lodStep(base_lod_level + index);
		const glm::dvec3 minimum = center - glm::dvec3(half_side * step);
		DynamicArray<uint8> affected;
		if(!rebuild)
		{
			affected.resize(lod_sample_count, uint8(0));
			bool has_affected_samples = false;
			for(const PlanetTerrainDirtyRegion& region : pending_dirty_regions)
			{
				has_affected_samples |= markAffectedSamples(region, minimum, step, affected);
			}
			if(!has_affected_samples)
			{
				return;
			}
		}
		lod.density.resize(lod_sample_count);
		lod.materials.resize(lod_sample_count);
		glm::ivec3 first_changed = rebuild ? glm::ivec3(0) : glm::ivec3(samples_per_lod);
		glm::ivec3 last_changed = rebuild ? glm::ivec3(cells_per_lod) : glm::ivec3(-1);
		glm::ivec3 first_density_changed = first_changed;
		glm::ivec3 last_density_changed = last_changed;
		int state = 0;
		for(int z = 0; z < samples_per_lod; ++z)
		{
			for(int y = 0; y < samples_per_lod; ++y)
			{
				for(int x = 0; x < samples_per_lod; ++x)
				{
					const size_t sample = sampleIndex(x, y, z);
					if(rebuild || affected[sample] != 0)
					{
						const glm::dvec3 position = minimum + glm::dvec3(x, y, z) * step;
						const double value = planets.getPlanetDensity(planet_id, position, PlanetTerrainMode::cave_field_with_edits, step);
						const uint16 encoded = encodeDensity(value, step);
						if(lod.density[sample] != encoded)
						{
							lod.density[sample] = encoded;
							const glm::ivec3 position(x, y, z);
							first_changed = glm::min(first_changed, position);
							last_changed = glm::max(last_changed, position);
							first_density_changed = glm::min(first_density_changed, position);
							last_density_changed = glm::max(last_density_changed, position);
						}
					}
					state |= densityState(lod.density[sample]);
				}
			}
		}

		DynamicArray<uint8> material_mask(lod_sample_count, uint8(0));
		if(state == mixed_density)
		{
			const DynamicArray<uint8> excavated = index > 0 ? classifyExcavatedSamples(planets, planet_id, minimum, step, lod.density)
				: DynamicArray<uint8>();
			DynamicArray<uint8> exterior_mask(lod_sample_count, uint8(0));
			DynamicArray<uint8> dirty_materials(lod_sample_count, uint8(0));
			markSurfaceSamples(lod.density, affected, excavated, material_mask, exterior_mask, dirty_materials);
			DynamicArray<uint8> resample_mask(lod_sample_count, uint8(0));
			for(size_t sample = 0; sample < lod_sample_count; ++sample)
			{
				if(material_mask[sample] != 0)
				{
					resample_mask[sample] = rebuild || dirty_materials[sample] != 0 || lod.materials[sample] == 0;
					continue;
				}
				if(lod.materials[sample] != 0)
				{
					lod.materials[sample] = 0;
					const int x = static_cast<int>(sample % samples_per_lod);
					const int y = static_cast<int>((sample / samples_per_lod) % samples_per_lod);
					const int z = static_cast<int>(sample / (samples_per_lod * samples_per_lod));
					first_changed = glm::min(first_changed, glm::ivec3(x, y, z));
					last_changed = glm::max(last_changed, glm::ivec3(x, y, z));
				}
			}
			const std::span<const uint8> mask(resample_mask.data(), resample_mask.size());
			const std::span<const uint8> exterior(exterior_mask.data(), exterior_mask.size());
			const std::span<uint8> materials(lod.materials.data(), lod.materials.size());
			planets.getPlanetMaterialChunk(planet_id, minimum, glm::ivec3(samples_per_lod), step,
				PlanetTerrainMode::heightmap_with_edits, materials, first_changed, last_changed, mask, exterior);
		}
		else
		{
			for(size_t sample = 0; sample < lod_sample_count; ++sample)
			{
				if(lod.materials[sample] != 0)
				{
					lod.materials[sample] = 0;
					const int x = static_cast<int>(sample % samples_per_lod);
					const int y = static_cast<int>((sample / samples_per_lod) % samples_per_lod);
					const int z = static_cast<int>(sample / (samples_per_lod * samples_per_lod));
					first_changed = glm::min(first_changed, glm::ivec3(x, y, z));
					last_changed = glm::max(last_changed, glm::ivec3(x, y, z));
				}
			}
		}
		if(glm::all(glm::lessThanEqual(first_changed, last_changed)))
		{
			DynamicArray<uint16> gradient;
			glm::ivec3 gradient_first(samples_per_lod);
			glm::ivec3 gradient_last(-1);
			if(hasChangedSamples(first_density_changed, last_density_changed))
			{
				buildDensityGradient(lod.density, first_density_changed, last_density_changed,
					gradient, gradient_first, gradient_last);
			}
			uploadLodSamples(local_terrain_textures.x, local_terrain_textures.y, local_gradient_texture,
				index, first_changed, last_changed, lod.density, lod.materials, gradient, gradient_first, gradient_last);
		}
		lod.center = center;
		lod.density_state = state;
	}

	void ScalarFieldPlanetRenderSystem::tick()
	{
		PROFILER_WATCH();
		const PlanetSystem& planets = world.getPlanetSystem();
		const WorldBodySystem& bodies = world.getWorldBodySystem();
		const CameraSystem& camera = world.getCameraSystem();
		const glm::dvec3 camera_position = camera.getWorldPosition();
		const PlanetData* selected_planet = nullptr;
		glm::dvec3 window_center(0.0);
		double nearest_surface = std::numeric_limits<double>::infinity();
		double selected_height = 0.0;
		for(const PlanetData& planet : planets.getPlanets())
		{
			const WorldBody& body = bodies.getWorldBody(planet.world_body_id);
			const glm::dvec3 local_camera = glm::conjugate(body.rotation) * (camera_position - body.position);
			const double height = planets.getPlanetHeightAboveSurface(planet.id, local_camera);
			const double distance = std::abs(height);
			if(distance < nearest_surface)
			{
				nearest_surface = distance;
				selected_planet = &planet;
				window_center = local_camera;
				selected_height = height;
			}
		}
		if(selected_planet == nullptr)
		{
			if(sampled_planet_id != 0)
			{
				resetWindow();
			}
			return;
		}
		if(sampled_planet_id != selected_planet->id)
		{
			resetWindow();
			sampled_planet_id = selected_planet->id;
		}
		const bool terrain_changed = selected_planet->terrain_revision != sampled_terrain_revision;
		const bool full_invalidation = terrain_changed && pending_dirty_regions.empty();
		const int base_lod_level = targetLodBaseLevel(selected_height);
		constexpr int lod_count = 3;
		const bool lod_base_changed = base_lod_level != sampled_lod_base_level;
		if(lod_base_changed)
		{
			for(int index = 0; index < lod_count; ++index)
			{
				lod_windows[index].density_state = 0;
			}
			sampled_lod_base_level = base_lod_level;
		}
		bool moved_window = false;
		for(int index = lod_count - 1; index >= 0; --index)
		{
			const LodWindow& lod = lod_windows[index];
			const double step = lodStep(base_lod_level + index);
			const glm::dvec3 offset = glm::abs(window_center - lod.center);
			const bool needs_center = lod.density_state == 0 || glm::any(glm::greaterThan(offset, glm::dvec3(movement_threshold * step)));
			if(index < lod_count && needs_center && !moved_window)
			{
				const glm::dvec3 center = glm::round(window_center / step) * step;
				refreshLod(planets, sampled_planet_id, index, base_lod_level, center, true);
				moved_window = true;
			}
			else if(terrain_changed && lod.density_state != 0)
			{
				refreshLod(planets, sampled_planet_id, index, base_lod_level, lod.center, full_invalidation);
			}
		}
		sampled_terrain_revision = selected_planet->terrain_revision;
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
			const glm::dvec3 camera_position = inverse_rotation * (camera.getWorldPosition() - body.position);
			const glm::vec3 front(inverse_rotation * glm::dvec3(camera.getFront()));
			const glm::vec3 up(inverse_rotation * glm::dvec3(camera.getUp()));
			const glm::vec3 right = glm::normalize(glm::cross(front, up));
			const float vertical_scale = std::tan(glm::radians(camera.vertical_fov_degrees) * 0.5f);
			const glm::vec3 ray_right = right * (vertical_scale * screen_ratio_gz);
			const glm::vec3 ray_up = up * vertical_scale;
			const PlanetSettings& planet_settings = world.getPlanetSystem().getPlanetSettings(planet->settings_id);
			const bool camera_inside_terrain = world.getPlanetSystem().getPlanetDensity(planet->id, camera_position,
				PlanetTerrainMode::cave_field_with_edits) > 0.0;
			const double terrain_ray_distance = terrainRayDistance(*planet, planet_settings, camera_position);
			const double height_above_surface = world.getPlanetSystem().getPlanetHeightAboveSurface(planet->id, camera_position);
		const int base_lod_level = targetLodBaseLevel(height_above_surface);
		constexpr int lod_count = 3;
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
				const glm::dvec3 offset = camera_position - lod.center;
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

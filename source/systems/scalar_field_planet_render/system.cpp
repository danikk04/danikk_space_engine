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
		constexpr int cells_per_lod = 16;
		constexpr int samples_per_lod = cells_per_lod + 1;
		constexpr int half_side = cells_per_lod / 2;
		constexpr int movement_threshold = cells_per_lod / 4;
		constexpr int transition_cells = 1;
		constexpr int global_samples = 256;
		constexpr double global_half_side = (global_samples - 1) * 0.5;
		constexpr size_t lod_sample_count = samples_per_lod * samples_per_lod * samples_per_lod;
		constexpr unsigned material_layer_count = default_materials::dirt + 1;
		constexpr int empty_density = 1;
		constexpr int solid_density = 2;
		constexpr int mixed_density = empty_density | solid_density;

		double lodStep(int lod)
		{
			return std::ldexp(1.0, lod);
		}

		double terrainReliefBound(const PlanetSettings& settings)
		{
			return 24000.0 * settings.radius / default_planet_radius;
		}

		double globalReferenceRadius(const PlanetSettings& settings)
		{
			return glm::max(settings.radius, settings.core_radius);
		}

		double globalStep(const PlanetSettings& settings)
		{
			// Two cells of padding keep all six faces outside the surface.
			return (globalReferenceRadius(settings) + terrainReliefBound(settings)) / (global_half_side - 2.0);
		}

		double terrainRayDistance(const PlanetData& planet, const PlanetSettings& settings, const glm::dvec3& camera_position)
		{
			// Allow for the procedural height range on both sides of the nominal sphere.
			const double relief = terrainReliefBound(settings);
			const double inner_radius = glm::max(0.0, settings.radius - relief);
			double outer_radius = globalReferenceRadius(settings) + relief;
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

		int activeLodCount(const CameraSystem& camera, double terrain_ray_distance, int capacity)
		{
			const double vertical_scale = std::tan(glm::radians(camera.vertical_fov_degrees) * 0.5);
			const double horizontal_scale = vertical_scale * screen_ratio_gz;
			const double object_view_distance = camera.far_clip_distance * std::sqrt(1.0 + vertical_scale * vertical_scale + horizontal_scale * horizontal_scale);
			const double view_distance = glm::max(object_view_distance, terrain_ray_distance);
			int count = 4;
			while(count < capacity && lodStep(count - 1) * (half_side - movement_threshold) < view_distance)
			{
				++count;
			}
			return count;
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

		void buildGlobalReliefTexture(uint32& texture, const PlanetSystem& planets, const PlanetData& planet)
		{
			PROFILER_WATCH();
			const PlanetSettings& settings = planets.getPlanetSettings(planet.settings_id);
			const double step = globalStep(settings);
			const double reference_radius = globalReferenceRadius(settings);
			const double sampling_band = terrainReliefBound(settings) + 2.0 * step;
			const double inner_radius = glm::max(0.0, reference_radius - sampling_band);
			const double outer_radius = reference_radius + sampling_band;
			const double inner_squared = inner_radius * inner_radius;
			const double outer_squared = outer_radius * outer_radius;
			// Store relief relative to the reference sphere. Interpolating the sphere itself sinks the shoreline.
			DynamicArray<uint16> relief(size_t(global_samples) * global_samples * global_samples, uint16(0));
			size_t sample = 0;
			for(int z = 0; z < global_samples; ++z)
			{
				for(int y = 0; y < global_samples; ++y)
				{
					for(int x = 0; x < global_samples; ++x, ++sample)
					{
						const glm::dvec3 position = (glm::dvec3(x, y, z) - global_half_side) * step;
						const double squared_radius = glm::dot(position, position);
						if(squared_radius >= inner_squared && squared_radius <= outer_squared)
						{
							const double value = planets.getPlanetDensity(planet.id, position, PlanetTerrainMode::cave_field, step);
							const double base_density = reference_radius - std::sqrt(squared_radius);
							relief[sample] = encodeDensity(value - base_density, step);
						}
					}
				}
			}
			allocateVolume(texture, GL_R16F, GL_LINEAR, glm::ivec3(global_samples));
			glTextureSubImage3D(texture, 0, 0, 0, 0, global_samples, global_samples, global_samples, GL_RED, GL_HALF_FLOAT, relief.data());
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

		void uploadLodSamples(uint32 density_texture, uint32 material_texture, int lod,
			const glm::ivec3& first, const glm::ivec3& last, const DynamicArray<uint16>& density, const DynamicArray<uint8>& materials)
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
			glPixelStorei(GL_UNPACK_ALIGNMENT, old_alignment);
			glPixelStorei(GL_UNPACK_ROW_LENGTH, old_row_length);
			glPixelStorei(GL_UNPACK_IMAGE_HEIGHT, old_image_height);
		}
	}

	ScalarFieldPlanetRenderSystem::ScalarFieldPlanetRenderSystem(World& world) : world(world), density_textures(0, 65)
	{
	}

	void ScalarFieldPlanetRenderSystem::init()
	{
		resetWindow();
		if(density_textures[0] != 0)
		{
			return;
		}
		GLint maximum_atlas_side = 0;
		glGetIntegerv(GL_MAX_3D_TEXTURE_SIZE, &maximum_atlas_side);
		const int required_volume_side = glm::max(global_samples, samples_per_lod * maximum_lod_count);
		if(maximum_atlas_side < required_volume_side)
		{
			danikk_engine::formatFatalError("Scalar field renderer requires 3D textures of at least % texels per axis", required_volume_side);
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
		const glm::ivec3 atlas_size(samples_per_lod, samples_per_lod, samples_per_lod * maximum_lod_count);
		allocateVolume(density_textures[0], GL_R16F, GL_LINEAR, atlas_size);
		allocateVolume(material_texture, GL_R8UI, GL_NEAREST, atlas_size);
	}

	void ScalarFieldPlanetRenderSystem::resetWindow()
	{
		sampled_planet_id = 0;
		sampled_terrain_revision = 0;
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
		if(density_textures[0] != 0)
		{
			glDeleteTextures(static_cast<GLsizei>(density_textures.size()), density_textures.data());
			for(uint32& texture : density_textures)
			{
				texture = 0;
			}
			glDeleteTextures(1, &material_texture);
			fullscreen_mesh.free();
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
		uint32& texture = density_textures[planet_id];
		if(texture != 0)
		{
			glDeleteTextures(1, &texture);
			texture = 0;
		}
		if(planet_id == sampled_planet_id)
		{
			resetWindow();
		}
	}

	void ScalarFieldPlanetRenderSystem::refreshLod(const PlanetSystem& planets, PlanetId planet_id, int index, const glm::dvec3& center, bool rebuild)
	{
		PROFILER_WATCH();
		LodWindow& lod = lod_windows[index];
		const double step = lodStep(index);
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
							first_changed = glm::min(first_changed, glm::ivec3(x, y, z));
							last_changed = glm::max(last_changed, glm::ivec3(x, y, z));
						}
					}
					state |= densityState(lod.density[sample]);
				}
			}
		}

		DynamicArray<uint8> material_mask(lod_sample_count, uint8(0));
		DynamicArray<MaterialId> materials;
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
				resample_mask[sample] = material_mask[sample] != 0 && (rebuild || dirty_materials[sample] != 0 || lod.materials[sample] == 0);
			}
			const std::span<const uint8> mask(resample_mask.data(), resample_mask.size());
			const std::span<const uint8> exterior(exterior_mask.data(), exterior_mask.size());
			materials = planets.getPlanetMaterialChunk(planet_id, minimum, glm::ivec3(samples_per_lod), step, PlanetTerrainMode::heightmap_with_edits, mask, exterior);
		}
		for(int z = 0; z < samples_per_lod; ++z)
		{
			for(int y = 0; y < samples_per_lod; ++y)
			{
				for(int x = 0; x < samples_per_lod; ++x)
				{
					const size_t sample = sampleIndex(x, y, z);
					uint8 material = 0;
					if(material_mask[sample] != 0)
					{
						const MaterialId id = materials[sample];
						material = id == default_materials::void_material ? lod.materials[sample]
							: static_cast<uint8>(id < material_layer_count ? id : default_materials::stone);
					}
					if(lod.materials[sample] != material)
					{
						lod.materials[sample] = material;
						first_changed = glm::min(first_changed, glm::ivec3(x, y, z));
						last_changed = glm::max(last_changed, glm::ivec3(x, y, z));
					}
				}
			}
		}
		if(glm::all(glm::lessThanEqual(first_changed, last_changed)))
		{
			uploadLodSamples(density_textures[0], material_texture, index, first_changed, last_changed, lod.density, lod.materials);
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
		for(const PlanetData& planet : planets.getPlanets())
		{
			const WorldBody& body = bodies.getWorldBody(planet.world_body_id);
			const glm::dvec3 local_camera = glm::conjugate(body.rotation) * (camera_position - body.position);
			const double distance = std::abs(planets.getPlanetHeightAboveSurface(planet.id, local_camera));
			if(distance < nearest_surface)
			{
				nearest_surface = distance;
				selected_planet = &planet;
				window_center = local_camera;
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
		uint32& global_texture = density_textures[sampled_planet_id];
		if(global_texture == 0)
		{
			buildGlobalReliefTexture(global_texture, planets, *selected_planet);
		}

		const bool terrain_changed = selected_planet->terrain_revision != sampled_terrain_revision;
		const bool full_invalidation = terrain_changed && pending_dirty_regions.empty();
		const PlanetSettings& planet_settings = planets.getPlanetSettings(selected_planet->settings_id);
		const double terrain_ray_distance = terrainRayDistance(*selected_planet, planet_settings, window_center);
		const int lod_count = activeLodCount(camera, terrain_ray_distance, maximum_lod_count);
		bool moved_window = false;
		for(int index = maximum_lod_count - 1; index >= 0; --index)
		{
			const LodWindow& lod = lod_windows[index];
			const double step = lodStep(index);
			const glm::dvec3 offset = glm::abs(window_center - lod.center);
			const bool needs_center = lod.density_state == 0 || glm::any(glm::greaterThan(offset, glm::dvec3(movement_threshold * step)));
			if(index < lod_count && needs_center && !moved_window)
			{
				const glm::dvec3 center = glm::round(window_center / step) * step;
				refreshLod(planets, sampled_planet_id, index, center, true);
				moved_window = true;
			}
			else if(terrain_changed && lod.density_state != 0)
			{
				refreshLod(planets, sampled_planet_id, index, lod.center, full_invalidation);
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
			const double terrain_ray_distance = terrainRayDistance(*planet, planet_settings, camera_position);
			const int lod_count = activeLodCount(camera, terrain_ray_distance, maximum_lod_count);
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
				const double step = lodStep(index);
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

			const uint32 global_texture = density_textures[planet->id];
			if(global_texture != 0)
			{
				resizeTerrainFramebuffer(glm::max(viewport_size / 2, glm::ivec2(1)));
				glBindFramebuffer(GL_DRAW_FRAMEBUFFER, terrain_framebuffer);
				glViewport(0, 0, terrain_framebuffer_size.x, terrain_framebuffer_size.y);
				const GLfloat empty_color[4] = {};
				const GLfloat far_depth = 1.0f;
				glClearBufferfv(GL_COLOR, 0, empty_color);
				glClearBufferfv(GL_DEPTH, 0, &far_depth);
				// Far terrain writes the background depth in both terrain passes.
				glDepthFunc(GL_LEQUAL);
				const bool blend_was_enabled = glIsEnabled(GL_BLEND);
				// Store straight alpha so a ray that exits shallow water can blend with the scene once.
				glDisable(GL_BLEND);

				raycast_shader.use();
				camera.applyProjection();
				glUniform3f(11, front.x, front.y, front.z);
				glUniform3f(12, ray_right.x, ray_right.y, ray_right.z);
				glUniform3f(13, ray_up.x, ray_up.y, ray_up.z);
				glUniform1f(15, camera.near_clip_distance);
				glUniform1f(16, camera.far_clip_distance);
				glUniform4fv(25, lod_count, &windows[0].x);
				glUniform1iv(57, lod_count, states);
				glUniform1i(89, first_raycast_lod);
				glUniform1i(90, lod_count);
				glUniform3fv(91, lod_count, &window_minimums[0].x);
				glUniform3fv(123, lod_count, &window_maximums[0].x);
				glUniform1f(155, static_cast<float>(terrain_ray_distance));
				const double camera_radius = glm::length(camera_position);
				const glm::vec3 sea_up(camera_radius > 0.0 ? camera_position / camera_radius : glm::dvec3(0.0, 0.0, 1.0));
				glUniform4f(156, sea_up.x, sea_up.y, sea_up.z, static_cast<float>(planet_settings.radius));
				glUniform1f(157, static_cast<float>(camera_radius - planet_settings.radius));
				const double global_step = globalStep(planet_settings);
				const glm::vec3 global_origin(camera_position / global_step + global_half_side);
				const double reference_radius = globalReferenceRadius(planet_settings);
				const double shell_half_width = terrainReliefBound(planet_settings) + std::sqrt(3.0) * global_step;
				glUniform4f(158, global_origin.x, global_origin.y, global_origin.z, static_cast<float>(global_step));
				glUniform3f(159, static_cast<float>(reference_radius), static_cast<float>(shell_half_width), static_cast<float>(camera_radius - reference_radius));
				glUniform3d(160, camera_position.x, camera_position.y, camera_position.z);
				glBindTextureUnit(0, density_textures[0]);
				glBindTextureUnit(1, material_texture);
				glBindTextureUnit(10, global_texture);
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
				glEnable(GL_BLEND);
				glBindTextureUnit(0, terrain_color_texture);
				glBindTextureUnit(1, terrain_depth_texture);
				fullscreen_mesh.draw();
				if(!blend_was_enabled)
				{
					glDisable(GL_BLEND);
				}
				glDepthFunc(GL_LESS);
			}
		}
		static_asset_collection.base3d_shader.use();
		camera.applyProjection();
		camera.applyViewMatrix();
	}
}

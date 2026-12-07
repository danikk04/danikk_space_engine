#include <cmath>
#include <cstring>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_lod_window_manager.h>
#include <danikk_space_engine/render/planet_render_selector.h>
#include <danikk_space_engine/render/raycast_uniform_loader.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	void RaycastUniformLoader::load(const PlanetRenderSelector& planet_selector,
		const PlanetLodWindowManager& lod_window_manager, uint32 framebuffer_width,
		uint32 framebuffer_height, uint32 raycast_width, uint32 raycast_height, PlanetRenderUniforms& uniforms,
		std::span<int32> chunk_cache_slots)
	{
		if(chunk_cache_slots.size() != PlanetLodWindowManager::lod_count * 27)
		{
			formatFatalError("RaycastUniformLoader received an invalid chunk-slot map size");
		}
		uniforms = {};
		CameraSystem& camera = getCameraSystem();
		const WorldBody& planet_body = getWorldBodySystem().getWorldBody(
			getPlanetSystem().getPlanet(planet_selector.getSampledPlanetId()).world_body_id);
		const WorldBody& camera_body = getWorldBodySystem().getWorldBody(camera.getWorldBodyId());
		const glm::dquat world_to_planet = glm::conjugate(planet_body.rotation);
		const glm::vec3 right = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getRight()));
		const glm::vec3 up = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getUp()));
		const glm::vec3 front = glm::vec3(world_to_planet * camera_body.rotation * glm::dvec3(camera.getFront()));
		const double camera_height = planet_selector.getSampledCameraHeight();
		constexpr double base_voxel_step = 1.0;
		const PlanetSettings& settings = getPlanetSystem().getPlanetSettings(
			getPlanetSystem().getPlanet(planet_selector.getSampledPlanetId()).settings_id);
		const double relief = settings.maximum_terrain_relief * settings.radius / settings.terrain_noise_reference_radius;
		double outer_radius = settings.radius + relief;
		const PlanetData& planet = getPlanetSystem().getPlanet(planet_selector.getSampledPlanetId());
		for(PlanetTerrainEditId edit_id : planet.terrain_edits.ids)
		{
			if(planet.terrain_edits.records.isOccupied(edit_id))
			{
				outer_radius = glm::max(outer_radius,
					planet.terrain_edits.records[edit_id].getMaximumRadiusFromOrigin(1.0));
			}
		}
		const double lod_limit = 40.0 * std::ldexp(base_voxel_step,
			planet_selector.getSampledBaseLod() + static_cast<int>(PlanetLodWindowManager::lod_count) - 1);
		uniforms.camera_right = right;
		uniforms.camera_tan_half_vertical_fov = std::tan(glm::radians(camera.vertical_fov_degrees) * 0.5f);
		uniforms.camera_up = up;
		uniforms.camera_aspect_ratio = framebuffer_width / static_cast<float>(glm::max(1u, framebuffer_height));
		uniforms.camera_front = front;
		uniforms.ray_max_distance = static_cast<float>(lod_limit);
		uniforms.planet_local_camera_position = glm::vec3(planet_selector.getSampledCameraPosition());
		uniforms.planet_outer_radius = static_cast<float>(outer_radius);
		const double camera_radius = glm::length(planet_selector.getSampledCameraPosition());
		const glm::dvec3 radial_up = camera_radius > 0.0
			? planet_selector.getSampledCameraPosition() / camera_radius : glm::dvec3(0.0, 1.0, 0.0);
		uniforms.camera_radial_up = glm::vec3(radial_up);
		uniforms.camera_height_above_outer_radius = static_cast<float>(camera_radius - outer_radius);
		const glm::dvec3 material_origin = planet_selector.getSampledCameraPosition()
			- glm::floor(planet_selector.getSampledCameraPosition() / 32.0) * 32.0;
		uniforms.material_texture_origin = glm::vec3(material_origin);
		uniforms.camera_height_above_surface = static_cast<float>(camera_height);
		int mask = 0;
		int minimum_active_lod = -1;
		for(int32& slot : chunk_cache_slots)
		{
			slot = -1;
		}
		for(uint32 index = 0; index < PlanetLodWindowManager::lod_count; ++index)
		{
			const PlanetLodWindowManager::Window& lod = lod_window_manager.getWindow(index);
			const double step = std::ldexp(base_voxel_step,
				planet_selector.getSampledBaseLod() + static_cast<int>(index));
			const glm::dvec3 relative_origin = lod.origin - planet_selector.getSampledCameraPosition();
			uniforms.lod[index].origin = glm::vec3(relative_origin);
			uniforms.lod[index].voxel_step = static_cast<float>(step);
			if(lod.ready && lod.planet_id == planet_selector.getSampledPlanetId()
				&& lod.lod_level == planet_selector.getSampledBaseLod() + static_cast<int>(index)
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
		uniforms.raycast_width = raycast_width;
		uniforms.raycast_height = raycast_height;
	}
}

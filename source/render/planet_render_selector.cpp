#include <cmath>
#include <limits>

#include <danikk_space_engine/render/planet_lod_window_manager.h>
#include <danikk_space_engine/render/planet_render_selector.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	PlanetRenderSelector::PlanetRenderSelector()
		: sampled_planet_id(0), sampled_base_lod(0), sampled_camera_position(0.0),
		  sampled_camera_height(0.0), sampled_terrain_revision(0), has_render_target(false)
	{
	}

	PlanetRenderSelector& getPlanetRenderSelector()
	{
		static PlanetRenderSelector selector;
		return selector;
	}

	void PlanetRenderSelector::shutdown()
	{
		sampled_planet_id = 0;
		sampled_base_lod = 0;
		sampled_camera_position = glm::dvec3(0.0);
		sampled_camera_height = 0.0;
		sampled_terrain_revision = 0;
		has_render_target = false;
	}

	void PlanetRenderSelector::tick()
	{
		CameraSystem& camera = getCameraSystem();
		const PlanetSystem& planet_system = getPlanetSystem();
		const WorldBodySystem& body_system = getWorldBodySystem();
		const glm::dvec3 world_camera_position = camera.getWorldPosition();
		const PlanetData* selected_planet = nullptr;
		glm::dvec3 selected_local_camera(0.0);
		double selected_height = std::numeric_limits<double>::infinity();
		for(const PlanetData& planet : planet_system.getPlanets())
		{
			const WorldBody& body = body_system.getWorldBody(planet.world_body_id);
			const glm::dvec3 local_position = glm::conjugate(body.rotation)
				* (world_camera_position - body.position);
			const double height = planet_system.getPlanetHeightAboveSurface(planet.id, local_position);
			if(std::abs(height) < std::abs(selected_height))
			{
				selected_planet = &planet;
				selected_local_camera = local_position;
				selected_height = height;
			}
		}
		if(selected_planet == nullptr)
		{
			sampled_planet_id = 0;
			sampled_camera_height = 0.0;
			has_render_target = false;
			return;
		}
		const PlanetSettings& settings = planet_system.getPlanetSettings(selected_planet->settings_id);
		const int maximum_lod = PlanetLodWindowManager::maximumVisibleLod(settings.radius);
		const int base_lod = targetBaseLod(selected_height, maximum_lod);
		const bool changed_planet = sampled_planet_id != selected_planet->id;
		const bool changed_target = changed_planet || sampled_base_lod != base_lod
			|| sampled_terrain_revision != selected_planet->terrain_revision;
		if(changed_target)
		{
			sampled_planet_id = selected_planet->id;
			sampled_base_lod = base_lod;
			sampled_terrain_revision = selected_planet->terrain_revision;
		}
		sampled_camera_position = selected_local_camera;
		sampled_camera_height = selected_height;
		has_render_target = true;
		// Keep the coarsest window near the surface when the actual camera is beyond its reach.
		const double maximum_window_altitude = 0.25 * PlanetLodWindowManager::cells_per_lod
			* PlanetLodWindowManager::voxelStep(maximum_lod);
		glm::dvec3 window_position = selected_local_camera;
		if(selected_height > maximum_window_altitude && glm::dot(selected_local_camera, selected_local_camera) > 0.0)
		{
			window_position -= glm::normalize(selected_local_camera) * (selected_height - maximum_window_altitude);
		}
		getPlanetLodWindowManager().ensureGenerationJobs(*selected_planet, base_lod, window_position, selected_local_camera);
	}

	PlanetId PlanetRenderSelector::getSampledPlanetId() const
	{
		return sampled_planet_id;
	}

	int PlanetRenderSelector::getSampledBaseLod() const
	{
		return sampled_base_lod;
	}

	const glm::dvec3& PlanetRenderSelector::getSampledCameraPosition() const
	{
		return sampled_camera_position;
	}

	double PlanetRenderSelector::getSampledCameraHeight() const
	{
		return sampled_camera_height;
	}

	bool PlanetRenderSelector::hasRenderTarget() const
	{
		return has_render_target;
	}

	int PlanetRenderSelector::targetBaseLod(double height, int maximum_lod)
	{
		if(height <= 0.0)
		{
			return 0;
		}
		constexpr double base_window_width = 2.0 * PlanetLodWindowManager::base_window_radius;
		const double scale = glm::max(height, base_window_width) / base_window_width;
		return glm::clamp(static_cast<int>(std::floor(std::log2(scale))), 0, maximum_lod);
	}
}

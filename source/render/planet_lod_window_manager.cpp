#include <cmath>
#include <utility>

#include <danikk_space_engine/render/planet_bvh.h>
#include <danikk_space_engine/render/planet_lod_window_manager.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	PlanetLodWindowManager& getPlanetLodWindowManager()
	{
		static PlanetLodWindowManager manager;
		return manager;
	}

	PlanetLodWindowManager::PlanetLodWindowManager()
	{
		windows.resize(lod_count);
	}

	void PlanetLodWindowManager::shutdown()
	{
		lod_generator.shutdown();
		for(Window& window : windows)
		{
			window = {};
		}
		published_bvh.store(nullptr, std::memory_order_release);
		bvh_planet_id = 0;
		bvh_base_lod = -1;
		bvh_dirty = true;
	}

	std::shared_ptr<const PlanetLodWindowManager::BvhSnapshot> PlanetLodWindowManager::getBvhSnapshot() const
	{
		return published_bvh.load(std::memory_order_acquire);
	}

	void PlanetLodWindowManager::installResult(PlanetLodGenerator::Result& result, uint32 destination_index)
	{
		Window& window = windows[destination_index];
		const bool same_window = window.ready && window.planet_id == result.planet->id
			&& window.lod_level == result.lod_level && window.origin == result.origin;
		if(same_window && result.terrain_revision <= window.terrain_revision)
		{
			return;
		}
		window.required_revision = same_window ? glm::max(window.required_revision, result.terrain_revision)
			: result.planet->terrain_revision;
		window.origin = result.origin;
		window.lod_level = result.lod_level;
		window.planet_id = result.planet->id;
		window.terrain_revision = result.terrain_revision;
		window.surfaces = std::move(result.surfaces);
		window.ready = true;
		bvh_dirty = true;
	}

	void PlanetLodWindowManager::terrainEdited(PlanetId planet_id, uint64 revision, const glm::dvec3& center, double radius)
	{
		for(Window& window : windows)
		{
			if(!window.ready || window.planet_id != planet_id)
			{
				continue;
			}
			const double step = std::ldexp(1.0, window.lod_level);
			const glm::dvec3 lower = window.origin - glm::dvec3(step);
			const glm::dvec3 upper = window.origin + glm::dvec3(samples_per_lod * step);
			const glm::dvec3 delta = center - glm::clamp(center, lower, upper);
			if(glm::dot(delta, delta) <= radius * radius)
			{
				window.required_revision = revision;
			}
		}
	}

	size_t PlanetLodWindowManager::sampleIndex(uint32 x, uint32 y, uint32 z)
	{
		return (static_cast<size_t>(z) * samples_per_lod + y) * samples_per_lod + x;
	}

	glm::dvec3 PlanetLodWindowManager::lodOrigin(int level, const glm::dvec3& camera_position,
		double block_sample_count)
	{
		const double step = std::ldexp(1.0, level);
		const double block_size = block_sample_count * step;
		const glm::dvec3 snapped_center = glm::floor(camera_position / block_size + glm::dvec3(0.5)) * block_size;
		return snapped_center - glm::dvec3(23.5 * step);
	}

	void PlanetLodWindowManager::invalidateInactiveWindows(PlanetId planet_id, int base_lod,
		const glm::dvec3& camera_position)
	{
		if(planet_id == 0 && bvh_planet_id != 0)
		{
			published_bvh.store(nullptr, std::memory_order_release);
			bvh_planet_id = 0;
			bvh_dirty = true;
		}
		for(Window& window : windows)
		{
			if(!window.ready)
			{
				continue;
			}
			bool requested = false;
			for(uint32 index = 0; index < lod_count; ++index)
			{
				const int requested_level = base_lod + static_cast<int>(index);
				if(window.planet_id == planet_id && window.lod_level == requested_level
					&& window.origin == lodOrigin(requested_level, camera_position, block_samples))
				{
					requested = true;
					break;
				}
			}
			if(!requested)
			{
				window.ready = false;
				bvh_dirty = true;
			}
		}
	}

	void PlanetLodWindowManager::pollGenerationJobs(PlanetId active_planet_id, int active_base_lod,
		const glm::dvec3& active_camera_position)
	{
		PlanetLodGenerator::Result result;
		while(lod_generator.takeCompleted(result))
		{
			const int destination_index = result.lod_level - active_base_lod;
			if(!result.succeeded || result.planet == nullptr || result.planet->id != active_planet_id
				|| destination_index < 0 || destination_index >= static_cast<int>(lod_count)
				|| result.origin != lodOrigin(result.lod_level, active_camera_position, block_samples))
			{
				continue;
			}
			installResult(result, static_cast<uint32>(destination_index));
		}
	}

	void PlanetLodWindowManager::ensureGenerationJobs(const PlanetData& planet, int base_lod,
		const glm::dvec3& camera_position)
	{
		const uint64 revision = planet.terrain_revision;
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(planet.settings_id);
		const double relief = settings.maximum_terrain_relief * settings.radius / settings.terrain_noise_reference_radius;
		const int maximum_lod = static_cast<int>(std::ceil(std::log2(glm::max(1.0, (settings.radius + relief) / 23.5))));
		invalidateInactiveWindows(planet.id, base_lod, camera_position);
		for(uint32 index = 0; index < lod_count; ++index)
		{
			const int level = base_lod + static_cast<int>(index);
			if(level > maximum_lod)
			{
				continue;
			}
			const glm::dvec3 origin = lodOrigin(level, camera_position, block_samples);
			Window& window = windows[index];
			if(window.ready && window.planet_id == planet.id && window.terrain_revision >= window.required_revision
				&& window.lod_level == level && window.origin == origin)
			{
				continue;
			}
			if(lod_generator.hasMatchingJob(planet, revision, level, origin))
			{
				continue;
			}
			const double step = std::ldexp(1.0, level);
			lod_generator.startJob(index, planet, origin, step, level, revision);
		}
		rebuildUnifiedBvh(planet.id, base_lod, camera_position);
	}

	void PlanetLodWindowManager::rebuildUnifiedBvh(PlanetId active_planet_id, int active_base_lod,
		const glm::dvec3& camera_position)
	{
		const double anchor_step = std::ldexp(1024.0, active_base_lod);
		const glm::dvec3 next_anchor = glm::floor(camera_position / anchor_step + glm::dvec3(0.5)) * anchor_step;
		if(bvh_planet_id != active_planet_id || bvh_base_lod != active_base_lod || bvh_anchor != next_anchor)
		{
			bvh_planet_id = active_planet_id;
			bvh_base_lod = active_base_lod;
			bvh_anchor = next_anchor;
			bvh_dirty = true;
		}
		if(!bvh_dirty)
		{
			return;
		}
		DynamicArray<PlanetBvhSurface> surfaces;
		for(uint32 index = 0; index < lod_count; ++index)
		{
			Window& window = windows[index];
			const int expected_level = active_base_lod + static_cast<int>(index);
			const glm::dvec3 expected_origin = lodOrigin(expected_level, camera_position, block_samples);
			if(!window.ready || window.planet_id != active_planet_id || window.lod_level != expected_level
				|| window.origin != expected_origin)
			{
				continue;
			}
			const glm::dvec3 origin_offset = window.origin - bvh_anchor;
			for(const PlanetBvhSurface& window_surface : window.surfaces)
			{
				PlanetBvhSurface surface = window_surface;
				surface.point_radius = glm::vec4(glm::vec3(origin_offset + glm::dvec3(window_surface.point_radius)),
					window_surface.point_radius.w);
				surfaces.push(surface);
			}
		}
		auto snapshot = std::make_shared<BvhSnapshot>();
		snapshot->anchor = bvh_anchor;
		snapshot->planet_id = active_planet_id;
		snapshot->root_index = PlanetBvhBuilder::build(surfaces, snapshot->nodes);
		snapshot->revision = ++bvh_revision;
		published_bvh.store(std::move(snapshot), std::memory_order_release);
		bvh_dirty = false;
	}
}

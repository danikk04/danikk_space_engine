#include <cmath>
#include <limits>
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
			const double step = voxelStep(window.lod_level);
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

	double PlanetLodWindowManager::voxelStep(int level)
	{
		return std::ldexp(base_voxel_step, level);
	}

	int PlanetLodWindowManager::maximumLod(double planet_outer_radius)
	{
		return static_cast<int>(std::ceil(std::log2(glm::max(1.0, planet_outer_radius / base_window_radius))));
	}

	glm::dvec3 PlanetLodWindowManager::lodOrigin(int level, const glm::dvec3& camera_position)
	{
		const double step = voxelStep(level);
		const double block_size = cells_per_block * step;
		const glm::dvec3 snapped_center = glm::floor(camera_position / block_size + glm::dvec3(0.5)) * block_size;
		return snapped_center - glm::dvec3(0.5 * cells_per_lod * step);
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
					&& window.origin == lodOrigin(requested_level, camera_position))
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
				|| result.origin != lodOrigin(result.lod_level, active_camera_position))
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
		const int maximum_lod = maximumLod(settings.radius + relief);
		invalidateInactiveWindows(planet.id, base_lod, camera_position);
		for(uint32 index = 0; index < lod_count; ++index)
		{
			const int level = base_lod + static_cast<int>(index);
			if(level > maximum_lod)
			{
				continue;
			}
			const glm::dvec3 origin = lodOrigin(level, camera_position);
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
			const double step = voxelStep(level);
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
		auto snapshot = std::make_shared<BvhSnapshot>();
		snapshot->anchor = bvh_anchor;
		snapshot->planet_id = active_planet_id;
		snapshot->base_lod = active_base_lod;
		uint32 window_roots[lod_count];
		size_t window_root_count = 0;
		for(uint32 index = 0; index < lod_count; ++index)
		{
			Window& window = windows[index];
			const int expected_level = active_base_lod + static_cast<int>(index);
			const glm::dvec3 expected_origin = lodOrigin(expected_level, camera_position);
			if(!window.ready || window.planet_id != active_planet_id || window.lod_level != expected_level
				|| window.origin != expected_origin)
			{
				continue;
			}
			const double step = voxelStep(expected_level);
			const double half_extent = 0.5 * cells_per_lod * step;
			const glm::dvec3 origin_offset = window.origin - bvh_anchor;
			// Keep coarse fallback in the outermost cell where the finer window ends.
			snapshot->window_coverage[index] = glm::vec4(glm::vec3(origin_offset + glm::dvec3(half_extent)),
				static_cast<float>(half_extent - step));
			const double block_size = cells_per_block * step;
			const uint32 root = PlanetBvhBuilder::appendWindow(snapshot->nodes,
				std::span<const PlanetBvhSurface>(window.surfaces.data(), window.surfaces.size()),
				origin_offset, block_size, std::span<const glm::vec4>(snapshot->window_coverage, index));
			if(root != std::numeric_limits<uint32>::max())
			{
				window_roots[window_root_count++] = root;
			}
		}
		snapshot->root_index = PlanetBvhBuilder::finish(snapshot->nodes, std::span(window_roots, window_root_count));
		snapshot->revision = ++bvh_revision;
		published_bvh.store(std::move(snapshot), std::memory_order_release);
		bvh_dirty = false;
	}
}

#include <cmath>
#include <limits>
#include <utility>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_bvh.h>
#include <danikk_space_engine/render/planet_lod_window_manager.h>
#include <danikk_space_engine/render/raycast_frame_resources.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	PlanetLodWindowManager& getPlanetLodWindowManager()
	{
		static PlanetLodWindowManager manager;
		return manager;
	}

	PlanetLodWindowManager::PlanetLodWindowManager() = default;

	void PlanetLodWindowManager::shutdown()
	{
		lod_generator.shutdown();
		windows.resize(0);
		bvh_nodes.resize(0);
		published_bvh.store(nullptr, std::memory_order_release);
		bvh_planet_id = 0;
		bvh_root_index = -1;
		bvh_dirty = true;
	}

	std::shared_ptr<const PlanetLodWindowManager::BvhSnapshot> PlanetLodWindowManager::getBvhSnapshot() const
	{
		return published_bvh.load(std::memory_order_acquire);
	}

	PlanetLodWindowManager::Window* PlanetLodWindowManager::findWindow(int level, const glm::dvec3& origin)
	{
		for(Window& window : windows)
		{
			if(window.lod_level == level && window.origin == origin)
			{
				return &window;
			}
		}
		return nullptr;
	}

	void PlanetLodWindowManager::retireWindow(Window& window)
	{
		if(window.root_index >= 0)
		{
			// Leave retired nodes allocated. The shader skips this branch using its medium mask.
			bvh_nodes[window.root_index].visible_octant_mask = 0u;
			window.root_index = -1;
			bvh_dirty = true;
		}
		window.ready = false;
	}

	void PlanetLodWindowManager::installResult(const PlanetLodGenerator::Result& result)
	{
		Window* window = findWindow(result.lod_level, result.origin);
		if(window != nullptr && window->ready && result.terrain_revision <= window->terrain_revision)
		{
			return;
		}
		if(window == nullptr)
		{
			Window new_window{};
			new_window.origin = result.origin;
			new_window.lod_level = result.lod_level;
			new_window.required_revision = result.planet->terrain_revision;
			windows.push(new_window);
			window = &windows[windows.size() - 1];
		}
		else
		{
			retireWindow(*window);
		}
		const double block_size = cells_per_block * voxelStep(result.lod_level);
		const uint32 root = PlanetBvhBuilder::appendWindow(bvh_nodes,
			std::span<const PlanetBvhSurface>(result.surfaces.data(), result.surfaces.size()),
			result.origin - bvh_anchor, block_size);
		if(root != std::numeric_limits<uint32>::max())
		{
			window->root_index = static_cast<int32>(root);
			bvh_root_index = PlanetBvhBuilder::attachWindow(bvh_nodes, bvh_root_index, root, result.lod_level);
			if(bvh_nodes.size() > RaycastFrameResources::getBvhNodeCapacity())
			{
				formatFatalError("Accumulated planet BVH is full (% nodes, capacity %)",
					bvh_nodes.size(), RaycastFrameResources::getBvhNodeCapacity());
			}
			bvh_dirty = true;
		}
		window->terrain_revision = result.terrain_revision;
		window->ready = true;
	}

	void PlanetLodWindowManager::terrainEdited(PlanetId planet_id, uint64 revision, const glm::dvec3& center, double radius)
	{
		if(planet_id != bvh_planet_id)
		{
			return;
		}
		for(Window& window : windows)
		{
			if(!window.ready)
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
				if(!window.current)
				{
					retireWindow(window);
				}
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

	double PlanetLodWindowManager::maximumVisibleHalfExtent(double sea_level_radius)
	{
		return sea_level_radius / (2.0 * 512.0);
	}

	int PlanetLodWindowManager::maximumVisibleLod(double sea_level_radius)
	{
		const double base_half_extent = base_voxel_step * PlanetBvhSurface::half_extent_in_voxels;
		const double scale = glm::max(1.0, maximumVisibleHalfExtent(sea_level_radius) / base_half_extent);
		return std::ilogb(scale);
	}

	glm::dvec3 PlanetLodWindowManager::lodOrigin(int level, const glm::dvec3& camera_position)
	{
		const double step = voxelStep(level);
		const double block_size = cells_per_block * step;
		const glm::dvec3 snapped_center = glm::floor(camera_position / block_size + glm::dvec3(0.5)) * block_size;
		return snapped_center - glm::dvec3(0.5 * cells_per_lod * step);
	}

	void PlanetLodWindowManager::pollGenerationJobs(PlanetId active_planet_id)
	{
		PlanetLodGenerator::Result result;
		while(lod_generator.takeCompleted(result))
		{
			if(!result.succeeded || result.planet == nullptr || result.planet->id != active_planet_id)
			{
				continue;
			}
			installResult(result);
		}
	}

	void PlanetLodWindowManager::ensureGenerationJobs(const PlanetData& planet, int base_lod,
		const glm::dvec3& window_position, const glm::dvec3& camera_position)
	{
		if(bvh_planet_id != planet.id)
		{
			windows.resize(0);
			bvh_nodes.resize(0);
			bvh_root_index = -1;
			bvh_planet_id = planet.id;
			const double anchor_step = std::ldexp(1024.0, base_lod);
			bvh_anchor = glm::floor(window_position / anchor_step + glm::dvec3(0.5)) * anchor_step;
			bvh_dirty = true;
		}
		pollGenerationJobs(planet.id);
		const uint64 revision = planet.terrain_revision;
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(planet.settings_id);
		const int maximum_lod = maximumVisibleLod(settings.radius);
		for(uint32 index = 0; index < lod_count; ++index)
		{
			const int level = base_lod + static_cast<int>(index);
			if(level > maximum_lod)
			{
				continue;
			}
			const glm::dvec3 origin = lodOrigin(level, window_position);
			const Window* window = findWindow(level, origin);
			if(window != nullptr && window->ready && window->terrain_revision >= window->required_revision)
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
		publishBvh(base_lod, window_position, camera_position);
	}

	void PlanetLodWindowManager::publishBvh(int base_lod, const glm::dvec3& window_position,
		const glm::dvec3& camera_position)
	{
		const auto previous = getBvhSnapshot();
		bool coverage_changed = !previous || previous->base_lod != base_lod;
		glm::vec4 coverage[lod_count]{};
		for(Window& window : windows)
		{
			const int index = window.lod_level - base_lod;
			window.current = window.ready && index >= 0 && index < static_cast<int>(lod_count)
				&& window.origin == lodOrigin(window.lod_level, window_position);
			if(window.current)
			{
				const double step = voxelStep(window.lod_level);
				const double half_extent = 0.5 * cells_per_lod * step;
				const glm::dvec3 center = window.origin - bvh_anchor + glm::dvec3(half_extent);
				coverage[index] = glm::vec4(glm::vec3(center), static_cast<float>(half_extent - step));
			}
			else if(window.ready && window.terrain_revision < window.required_revision)
			{
				retireWindow(window);
			}
		}
		if(previous && !coverage_changed)
		{
			for(uint32 index = 0; index < lod_count; ++index)
			{
				coverage_changed |= coverage[index] != previous->window_coverage[index];
			}
		}
		const double repack_distance = cells_per_block * voxelStep(base_lod);
		const glm::dvec3 camera_offset = camera_position - bvh_pack_camera_position;
		const bool should_repack = bvh_root_index >= 0
			&& glm::dot(camera_offset, camera_offset) >= repack_distance * repack_distance;
		if(!bvh_dirty && !coverage_changed && !should_repack)
		{
			return;
		}
		auto snapshot = std::make_shared<BvhSnapshot>();
		snapshot->anchor = bvh_anchor;
		snapshot->planet_id = bvh_planet_id;
		snapshot->base_lod = base_lod;
		snapshot->accumulated_node_count = bvh_nodes.size();
		for(uint32 index = 0; index < lod_count; ++index)
		{
			snapshot->window_coverage[index] = coverage[index];
		}
		snapshot->root_index = PlanetBvhBuilder::buildVisibleTree(bvh_nodes, bvh_root_index,
			snapshot->nodes, coverage, base_lod, glm::vec3(camera_position - bvh_anchor));
		bvh_pack_camera_position = camera_position;
		snapshot->revision = ++bvh_revision;
		bvh_dirty = false;
		published_bvh.store(std::move(snapshot), std::memory_order_release);
	}
}

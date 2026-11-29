#include <cmath>

#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/internal.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/system.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	PlanetRenderData::PlanetRenderData(const PlanetData& planet,
		const PlanetSettings& settings, uint64 runtime_generation_id)
		: planet_id(planet.id), runtime_generation_id(runtime_generation_id),
		  terrain_tree_revision(planet.terrain_revision), terrain_tree(settings)
	{
	}

	uint8 MeshOctreePlanetRenderSystem::getTerrainDepth(const PlanetRenderData& render_data, double height) const
	{
		const double minimum_height = render_data.terrain_tree.minimum_node_width;
		const double maximum_height = std::ldexp(1.0,
			static_cast<int>(render_data.terrain_tree.root_side_exponent));
		const double clamped_height = glm::clamp(height, minimum_height, maximum_height);
		const uint32 height_exponent = static_cast<uint32>(std::floor(std::log2(clamped_height)));
		const int32 depth = static_cast<int32>(render_data.terrain_tree.root_side_exponent)
			- static_cast<int32>(height_exponent);
		return static_cast<uint8>(glm::clamp(depth, 0,
			static_cast<int32>(render_data.terrain_tree.maximum_depth)));
	}

	void MeshOctreePlanetRenderSystem::updateTargetDepths(PlanetRenderData& render_data)
	{
		TargetTerrainNodeDepths& target_depths = render_data.target_depths;
		target_depths.base = getTerrainDepth(render_data, render_data.planet_camera_height);
		if(mesh_octree_planet_render_internal::target_terrain_depth_only)
		{
			target_depths.coarsest_render = target_depths.base;
			target_depths.finest_render = target_depths.base;
			target_depths.coarsest_generate = target_depths.base;
			target_depths.finest_generate = target_depths.base;
			return;
		}

		const PlanetTerrainTree& tree = render_data.terrain_tree;
		const uint8 coarsest_depth = target_depths.base > 5
			? static_cast<uint8>(target_depths.base - 5) : 0;
		const uint8 finest_depth = static_cast<uint8>(glm::min(
			static_cast<int32>(target_depths.base) + 1, static_cast<int32>(tree.maximum_depth)));
		target_depths.coarsest_render = coarsest_depth;
		target_depths.finest_render = finest_depth;
		target_depths.coarsest_generate = static_cast<uint8>(glm::max(static_cast<int32>(coarsest_depth) - 1, 0));
		target_depths.finest_generate = static_cast<uint8>(glm::min(static_cast<int32>(finest_depth) + 1, static_cast<int32>(tree.maximum_depth)));
	}

	PlanetRenderData* MeshOctreePlanetRenderSystem::findPlanetRenderData(PlanetId planet_id)
	{
		return planet_render_data.get(planet_id);
	}

	const PlanetRenderData* MeshOctreePlanetRenderSystem::findPlanetRenderData(PlanetId planet_id) const
	{
		return planet_render_data.get(planet_id);
	}

	bool MeshOctreePlanetRenderSystem::getTargetTerrainDepth(PlanetId planet_id, uint8& depth) const
	{
		const PlanetRenderData* render_data = findPlanetRenderData(planet_id);
		if(render_data == nullptr || !render_data->terrain_streaming_active)
		{
			return false;
		}
		depth = render_data->target_depths.base;
		return true;
	}

	void MeshOctreePlanetRenderSystem::removePlanetRenderData(PlanetId planet_id)
	{
		PlanetRenderData* data = planet_render_data.get(planet_id);
		if(data == nullptr)
		{
			return;
		}
		world.getMeshGenerationSystem().cancelPlanetJobs(planet_id);
		destroyTerrainTree(*data);
		planet_render_data.erase(planet_id);
	}

	void MeshOctreePlanetRenderSystem::destroyTerrainTree(PlanetRenderData& render_data)
	{
		for(PlanetTerrainTree::Iterator iterator = render_data.terrain_tree.begin();
			iterator != render_data.terrain_tree.end(); ++iterator)
		{
			PlanetTerrainNode& node = render_data.terrain_tree.nodes[*iterator];
			if(node.mesh.mesh == nullptr)
			{
				continue;
			}
			destroyTerrainNodeMeshes(node);
		}
		render_data.terrain_tree.clear();
	}

	void MeshOctreePlanetRenderSystem::destroyTerrainNodeMeshes(PlanetTerrainNode& node)
	{
		destroyMeshRenderData(node.mesh);
		for(MeshRenderData& transition : node.transition_meshes)
		{
			destroyMeshRenderData(transition);
		}
	}

	void MeshOctreePlanetRenderSystem::destroyPlanet(PlanetId planet_id)
	{
		removePlanetRenderData(planet_id);
	}

	void MeshOctreePlanetRenderSystem::markTerrainDirty(PlanetId planet_id,
		const PlanetTerrainDirtyRegion& region)
	{
		PlanetRenderData* data = findPlanetRenderData(planet_id);
		if(data != nullptr)
		{
			data->pending_terrain_dirty_regions.push(region);
		}
	}

	void MeshOctreePlanetRenderSystem::shutdown()
	{
		while(!planet_render_data.empty())
		{
			const PlanetId planet_id = planet_render_data.begin().id();
			removePlanetRenderData(planet_id);
		}
	}
}

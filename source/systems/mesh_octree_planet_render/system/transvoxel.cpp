#include <danikk_engine/danikk_engine.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/internal.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/system.h>

namespace danikk_space_engine
{
	namespace
	{
		bool canDrawTransvoxelNode(const PlanetTerrainNode& node)
		{
			return node.mesh_generator == PlanetMeshGenerator::transvoxel
				&& (node.mesh_generated || (node.mesh.mesh != nullptr && !node.mesh.material_ranges.empty()));
		}

		uint8 getTerrainOctant(const glm::dvec3& point, const glm::dvec3& center)
		{
			return static_cast<uint8>((point.x >= center.x ? 1 : 0) | (point.y >= center.y ? 2 : 0) | (point.z >= center.z ? 4 : 0));
		}

		bool descendTowardsTerrainPoint(PlanetTerrainTree::Iterator& iterator, const glm::dvec3& point, glm::dvec3& center, double& half_extent)
		{
			const uint8 octant = getTerrainOctant(point, center);
			if(!iterator.descendToChild(octant))
			{
				return false;
			}
			half_extent *= 0.5;
			for(uint8 axis = 0; axis < 3; ++axis)
			{
				center[axis] += (octant & (1U << axis)) != 0 ? half_extent : -half_extent;
			}
			return true;
		}

		PlanetTerrainNodeIndex findTerrainCover(const PlanetTerrainTree& tree, const DynamicArray<uint8>& selected_slots, const glm::dvec3& point)
		{
			if(glm::any(glm::greaterThanEqual(glm::abs(point - tree.root_center), glm::dvec3(tree.root_half_extent))))
			{
				return PlanetTerrainTree::invalid_node_index;
			}
			PlanetTerrainTree::Iterator iterator = tree.begin();
			glm::dvec3 center = tree.root_center;
			double half_extent = tree.root_half_extent;
			while(iterator != tree.end())
			{
				const PlanetTerrainNodeIndex index = *iterator;
				if(selected_slots[index] != 0)
				{
					return index;
				}
				if(!descendTowardsTerrainPoint(iterator, point, center, half_extent))
				{
					break;
				}
			}
			return PlanetTerrainTree::invalid_node_index;
		}

		PlanetTerrainNodeIndex findCoarseTerrainReplacement(const PlanetTerrainTree& tree, const glm::dvec3& point, uint32 target_depth)
		{
			PlanetTerrainTree::Iterator iterator = tree.begin();
			glm::dvec3 center = tree.root_center;
			double half_extent = tree.root_half_extent;
			while(iterator != tree.end())
			{
				if(iterator.depth() == target_depth)
				{
					return canDrawTransvoxelNode(tree.nodes[*iterator]) ? *iterator : PlanetTerrainTree::invalid_node_index;
				}
				if(!descendTowardsTerrainPoint(iterator, point, center, half_extent))
				{
					break;
				}
			}
			return PlanetTerrainTree::invalid_node_index;
		}

		glm::dvec3 pointAcrossTerrainFace(const glm::dvec3& minimum, double width, uint8 face, double u, double v)
		{
			const uint8 axis = face / 2;
			glm::dvec3 offset;
			offset[axis] = (face & 1) != 0 ? 1.125 : -0.125;
			offset[(axis + 1) % 3] = u;
			offset[(axis + 2) % 3] = v;
			return minimum + offset * width;
		}

		uint8 getTerrainTransitionFaces(const PlanetTerrainTree& tree, const DynamicArray<uint8>& selected_slots, const PlanetTerrainNode& node, double width)
		{
			uint8 mask = 0;
			for(uint8 face = 0; face < 6; ++face)
			{
				bool has_finer_cover = true;
				for(uint8 quadrant = 0; quadrant < 4; ++quadrant)
				{
					const double u = (quadrant & 1) != 0 ? 0.75 : 0.25;
					const double v = (quadrant & 2) != 0 ? 0.75 : 0.25;
					const glm::dvec3 point = pointAcrossTerrainFace(node.mesh_position, width, face, u, v);
					const PlanetTerrainNodeIndex neighbor = findTerrainCover(tree, selected_slots, point);
					if(neighbor == PlanetTerrainTree::invalid_node_index || tree.nodes[neighbor].depth != node.depth + 1)
					{
						has_finer_cover = false;
						break;
					}
				}
				if(has_finer_cover)
				{
					mask |= static_cast<uint8>(1U << face);
				}
			}
			return mask;
		}
	}

	bool MeshOctreePlanetRenderSystem::collectTransvoxelCoverage(const PlanetRenderData& render_data, PlanetTerrainTree::Iterator iterator, DynamicArray<PlanetTerrainNodeIndex>& selected) const
	{
		const uint32 depth = iterator.depth();
		const TerrainRenderArea area = checkNodeArea(render_data, iterator.center(), depth);
		if(area == TerrainRenderArea::outside_generation_aabb || area == TerrainRenderArea::generation_only)
		{
			return true;
		}
		const PlanetTerrainNodeIndex index = *iterator;
		const PlanetTerrainNode& node = render_data.terrain_tree.nodes[index];
		const bool ready = canDrawTransvoxelNode(node);
		const bool terminal = depth == render_data.target_depths.finest_render;
		const bool prefer_node = terminal || (area == TerrainRenderArea::between_aabbs && depth >= render_data.target_depths.coarsest_render);
		if(ready && prefer_node)
		{
			selected.push(index);
			return true;
		}
		if(terminal)
		{
			return false;
		}

		const size_t selected_before_children = selected.size();
		bool children_cover_node = true;
		for(uint8 octant = 0; octant < 8; ++octant)
		{
			PlanetTerrainTree::Iterator child = iterator;
			if(!child.descendToChild(octant) || !collectTransvoxelCoverage(render_data, child, selected))
			{
				children_cover_node = false;
			}
		}
		if(!children_cover_node && ready && depth >= render_data.target_depths.coarsest_render)
		{
			selected.resize(selected_before_children);
			selected.push(index);
			return true;
		}
		return children_cover_node;
	}

	void MeshOctreePlanetRenderSystem::drawTransvoxelTerrain(PlanetRenderData& render_data, const WorldBody& body, uint32 (&drawn_meshes_by_depth)[256])
	{
		PlanetTerrainTree& tree = render_data.terrain_tree;
		DynamicArray<PlanetTerrainNodeIndex> selected;
		collectTransvoxelCoverage(render_data, tree.begin(), selected);
		DynamicArray<uint8> selected_slots;
		selected_slots.resize(tree.nodes.slotCount(), uint8(0));
		const uint8 finest_depth = render_data.target_depths.finest_render;
		uint32 selected_finest = 0;
		for(PlanetTerrainNodeIndex index : selected)
		{
			selected_slots[index] = 1;
			const PlanetTerrainNode& node = tree.nodes[index];
			if(node.depth == finest_depth && !node.mesh.material_ranges.empty())
			{
				++selected_finest;
			}
		}

		// Collapse regions to a ready ancestor so that the transition tables only see 2:1 faces.
		uint32 coarsened_regions = 0;
		bool changed = true;
		while(changed)
		{
			changed = false;
			for(size_t i = 0; i < selected.size(); ++i)
			{
				const PlanetTerrainNodeIndex index = selected[i];
				const PlanetTerrainNode& node = tree.nodes[index];
				const double width = tree.getNodeHalfExtent(node.depth) * 2.0;
				const glm::dvec3 center = node.mesh_position + glm::dvec3(width * 0.5);
				if(findTerrainCover(tree, selected_slots, center) != index)
				{
					continue;
				}
				for(uint8 face = 0; face < 6; ++face)
				{
					if(node.transition_meshes[face].material_ranges.empty())
					{
						continue;
					}
					const glm::dvec3 point = pointAcrossTerrainFace(node.mesh_position, width, face, 0.5, 0.5);
					const PlanetTerrainNodeIndex neighbor = findTerrainCover(tree, selected_slots, point);
					if(neighbor == PlanetTerrainTree::invalid_node_index || tree.nodes[neighbor].depth + 1 >= node.depth)
					{
						continue;
					}
					const PlanetTerrainNodeIndex replacement = findCoarseTerrainReplacement(tree, center, tree.nodes[neighbor].depth + 1);
					if(replacement != PlanetTerrainTree::invalid_node_index && selected_slots[replacement] == 0)
					{
						selected_slots[replacement] = 1;
						selected.push(replacement);
						++coarsened_regions;
						changed = true;
						break;
					}
				}
			}
		}

		for(PlanetTerrainNodeIndex index : selected)
		{
			PlanetTerrainNode& node = tree.nodes[index];
			const double width = tree.getNodeHalfExtent(node.depth) * 2.0;
			const glm::dvec3 center = node.mesh_position + glm::dvec3(width * 0.5);
			if(findTerrainCover(tree, selected_slots, center) != index)
			{
				continue;
			}
			const uint8 transition_faces = getTerrainTransitionFaces(tree, selected_slots, node, width);
			drawTerrainNodeMesh(body, node, node.depth, drawn_meshes_by_depth, transition_faces, static_cast<float>(width));
		}
		if(mesh_octree_planet_render_internal::enable_terrain_streaming_diagnostics)
		{
			static uint32 last_log_timestamp_ms = 0;
			const uint32 now = danikk_engine::getMsTimestamp();
			if(last_log_timestamp_ms == 0 || now - last_log_timestamp_ms >= 1000)
			{
				last_log_timestamp_ms = now;
				danikk_framework::formatLogInfo("Transvoxel draw: planet=% finest_depth=% selected_finest=% drawn_finest=% coarsened_regions=%",
					render_data.planet_id, finest_depth, selected_finest, drawn_meshes_by_depth[finest_depth], coarsened_regions);
			}
		}
	}
}

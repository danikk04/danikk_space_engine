#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/bitmask3d.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/id.h>
#include <danikk_space_engine/render/planet_voxel_octree_constants.h>

namespace danikk_space_engine
{
	/// @brief One branch stores a 4x4x4 table of branch or leaf references.
	struct PlanetVoxelOctreeNode
	{
		uint32 child_indices[64];

		PlanetVoxelOctreeNode();
	};

	static_assert(sizeof(PlanetVoxelOctreeNode) == 256);

	enum class PlanetVoxelOctreeVoxelState : uint8
	{
		unknown,
		invalid,
		surface
	};

	enum class PlanetVoxelOctreeDensityState : uint8
	{
		unknown,
		empty,
		solid
	};

	enum class PlanetVoxelOctreeChunkState : uint8
	{
		free,
		cached,
		surface,
		reserved
	};

	/// @brief Stores GPU material data and CPU generation states for one voxel.
	struct PlanetVoxelOctreeVoxel
	{
		uint8 red;
		uint8 green;
		uint8 blue;
		uint8 material_id;
		PlanetVoxelOctreeVoxelState state;
		PlanetVoxelOctreeDensityState density_state;
	};

	static_assert(sizeof(PlanetVoxelOctreeVoxel) == 6);

	/// @brief Stores voxel attributes and crawl state in one fixed-size chunk array.
	struct PlanetVoxelOctreeChunkData
	{
		PlanetVoxelOctreeVoxel voxel_data[planet_voxel_octree::chunk_voxel_count];
		Bitmask3D_4x4x4 pending_voxel_mask;
		Bitmask3D_4x4x4 seed_voxel_mask;
		uint64 content_revision = 0;

		PlanetVoxelOctreeChunkData();
	};

	/// @brief Immutable render snapshot for cached chunks inside the camera render radius.
	struct PlanetVoxelOctreeSnapshot
	{
		danikk_framework::DynamicArray<PlanetVoxelOctreeNode> nodes;
		danikk_framework::DynamicArray<uint32> chunk_indices;
		glm::dvec3 origin = glm::dvec3(0.0);
		PlanetId planet_id = 0;
		uint64 revision = 0;
		uint64 branch_index_revision = 0;
		uint32 lod_level = 0;
		uint32 branch_index_atlas_depth = 0;
		danikk_framework::DynamicArray<uint32> branch_index_atlas_data;
	};
}

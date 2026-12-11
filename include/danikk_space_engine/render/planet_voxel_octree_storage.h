#pragma once

#include <danikk_framework/array_uint2.h>
#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/render/planet_voxel_octree.h>

namespace danikk_space_engine
{
	struct PlanetVoxelOctreeChunkLocation
	{
		uint32 chunk_index = planet_voxel_octree::invalid_index;
		glm::ivec3 chunk_coordinate = glm::ivec3(0);
	};

	/// @brief Stores fixed chunk slots in planet-local radix-four octrees.
	class PlanetVoxelOctreeStorage
	{
	public:
	private:
		struct RootLookupEntry
		{
			glm::ivec3 root_coordinate = glm::ivec3(0);
			uint32 node_index = planet_voxel_octree::invalid_index;
		};

		static_assert((planet_voxel_octree::root_lookup_capacity & planet_voxel_octree::root_lookup_mask) == 0);

		PlanetVoxelOctreeChunkData chunks[planet_voxel_octree::max_cached_chunk_count];
		PlanetVoxelOctreeNode nodes[planet_voxel_octree::node_capacity];
		danikk_framework::ArrayUint2<planet_voxel_octree::max_cached_chunk_count> chunk_states;
		danikk_framework::DynamicArray<uint32> free_node_indices;
		danikk_framework::DynamicArray<uint32> active_root_buckets;
		RootLookupEntry root_lookup[planet_voxel_octree::root_lookup_capacity];
		PlanetId current_planet_id = 0;
		uint32 next_chunk_index = 0;
		size_t allocated_chunk_count = 0;

		friend PlanetVoxelOctreeStorage& getPlanetVoxelOctreeStorage();
		PlanetVoxelOctreeStorage();
		static uint32 hashRootKey(const glm::ivec3& root_coordinate);
		static glm::ivec3 getRootCoordinate(const glm::ivec3& chunk_coordinate);
		static glm::ivec3 getLocalChunkCoordinate(const glm::ivec3& chunk_coordinate,
			const glm::ivec3& root_coordinate);
		static uint32 getChildIndex(const glm::ivec3& local_chunk_coordinate, uint32 level);
		uint32 findRoot(const glm::ivec3& root_coordinate) const;
		uint32 getOrCreateRoot(const glm::ivec3& root_coordinate);
		uint32 allocateNode();
		uint32 allocateChunk();
		void resetForPlanet(PlanetId planet_id);
		void collectNodeChunkLocations(uint32 node_index, const glm::ivec3& root_coordinate,
			uint32 level, const glm::ivec3& local_coordinate,
			danikk_framework::DynamicArray<PlanetVoxelOctreeChunkLocation>& locations) const;

	public:
		PlanetVoxelOctreeStorage(const PlanetVoxelOctreeStorage&) = delete;
		PlanetVoxelOctreeStorage& operator=(const PlanetVoxelOctreeStorage&) = delete;

		void setCurrentPlanet(PlanetId planet_id);
		size_t findChunk(PlanetId planet_id, const glm::ivec3& chunk_coordinate) const;
		size_t getOrCreateChunk(PlanetId planet_id, const glm::ivec3& chunk_coordinate);
		size_t getChunkCount() const;
		PlanetId getCurrentPlanetId() const;
		void collectChunkLocations(
			danikk_framework::DynamicArray<PlanetVoxelOctreeChunkLocation>& locations) const;
		const PlanetVoxelOctreeChunkData& getChunk(size_t chunk_index) const;
		PlanetVoxelOctreeChunkData& getMutableChunk(size_t chunk_index);
		PlanetVoxelOctreeVoxelState getVoxelState(size_t chunk_index, size_t voxel_index) const;
		void setVoxelState(size_t chunk_index, size_t voxel_index, PlanetVoxelOctreeVoxelState state);
		PlanetVoxelOctreeChunkState getChunkState(size_t chunk_index) const;
		void setChunkState(size_t chunk_index, PlanetVoxelOctreeChunkState state);
		PlanetVoxelOctreeDensityState getDensityState(size_t chunk_index, size_t voxel_index) const;
		void setDensityState(size_t chunk_index, size_t voxel_index, PlanetVoxelOctreeDensityState state);
		bool isVoxelPending(size_t chunk_index, size_t voxel_index) const;
		bool isVoxelSeed(size_t chunk_index, size_t voxel_index) const;
		bool markVoxelPending(size_t chunk_index, size_t voxel_index, bool is_seed);
		void clearVoxelPending(size_t chunk_index, size_t voxel_index);
		void clearPendingVoxels();
};

	PlanetVoxelOctreeStorage& getPlanetVoxelOctreeStorage();
}

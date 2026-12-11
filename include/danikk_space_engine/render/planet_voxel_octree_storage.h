#pragma once

#include <memory>

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/render/planet_voxel_octree.h>

namespace danikk_space_engine
{
	/// @brief Owns persistent CPU voxel chunks and their coordinate lookup.
	class PlanetVoxelOctreeStorage
	{
	public:
		static constexpr size_t invalid_chunk_index = static_cast<size_t>(-1);

	private:
		struct ChunkLookupEntry
		{
			PlanetId planet_id = 0;
			glm::ivec3 chunk_coordinate = glm::ivec3(0);
			size_t chunk_index = invalid_chunk_index;
		};

		static constexpr size_t lookup_capacity = planet_voxel_octree_max_cached_chunk_count * 2;
		static constexpr size_t lookup_mask = lookup_capacity - 1;
		static_assert((lookup_capacity & lookup_mask) == 0);

		danikk_framework::DynamicArray<std::shared_ptr<PlanetVoxelOctreeChunkData>> chunks;
		danikk_framework::DynamicArray<ChunkLookupEntry> chunk_lookup;
		danikk_framework::DynamicArray<uint64> pending_voxel_masks;
		danikk_framework::DynamicArray<uint64> seed_voxel_masks;
		uint32 next_atlas_slot = 0;

		friend PlanetVoxelOctreeStorage& getPlanetVoxelOctreeStorage();
		PlanetVoxelOctreeStorage();
		static uint32 hashChunkKey(PlanetId planet_id, const glm::ivec3& chunk_coordinate);
		void insertChunk(PlanetId planet_id, const glm::ivec3& chunk_coordinate, size_t chunk_index);

	public:
		PlanetVoxelOctreeStorage(const PlanetVoxelOctreeStorage&) = delete;
		PlanetVoxelOctreeStorage& operator=(const PlanetVoxelOctreeStorage&) = delete;

		size_t findChunk(PlanetId planet_id, const glm::ivec3& chunk_coordinate) const;
		size_t getOrCreateChunk(PlanetId planet_id, const glm::ivec3& chunk_coordinate,
			const glm::dvec3& origin);
		size_t getChunkCount() const;
		const PlanetVoxelOctreeChunkData& getChunk(size_t chunk_index) const;
		PlanetVoxelOctreeChunkData& getMutableChunk(size_t chunk_index);
		std::shared_ptr<const PlanetVoxelOctreeChunkData> getChunkSnapshot(size_t chunk_index) const;
		uint8 getVoxelState(size_t chunk_index, size_t voxel_index) const;
		void setVoxelState(size_t chunk_index, size_t voxel_index, uint8 state);
		uint8 getDensityState(size_t chunk_index, size_t voxel_index) const;
		void setDensityState(size_t chunk_index, size_t voxel_index, uint8 state);
		bool isVoxelPending(size_t chunk_index, size_t voxel_index) const;
		bool isVoxelSeed(size_t chunk_index, size_t voxel_index) const;
		bool markVoxelPending(size_t chunk_index, size_t voxel_index, bool is_seed);
		void clearVoxelPending(size_t chunk_index, size_t voxel_index);
		void clearPendingVoxels();
		uint32 allocateAtlasSlot();
	};

	PlanetVoxelOctreeStorage& getPlanetVoxelOctreeStorage();
}

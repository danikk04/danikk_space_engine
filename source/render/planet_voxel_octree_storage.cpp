#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_voxel_octree_storage.h>

namespace danikk_space_engine
{
	PlanetVoxelOctreeChunkData::PlanetVoxelOctreeChunkData()
		: voxel_data(0, planet_voxel_octree_chunk_voxel_count * 4)
		, voxel_states(0, planet_voxel_octree_chunk_voxel_count)
		, density_states(0, planet_voxel_octree_chunk_voxel_count)
	{
	}

	PlanetVoxelOctreeStorage& getPlanetVoxelOctreeStorage()
	{
		static PlanetVoxelOctreeStorage storage;
		return storage;
	}

	PlanetVoxelOctreeStorage::PlanetVoxelOctreeStorage()
		: chunk_lookup(lookup_capacity, ChunkLookupEntry{})
	{
	}

	uint32 PlanetVoxelOctreeStorage::hashChunkKey(PlanetId planet_id, const glm::ivec3& chunk_coordinate)
	{
		uint32 hash = 2166136261u;
		hash = (hash ^ planet_id) * 16777619u;
		hash = (hash ^ static_cast<uint32>(chunk_coordinate.x)) * 16777619u;
		hash = (hash ^ static_cast<uint32>(chunk_coordinate.y)) * 16777619u;
		hash = (hash ^ static_cast<uint32>(chunk_coordinate.z)) * 16777619u;
		hash ^= hash >> 16u;
		hash *= 0x7feb352du;
		hash ^= hash >> 15u;
		hash *= 0x846ca68bu;
		hash ^= hash >> 16u;
		return hash;
	}

	void PlanetVoxelOctreeStorage::insertChunk(PlanetId planet_id, const glm::ivec3& chunk_coordinate,
		size_t chunk_index)
	{
		size_t bucket = hashChunkKey(planet_id, chunk_coordinate) & lookup_mask;
		for(size_t probe = 0; probe < lookup_capacity; ++probe)
		{
			ChunkLookupEntry& entry = chunk_lookup[bucket];
			if(entry.chunk_index == invalid_chunk_index
				|| (entry.planet_id == planet_id && entry.chunk_coordinate == chunk_coordinate))
			{
				entry.planet_id = planet_id;
				entry.chunk_coordinate = chunk_coordinate;
				entry.chunk_index = chunk_index;
				return;
			}
			bucket = (bucket + 1) & lookup_mask;
		}
		formatFatalError("Planet voxel chunk lookup table is full");
	}

	size_t PlanetVoxelOctreeStorage::findChunk(PlanetId planet_id, const glm::ivec3& chunk_coordinate) const
	{
		size_t bucket = hashChunkKey(planet_id, chunk_coordinate) & lookup_mask;
		for(size_t probe = 0; probe < lookup_capacity; ++probe)
		{
			const ChunkLookupEntry& entry = chunk_lookup[bucket];
			if(entry.chunk_index == invalid_chunk_index)
			{
				return invalid_chunk_index;
			}
			if(entry.planet_id == planet_id && entry.chunk_coordinate == chunk_coordinate)
			{
				return entry.chunk_index;
			}
			bucket = (bucket + 1) & lookup_mask;
		}
		return invalid_chunk_index;
	}

	size_t PlanetVoxelOctreeStorage::getOrCreateChunk(PlanetId planet_id,
		const glm::ivec3& chunk_coordinate, const glm::dvec3& origin)
	{
		const size_t existing_index = findChunk(planet_id, chunk_coordinate);
		if(existing_index != invalid_chunk_index)
		{
			return existing_index;
		}
		if(chunks.size() >= planet_voxel_octree_max_cached_chunk_count)
		{
			formatFatalError("Planet voxel chunk cache exceeded its fixed chunk count");
		}
		std::shared_ptr<PlanetVoxelOctreeChunkData> chunk = std::make_shared<PlanetVoxelOctreeChunkData>();
		chunk->chunk_coordinate = chunk_coordinate;
		chunk->origin = origin;
		chunk->planet_id = planet_id;
		chunks.pushMove(chunk);
		pending_voxel_masks.push(0);
		seed_voxel_masks.push(0);
		const size_t chunk_index = chunks.size() - 1;
		insertChunk(planet_id, chunk_coordinate, chunk_index);
		return chunk_index;
	}

	size_t PlanetVoxelOctreeStorage::getChunkCount() const
	{
		return chunks.size();
	}

	const PlanetVoxelOctreeChunkData& PlanetVoxelOctreeStorage::getChunk(size_t chunk_index) const
	{
		return *chunks[chunk_index];
	}

	PlanetVoxelOctreeChunkData& PlanetVoxelOctreeStorage::getMutableChunk(size_t chunk_index)
	{
		if(chunks[chunk_index].use_count() > 1)
		{
			chunks[chunk_index] = std::make_shared<PlanetVoxelOctreeChunkData>(*chunks[chunk_index]);
		}
		return *chunks[chunk_index];
	}

	std::shared_ptr<const PlanetVoxelOctreeChunkData> PlanetVoxelOctreeStorage::getChunkSnapshot(size_t chunk_index) const
	{
		return std::shared_ptr<const PlanetVoxelOctreeChunkData>(chunks[chunk_index]);
	}

	uint8 PlanetVoxelOctreeStorage::getVoxelState(size_t chunk_index, size_t voxel_index) const
	{
		return chunks[chunk_index]->voxel_states[voxel_index];
	}

	void PlanetVoxelOctreeStorage::setVoxelState(size_t chunk_index, size_t voxel_index, uint8 state)
	{
		getMutableChunk(chunk_index).voxel_states[voxel_index] = state;
	}

	uint8 PlanetVoxelOctreeStorage::getDensityState(size_t chunk_index, size_t voxel_index) const
	{
		return chunks[chunk_index]->density_states[voxel_index];
	}

	void PlanetVoxelOctreeStorage::setDensityState(size_t chunk_index, size_t voxel_index, uint8 state)
	{
		getMutableChunk(chunk_index).density_states[voxel_index] = state;
	}

	bool PlanetVoxelOctreeStorage::isVoxelPending(size_t chunk_index, size_t voxel_index) const
	{
		return (pending_voxel_masks[chunk_index] & (uint64(1) << voxel_index)) != 0;
	}

	bool PlanetVoxelOctreeStorage::isVoxelSeed(size_t chunk_index, size_t voxel_index) const
	{
		return (seed_voxel_masks[chunk_index] & (uint64(1) << voxel_index)) != 0;
	}

	bool PlanetVoxelOctreeStorage::markVoxelPending(size_t chunk_index, size_t voxel_index, bool is_seed)
	{
		const uint64 voxel_bit = uint64(1) << voxel_index;
		if((pending_voxel_masks[chunk_index] & voxel_bit) != 0)
		{
			return false;
		}
		pending_voxel_masks[chunk_index] |= voxel_bit;
		if(is_seed)
		{
			seed_voxel_masks[chunk_index] |= voxel_bit;
		}
		return true;
	}

	void PlanetVoxelOctreeStorage::clearVoxelPending(size_t chunk_index, size_t voxel_index)
	{
		const uint64 voxel_bit = uint64(1) << voxel_index;
		pending_voxel_masks[chunk_index] &= ~voxel_bit;
		seed_voxel_masks[chunk_index] &= ~voxel_bit;
	}

	void PlanetVoxelOctreeStorage::clearPendingVoxels()
	{
		for(size_t chunk_index = 0; chunk_index < pending_voxel_masks.size(); ++chunk_index)
		{
			pending_voxel_masks[chunk_index] = 0;
			seed_voxel_masks[chunk_index] = 0;
		}
	}

	uint32 PlanetVoxelOctreeStorage::allocateAtlasSlot()
	{
		if(next_atlas_slot >= planet_voxel_octree_atlas_chunk_count)
		{
			formatFatalError("Planet voxel texture atlas exceeded its fixed chunk slot count");
		}
		return next_atlas_slot++;
	}
}

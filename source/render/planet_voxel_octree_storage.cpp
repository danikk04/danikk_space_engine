#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_voxel_octree_storage.h>

namespace danikk_space_engine
{
	PlanetVoxelOctreeChunkData::PlanetVoxelOctreeChunkData()
	{
	}

	PlanetVoxelOctreeStorage& getPlanetVoxelOctreeStorage()
	{
		static PlanetVoxelOctreeStorage storage;
		return storage;
	}

	PlanetVoxelOctreeStorage::PlanetVoxelOctreeStorage()
	{
		free_node_indices.reserve(planet_voxel_octree::node_capacity);
		active_root_buckets.reserve(planet_voxel_octree::max_cached_chunk_count);
		for(uint32 index = 0; index < planet_voxel_octree::node_capacity; ++index)
		{
			free_node_indices.pushMove(planet_voxel_octree::node_capacity - index - 1);
		}
	}

	uint32 PlanetVoxelOctreeStorage::hashRootKey(const glm::ivec3& root_coordinate)
	{
		uint32 hash = 2166136261u;
		hash = (hash ^ static_cast<uint32>(root_coordinate.x)) * 16777619u;
		hash = (hash ^ static_cast<uint32>(root_coordinate.y)) * 16777619u;
		hash = (hash ^ static_cast<uint32>(root_coordinate.z)) * 16777619u;
		hash ^= hash >> 16u;
		hash *= 0x7feb352du;
		hash ^= hash >> 15u;
		hash *= 0x846ca68bu;
		hash ^= hash >> 16u;
		return hash;
	}

	glm::ivec3 PlanetVoxelOctreeStorage::getRootCoordinate(const glm::ivec3& chunk_coordinate)
	{
		glm::ivec3 root_coordinate;
		for(int32 axis = 0; axis < 3; ++axis)
		{
			root_coordinate[axis] = chunk_coordinate[axis] / static_cast<int32>(planet_voxel_octree::root_chunk_span);
			if(chunk_coordinate[axis] % static_cast<int32>(planet_voxel_octree::root_chunk_span) < 0)
			{
				--root_coordinate[axis];
			}
		}
		return root_coordinate;
	}

	glm::ivec3 PlanetVoxelOctreeStorage::getLocalChunkCoordinate(const glm::ivec3& chunk_coordinate,
		const glm::ivec3& root_coordinate)
	{
		return chunk_coordinate - root_coordinate * static_cast<int32>(planet_voxel_octree::root_chunk_span);
	}

	uint32 PlanetVoxelOctreeStorage::getChildIndex(const glm::ivec3& local_chunk_coordinate, uint32 level)
	{
		const uint32 bit = (planet_voxel_octree::chunk_tree_levels - 1 - level) * 2;
		return (static_cast<uint32>(local_chunk_coordinate.x >> bit) & 3u)
			| ((static_cast<uint32>(local_chunk_coordinate.y >> bit) & 3u) << 2u)
			| ((static_cast<uint32>(local_chunk_coordinate.z >> bit) & 3u) << 4u);
	}

	uint32 PlanetVoxelOctreeStorage::findRoot(const glm::ivec3& root_coordinate) const
	{
		uint32 bucket = hashRootKey(root_coordinate) & planet_voxel_octree::root_lookup_mask;
		for(uint32 probe = 0; probe < planet_voxel_octree::root_lookup_capacity; ++probe)
		{
			const RootLookupEntry& entry = root_lookup[bucket];
			if(entry.node_index == planet_voxel_octree::invalid_index)
			{
				return planet_voxel_octree::invalid_index;
			}
			if(entry.root_coordinate == root_coordinate)
			{
				return bucket;
			}
			bucket = (bucket + 1) & planet_voxel_octree::root_lookup_mask;
		}
		return planet_voxel_octree::invalid_index;
	}

	uint32 PlanetVoxelOctreeStorage::getOrCreateRoot(const glm::ivec3& root_coordinate)
	{
		uint32 bucket = hashRootKey(root_coordinate) & planet_voxel_octree::root_lookup_mask;
		for(uint32 probe = 0; probe < planet_voxel_octree::root_lookup_capacity; ++probe)
		{
			RootLookupEntry& entry = root_lookup[bucket];
			if(entry.node_index == planet_voxel_octree::invalid_index)
			{
				entry.root_coordinate = root_coordinate;
				entry.node_index = allocateNode();
				active_root_buckets.pushMove(bucket);
				return bucket;
			}
			if(entry.root_coordinate == root_coordinate)
			{
				return bucket;
			}
			bucket = (bucket + 1) & planet_voxel_octree::root_lookup_mask;
		}
		formatFatalError("Planet voxel octree root lookup table is full");
		return planet_voxel_octree::invalid_index;
	}

	void PlanetVoxelOctreeStorage::resetForPlanet(PlanetId planet_id)
	{
		if(current_planet_id == planet_id)
		{
			return;
		}
		current_planet_id = planet_id;
		active_root_buckets.resize(0);
		free_node_indices.resize(0);
		chunk_states.reset();
		next_chunk_index = 0;
		allocated_chunk_count = 0;
		for(uint32 index = 0; index < planet_voxel_octree::node_capacity; ++index)
		{
			free_node_indices.pushMove(planet_voxel_octree::node_capacity - index - 1);
		}
		for(uint32 index = 0; index < planet_voxel_octree::root_lookup_capacity; ++index)
		{
			root_lookup[index].root_coordinate = glm::ivec3(0);
			root_lookup[index].node_index = planet_voxel_octree::invalid_index;
		}
	}

	uint32 PlanetVoxelOctreeStorage::allocateNode()
	{
		if(free_node_indices.empty())
		{
			formatFatalError("Planet voxel storage octree exceeded its fixed node capacity of %", planet_voxel_octree::node_capacity);
		}
		const uint32 node_index = free_node_indices.pop();
		nodes[node_index] = PlanetVoxelOctreeNode();
		return node_index;
	}

	uint32 PlanetVoxelOctreeStorage::allocateChunk()
	{
		while(next_chunk_index < planet_voxel_octree::max_cached_chunk_count
			&& chunk_states.get(next_chunk_index)
				!= static_cast<uint8>(PlanetVoxelOctreeChunkState::free))
		{
			++next_chunk_index;
		}
		if(next_chunk_index >= planet_voxel_octree::max_cached_chunk_count)
		{
			formatFatalError("Planet voxel chunk storage exceeded its fixed capacity of %",
				planet_voxel_octree::max_cached_chunk_count);
		}
		const uint32 chunk_index = next_chunk_index++;
		chunk_states.set(chunk_index, static_cast<uint8>(PlanetVoxelOctreeChunkState::cached));
		++allocated_chunk_count;
		PlanetVoxelOctreeChunkData& chunk = chunks[chunk_index];
		chunk.pending_voxel_mask.reset();
		chunk.seed_voxel_mask.reset();
		chunk.content_revision = 0;
		for(size_t voxel_index = 0; voxel_index < planet_voxel_octree::chunk_voxel_count; ++voxel_index)
		{
			chunk.voxel_data[voxel_index] = PlanetVoxelOctreeVoxel{};
		}
		return chunk_index;
	}

	size_t PlanetVoxelOctreeStorage::findChunk(PlanetId planet_id, const glm::ivec3& chunk_coordinate) const
	{
		if(planet_id != current_planet_id)
		{
			return planet_voxel_octree::invalid_chunk_index;
		}
		const glm::ivec3 root_coordinate = getRootCoordinate(chunk_coordinate);
		const uint32 root_index = findRoot(root_coordinate);
		if(root_index == planet_voxel_octree::invalid_index)
		{
			return planet_voxel_octree::invalid_chunk_index;
		}
		const glm::ivec3 local_chunk_coordinate = getLocalChunkCoordinate(chunk_coordinate, root_coordinate);
		uint32 node_index = root_lookup[root_index].node_index;
		for(uint32 level = 0; level < planet_voxel_octree::chunk_tree_levels; ++level)
		{
			const uint32 child = nodes[node_index].child_indices[getChildIndex(local_chunk_coordinate, level)];
			if(child == planet_voxel_octree::invalid_index)
			{
				return planet_voxel_octree::invalid_chunk_index;
			}
			if(level + 1 == planet_voxel_octree::chunk_tree_levels)
			{
				return (child & planet_voxel_octree::leaf_index_bit) != 0
					? static_cast<size_t>(child & ~planet_voxel_octree::leaf_index_bit) : planet_voxel_octree::invalid_chunk_index;
			}
			if((child & planet_voxel_octree::leaf_index_bit) != 0)
			{
				return planet_voxel_octree::invalid_chunk_index;
			}
			node_index = child;
		}
		return planet_voxel_octree::invalid_chunk_index;
	}

	size_t PlanetVoxelOctreeStorage::getOrCreateChunk(PlanetId planet_id,
		const glm::ivec3& chunk_coordinate)
	{
		const size_t existing_index = findChunk(planet_id, chunk_coordinate);
		if(existing_index != planet_voxel_octree::invalid_chunk_index)
		{
			return existing_index;
		}
		resetForPlanet(planet_id);
		const glm::ivec3 root_coordinate = getRootCoordinate(chunk_coordinate);
		const uint32 root_index = getOrCreateRoot(root_coordinate);
		const glm::ivec3 local_chunk_coordinate = getLocalChunkCoordinate(chunk_coordinate, root_coordinate);
		uint32 node_index = root_lookup[root_index].node_index;
		for(uint32 level = 0; level < planet_voxel_octree::chunk_tree_levels; ++level)
		{
			const uint32 child_index = getChildIndex(local_chunk_coordinate, level);
			uint32 child = nodes[node_index].child_indices[child_index];
			if(level + 1 == planet_voxel_octree::chunk_tree_levels)
			{
				const uint32 chunk_index = allocateChunk();
				nodes[node_index].child_indices[child_index]
					= planet_voxel_octree::leaf_index_bit | chunk_index;
				return chunk_index;
			}
			if(child == planet_voxel_octree::invalid_index)
			{
				child = allocateNode();
				nodes[node_index].child_indices[child_index] = child;
			}
			else if((child & planet_voxel_octree::leaf_index_bit) != 0)
			{
				formatFatalError("Planet voxel octree has a leaf above its chunk depth");
			}
			node_index = child;
		}
		return planet_voxel_octree::invalid_chunk_index;
	}

	size_t PlanetVoxelOctreeStorage::getChunkCount() const
	{
		return allocated_chunk_count;
	}

	PlanetId PlanetVoxelOctreeStorage::getCurrentPlanetId() const
	{
		return current_planet_id;
	}

	void PlanetVoxelOctreeStorage::setCurrentPlanet(PlanetId planet_id)
	{
		resetForPlanet(planet_id);
	}

	void PlanetVoxelOctreeStorage::collectNodeChunkLocations(uint32 node_index,
		const glm::ivec3& root_coordinate, uint32 level, const glm::ivec3& local_coordinate,
		danikk_framework::DynamicArray<PlanetVoxelOctreeChunkLocation>& locations) const
	{
		const uint32 shift = (planet_voxel_octree::chunk_tree_levels - 1 - level) * 2;
		for(uint32 child_slot = 0; child_slot < 64; ++child_slot)
		{
			const uint32 child = nodes[node_index].child_indices[child_slot];
			if(child == planet_voxel_octree::invalid_index)
			{
				continue;
			}
			const glm::ivec3 digit(static_cast<int32>(child_slot & 3u),
				static_cast<int32>((child_slot >> 2u) & 3u),
				static_cast<int32>((child_slot >> 4u) & 3u));
			const glm::ivec3 child_coordinate = local_coordinate + digit * static_cast<int32>(1u << shift);
			if(level + 1 == planet_voxel_octree::chunk_tree_levels)
			{
				if((child & planet_voxel_octree::leaf_index_bit) == 0)
				{
					continue;
				}
				PlanetVoxelOctreeChunkLocation location;
				location.chunk_index = child & ~planet_voxel_octree::leaf_index_bit;
				location.chunk_coordinate = root_coordinate * static_cast<int32>(planet_voxel_octree::root_chunk_span)
					+ child_coordinate;
				locations.pushMove(location);
				continue;
			}
			if((child & planet_voxel_octree::leaf_index_bit) != 0)
			{
				continue;
			}
			collectNodeChunkLocations(child, root_coordinate, level + 1, child_coordinate, locations);
		}
	}

	void PlanetVoxelOctreeStorage::collectChunkLocations(
		danikk_framework::DynamicArray<PlanetVoxelOctreeChunkLocation>& locations) const
	{
		locations.resize(0);
		for(uint32 root_bucket : active_root_buckets)
		{
			const RootLookupEntry& root = root_lookup[root_bucket];
			if(root.node_index == planet_voxel_octree::invalid_index)
			{
				continue;
			}
			collectNodeChunkLocations(root.node_index, root.root_coordinate, 0, glm::ivec3(0), locations);
		}
	}

	const PlanetVoxelOctreeChunkData& PlanetVoxelOctreeStorage::getChunk(size_t chunk_index) const
	{
		return chunks[chunk_index];
	}

	PlanetVoxelOctreeChunkData& PlanetVoxelOctreeStorage::getMutableChunk(size_t chunk_index)
	{
		return chunks[chunk_index];
	}

	PlanetVoxelOctreeVoxelState PlanetVoxelOctreeStorage::getVoxelState(size_t chunk_index, size_t voxel_index) const
	{
		return chunks[chunk_index].voxel_data[voxel_index].state;
	}

	PlanetVoxelOctreeChunkState PlanetVoxelOctreeStorage::getChunkState(size_t chunk_index) const
	{
		return static_cast<PlanetVoxelOctreeChunkState>(chunk_states.get(chunk_index));
	}

	void PlanetVoxelOctreeStorage::setChunkState(size_t chunk_index, PlanetVoxelOctreeChunkState state)
	{
		chunk_states.set(chunk_index, static_cast<uint8>(state));
	}

	void PlanetVoxelOctreeStorage::setVoxelState(size_t chunk_index, size_t voxel_index,
		PlanetVoxelOctreeVoxelState state)
	{
		chunks[chunk_index].voxel_data[voxel_index].state = state;
	}

	PlanetVoxelOctreeDensityState PlanetVoxelOctreeStorage::getDensityState(size_t chunk_index, size_t voxel_index) const
	{
		return chunks[chunk_index].voxel_data[voxel_index].density_state;
	}

	void PlanetVoxelOctreeStorage::setDensityState(size_t chunk_index, size_t voxel_index,
		PlanetVoxelOctreeDensityState state)
	{
		chunks[chunk_index].voxel_data[voxel_index].density_state = state;
	}

	bool PlanetVoxelOctreeStorage::isVoxelPending(size_t chunk_index, size_t voxel_index) const
	{
		return chunks[chunk_index].pending_voxel_mask.getByIndex(static_cast<uint32>(voxel_index));
	}

	bool PlanetVoxelOctreeStorage::isVoxelSeed(size_t chunk_index, size_t voxel_index) const
	{
		return chunks[chunk_index].seed_voxel_mask.getByIndex(static_cast<uint32>(voxel_index));
	}

	bool PlanetVoxelOctreeStorage::markVoxelPending(size_t chunk_index, size_t voxel_index, bool is_seed)
	{
		PlanetVoxelOctreeChunkData& chunk = chunks[chunk_index];
		if(chunk.pending_voxel_mask.getByIndex(static_cast<uint32>(voxel_index)))
		{
			return false;
		}
		chunk.pending_voxel_mask.setByIndex(static_cast<uint32>(voxel_index));
		if(is_seed)
		{
			chunk.seed_voxel_mask.setByIndex(static_cast<uint32>(voxel_index));
		}
		return true;
	}

	void PlanetVoxelOctreeStorage::clearVoxelPending(size_t chunk_index, size_t voxel_index)
	{
		PlanetVoxelOctreeChunkData& chunk = chunks[chunk_index];
		chunk.pending_voxel_mask.setByIndex(static_cast<uint32>(voxel_index), false);
		chunk.seed_voxel_mask.setByIndex(static_cast<uint32>(voxel_index), false);
	}

	void PlanetVoxelOctreeStorage::clearPendingVoxels()
	{
		for(uint32 chunk_index = 0; chunk_index < planet_voxel_octree::max_cached_chunk_count; ++chunk_index)
		{
			if(chunk_states.get(chunk_index) == static_cast<uint8>(PlanetVoxelOctreeChunkState::free))
			{
				continue;
			}
			chunks[chunk_index].pending_voxel_mask.reset();
			chunks[chunk_index].seed_voxel_mask.reset();
		}
	}
}

#include <limits>
#include <utility>

#include <danikk_space_engine/render/planet_lod_chunk_cache.h>

namespace danikk_space_engine
{
	void PlanetLodChunkCache::CollisionMask::setEmpty(uint32 level, uint32 node_index, bool empty)
	{
		constexpr uint32 word_offsets[4] = {0, 1, 2, 4};
		constexpr uint32 node_counts[4] = {1, 8, 64, 512};
		if(level >= 4 || node_index >= node_counts[level])
		{
			return;
		}
		const uint32 word_index = word_offsets[level] + node_index / 32;
		const uint32 bit = 1u << (node_index % 32);
		if(empty)
		{
			words[word_index] |= bit;
		}
		else
		{
			words[word_index] &= ~bit;
		}
	}

	bool PlanetLodChunkCache::CollisionMask::isEmpty(uint32 level, uint32 node_index) const
	{
		constexpr uint32 word_offsets[4] = {0, 1, 2, 4};
		constexpr uint32 node_counts[4] = {1, 8, 64, 512};
		if(level >= 4 || node_index >= node_counts[level])
		{
			return false;
		}
		const uint32 word_index = word_offsets[level] + node_index / 32;
		return (words[word_index] & (1u << (node_index % 32))) != 0;
	}

	bool PlanetLodChunkCache::Key::operator==(const Key& other) const
	{
		return planet_id == other.planet_id && lod_level == other.lod_level
			&& chunk_x == other.chunk_x && chunk_y == other.chunk_y && chunk_z == other.chunk_z;
	}

	size_t PlanetLodChunkCache::KeyHash::operator()(const Key& key) const
	{
		size_t hash = std::hash<PlanetId>{}(key.planet_id);
		hash ^= std::hash<int>{}(key.lod_level) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		hash ^= std::hash<int64>{}(key.chunk_x) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		hash ^= std::hash<int64>{}(key.chunk_y) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		hash ^= std::hash<int64>{}(key.chunk_z) + 0x9e3779b9u + (hash << 6u) + (hash >> 2u);
		return hash;
	}

	PlanetLodChunkCache::PlanetLodChunkCache()
	{
		entries.resize(capacity);
	}

	void PlanetLodChunkCache::shutdown()
	{
		for(size_t slot = 0; slot < entries.size(); ++slot)
		{
			remove(slot);
		}
		index.clear();
		clock = 0;
	}

	int32 PlanetLodChunkCache::find(const Key& key) const
	{
		const auto found = index.find(key);
		return found == index.end() ? -1 : static_cast<int32>(found->second);
	}

	void PlanetLodChunkCache::markUsed(size_t slot)
	{
		entries[slot].last_used = ++clock;
	}

	int32 PlanetLodChunkCache::store(const Key& key, uint64 terrain_revision, bool has_positive_density,
		const CollisionMask& collision_mask,
		danikk_framework::DynamicArray<float>& terrain_density,
		danikk_framework::DynamicArray<float>& fluid_density,
		danikk_framework::DynamicArray<uint8>& materials,
		danikk_framework::DynamicArray<glm::vec4>& gradient, size_t expected_sample_count,
		std::span<const int32> referenced_slots)
	{
		if(terrain_density.size() != expected_sample_count || fluid_density.size() != terrain_density.size()
			|| materials.size() != terrain_density.size() || gradient.size() != terrain_density.size())
		{
			return -1;
		}
		const int32 existing_index = find(key);
		if(existing_index >= 0)
		{
			Entry& entry = entries[existing_index];
			if(entry.terrain_revision == terrain_revision)
			{
				markUsed(static_cast<size_t>(existing_index));
				return existing_index;
			}
		}
		size_t slot = capacity;
		for(size_t candidate = 0; candidate < entries.size(); ++candidate)
		{
			if(entries[candidate].key.planet_id == 0)
			{
				slot = candidate;
				break;
			}
		}
		if(slot == capacity)
		{
			uint64 least_recent_use = std::numeric_limits<uint64>::max();
			for(size_t candidate = 0; candidate < entries.size(); ++candidate)
			{
				if(!isReferenced(candidate, referenced_slots) && entries[candidate].last_used < least_recent_use)
				{
					least_recent_use = entries[candidate].last_used;
					slot = candidate;
				}
			}
		}
		if(slot == capacity)
		{
			return -1;
		}
		remove(slot);
		Entry& entry = entries[slot];
		entry.key = key;
		entry.terrain_revision = terrain_revision;
		entry.last_used = ++clock;
		entry.has_positive_density = has_positive_density;
		entry.collision_mask = collision_mask;
		entry.terrain_density = std::move(terrain_density);
		entry.fluid_density = std::move(fluid_density);
		entry.materials = std::move(materials);
		entry.gradient = std::move(gradient);
		index[key] = slot;
		return static_cast<int32>(slot);
	}

	void PlanetLodChunkCache::remove(size_t slot)
	{
		Entry& entry = entries[slot];
		if(entry.key.planet_id != 0)
		{
			const auto found = index.find(entry.key);
			if(found != index.end() && found->second == slot)
			{
				index.erase(found);
			}
		}
		entry = {};
	}

	bool PlanetLodChunkCache::isReferenced(size_t slot, std::span<const int32> referenced_slots) const
	{
		for(const int32 referenced_slot : referenced_slots)
		{
			if(referenced_slot == static_cast<int32>(slot))
			{
				return true;
			}
		}
		return false;
	}

	size_t PlanetLodChunkCache::size() const
	{
		return entries.size();
	}

	PlanetLodChunkCache::Entry& PlanetLodChunkCache::getEntry(size_t slot)
	{
		return entries[slot];
	}

	const PlanetLodChunkCache::Entry& PlanetLodChunkCache::getEntry(size_t slot) const
	{
		return entries[slot];
	}
}

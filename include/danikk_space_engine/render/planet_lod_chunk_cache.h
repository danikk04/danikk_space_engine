#pragma once

#include <cstddef>
#include <span>
#include <unordered_map>

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	/// @brief Owns stable CPU cache slots for sampled planet LOD chunks.
	class PlanetLodChunkCache
	{
	public:
		static constexpr uint32 slots_per_axis = 8;
		static constexpr size_t capacity = slots_per_axis * slots_per_axis * slots_per_axis;

		struct Key
		{
			PlanetId planet_id = 0; ///< Planet whose scalar field produced this chunk.
			int lod_level = -1; ///< Absolute LOD represented by this chunk.
			int64 chunk_x = 0; ///< Snapped chunk coordinate in the LOD's sample grid.
			int64 chunk_y = 0; ///< Snapped chunk coordinate in the LOD's sample grid.
			int64 chunk_z = 0; ///< Snapped chunk coordinate in the LOD's sample grid.
			bool operator==(const Key& other) const;
		};

		struct KeyHash
		{
			size_t operator()(const Key& key) const;
		};

		struct CollisionMask
		{
			static constexpr uint32 word_count = 20; ///< 1+8+64+512 bits occupy five aligned uvec4 values.
			uint32 words[word_count] = {}; ///< Set bits mark regions guaranteed empty of both terrain and fluid.

			void setEmpty(uint32 level, uint32 node_index, bool empty);
			bool isEmpty(uint32 level, uint32 node_index) const;
		};
		static_assert(sizeof(CollisionMask) == CollisionMask::word_count * sizeof(uint32));
		static_assert((CollisionMask::word_count * sizeof(uint32)) % 16 == 0);

		struct Entry
		{
			Key key; ///< Hash-table key identifying this cached chunk.
			uint64 terrain_revision = 0; ///< Terrain edit revision sampled into the arrays.
			uint64 last_used = 0; ///< LRU timestamp used to select an entry for eviction.
			bool has_positive_density = false; ///< Occupancy classification for fast LOD selection.
			CollisionMask collision_mask; ///< Aligned bit hierarchy used to skip guaranteed-empty regions.
			danikk_framework::DynamicArray<float> terrain_density; ///< Pending upload of this chunk's terrain samples.
			danikk_framework::DynamicArray<float> fluid_density; ///< Pending upload of this chunk's fluid samples.
			danikk_framework::DynamicArray<uint8> materials; ///< Pending upload of this chunk's material IDs.
			danikk_framework::DynamicArray<glm::vec4> gradient; ///< Pending upload of this chunk's density gradients.
		};

	private:
		danikk_framework::DynamicArray<Entry> entries; ///< Fixed slot array; slot indices remain stable while referenced by LOD windows.
		std::unordered_map<Key, size_t, KeyHash> index; ///< Maps chunk keys to stable cache slots.
		uint64 clock = 0; ///< Monotonic LRU access counter.

		bool isReferenced(size_t slot, std::span<const int32> referenced_slots) const;

	public:
		PlanetLodChunkCache();
		void shutdown();
		int32 find(const Key& key) const;
		void markUsed(size_t slot);
		int32 store(const Key& key, uint64 terrain_revision, bool has_positive_density,
			const CollisionMask& collision_mask,
			danikk_framework::DynamicArray<float>& terrain_density,
			danikk_framework::DynamicArray<float>& fluid_density,
			danikk_framework::DynamicArray<uint8>& materials,
			danikk_framework::DynamicArray<glm::vec4>& gradient,
			size_t expected_sample_count, std::span<const int32> referenced_slots);
		void remove(size_t slot);
		size_t size() const;
		Entry& getEntry(size_t slot);
		const Entry& getEntry(size_t slot) const;
	};
}

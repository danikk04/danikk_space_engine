#pragma once

#include <span>

#include <danikk_framework/array.h>
#include <danikk_space_engine/render/planet_lod_chunk_cache.h>
#include <danikk_space_engine/render/planet_lod_generator.h>

namespace danikk_space_engine
{
	class PlanetData;

	/// @brief Maintains requested LOD windows and assembles them from generated cached chunks.
	class PlanetLodWindowManager
	{
	public:
		static constexpr uint32 lod_count = 8; ///< Number of local LOD volumes retained in the atlas.
		static constexpr uint32 block_samples = 16; ///< Samples along one axis of one generated block.
		static constexpr uint32 blocks_per_axis = 3; ///< Generated block count along each LOD-window axis.
		static constexpr uint32 samples_per_lod = block_samples * blocks_per_axis;
		static constexpr uint32 chunk_halo = 1; ///< Border samples retained around each independently stored chunk.
		static constexpr uint32 chunk_texture_size = block_samples + chunk_halo * 2;
		static constexpr uint32 max_chunk_uploads_per_frame = 8;

		struct Window
		{
			int32 chunk_cache_slots[27]; ///< Stable cache slots for this LOD's 3x3x3 chunk neighborhood.
			glm::dvec3 origin = glm::dvec3(0.0); ///< Planet-local origin of sample coordinate (0, 0, 0).
			glm::dvec3 replacement_origin = glm::dvec3(0.0); ///< Origin of the generated replacement window.
			int lod_level = -1; ///< Absolute terrain LOD represented by this slot.
			int replacement_lod_level = -1; ///< Absolute LOD represented by the replacement window.
			PlanetId planet_id = 0; ///< Planet identity that produced these samples.
			PlanetId replacement_planet_id = 0; ///< Planet identity that produced the replacement window.
			uint64 terrain_revision = 0; ///< Edit revision sampled into the arrays.
			uint64 replacement_terrain_revision = 0; ///< Edit revision sampled into the replacement arrays.
			bool has_positive_density = false; ///< True when at least one sample contains terrain or fluid.
			bool ready = false; ///< True after this LOD has a complete stable cache-slot map.
			bool replacement_upload_pending = false; ///< True while the frame thread waits for replacement chunks to upload.
		};

	private:
		danikk_framework::Array<Window, lod_count> windows; ///< Resident and replacement LOD windows.
		PlanetLodGenerator lod_generator; ///< Background sampler for requested windows.
		PlanetLodChunkCache chunk_cache; ///< Stable chunk slots backing the resident windows.

		friend PlanetLodWindowManager& getPlanetLodWindowManager();
		PlanetLodWindowManager();

		int32 storeChunk(const PlanetLodChunkCache::Key& key, uint64 terrain_revision,
			bool has_positive_density, const PlanetLodChunkCache::CollisionMask& collision_mask,
			danikk_framework::DynamicArray<float>& terrain_density,
			danikk_framework::DynamicArray<float>& fluid_density,
			danikk_framework::DynamicArray<uint8>& materials,
			danikk_framework::DynamicArray<glm::vec4>& gradient);
		static void buildCollisionMask(const float* terrain_density, const float* fluid_density,
			PlanetLodChunkCache::CollisionMask& collision_mask);
	public:
		void shutdown();
		void invalidateInactiveWindows(PlanetId planet_id, int base_lod, const glm::dvec3& camera_position);
		void pollGenerationJobs(PlanetId active_planet_id, int active_base_lod,
			const glm::dvec3& active_camera_position);
		void ensureGenerationJobs(const PlanetData& planet, int base_lod, const glm::dvec3& camera_position);
		bool hasReadyWindow(PlanetId planet_id, int base_lod) const;
		const Window& getWindow(uint32 index) const;
		size_t getChunkUploadSlotCount() const;
		int32 findChunk(const PlanetLodChunkCache::Key& key) const;
		const PlanetLodChunkCache::Entry& getChunkUploadEntry(size_t slot) const;
		void copyCollisionMasks(std::span<uint32> destination) const;
		void removeChunk(size_t slot);
		void markChunkUploaded(size_t slot);
		void cancelReplacementUpload(uint32 index);
		void completeReplacementUpload(uint32 index, std::span<const int32> resolved_chunk_slots,
			bool has_positive_density);
		static size_t sampleIndex(uint32 x, uint32 y, uint32 z);
		static glm::dvec3 lodOrigin(int level, const glm::dvec3& camera_position, double block_sample_count);
		static PlanetLodChunkCache::Key makeChunkCacheKey(PlanetId planet_id, int level,
			const glm::dvec3& lod_origin, uint32 chunk_x, uint32 chunk_y, uint32 chunk_z);
	};

	PlanetLodWindowManager& getPlanetLodWindowManager();
}

#pragma once

#include <danikk_framework/array.h>
#include <danikk_framework/dynamic_array.h>
#include <danikk_framework/thread.h>
#include <danikk_space_engine/id.h>
#include <cstddef>
#include <unordered_map>

namespace danikk_space_engine
{
	class PlanetSurfaceRenderer;

	class PlanetData;

	/// @brief Streams scalar-field chunks into stable GPU cache slots for each active LOD window.
	class PlanetRenderSystem
	{
		static constexpr uint32 lod_count = 8; ///< Number of local LOD volumes retained in the atlas.
		static constexpr uint32 block_samples = 16; ///< Samples along one axis of one generated block.
		static constexpr uint32 blocks_per_axis = 3; ///< Generated block count along each LOD-window axis.
		static constexpr uint32 samples_per_lod = block_samples * blocks_per_axis; ///< Sample side of one assembled LOD volume.
		static constexpr uint32 chunk_halo = 1; ///< Extra border samples retained around each independently stored chunk.
		static constexpr uint32 chunk_texture_size = block_samples + chunk_halo * 2;
		static constexpr uint32 chunk_cache_slots_per_axis = 8;
		static constexpr size_t lod_cache_capacity = chunk_cache_slots_per_axis * chunk_cache_slots_per_axis * chunk_cache_slots_per_axis;
		static constexpr uint32 max_chunk_uploads_per_frame = 8;

		struct LodCacheKey
		{
			PlanetId planet_id = 0; ///< Planet whose scalar field produced the cached window.
			int lod_level = -1; ///< Absolute LOD represented by the window.
			int64 chunk_x = 0; ///< Snapped chunk coordinate in the LOD's 16-sample grid.
			int64 chunk_y = 0; ///< Snapped chunk coordinate in the LOD's 16-sample grid.
			int64 chunk_z = 0; ///< Snapped chunk coordinate in the LOD's 16-sample grid.

			bool operator==(const LodCacheKey& other) const;
		};

		struct LodCacheKeyHash
		{
			size_t operator()(const LodCacheKey& key) const;
		};

		struct LodWindow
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
			bool has_positive_density = false; ///< True when at least one sample contains terrain or water.
			bool ready = false; ///< True after this LOD has a complete stable cache-slot map.
			bool replacement_upload_pending = false; ///< True while the frame thread waits for replacement chunks to upload.
		};

		struct LodGenerationJob
		{
			danikk_framework::Task task; ///< Worker task generating this LOD window.
			const PlanetData* planet = nullptr; ///< Live planet data read by the worker.
			glm::dvec3 origin = glm::dvec3(0.0); ///< Planet-local origin of the requested sample window.
			double step = 1.0; ///< Metres represented by one sample interval.
			int lod_level = -1; ///< Absolute LOD requested for this job.
			uint64 terrain_revision = 0; ///< Terrain revision captured when the job was scheduled.
			bool has_positive_density = false; ///< Worker result indicating whether this volume contains terrain or water.
			bool active = false; ///< True while the worker may access the job's arrays.
			danikk_framework::DynamicArray<float> terrain_density; ///< Worker output for signed terrain density.
			danikk_framework::DynamicArray<float> fluid_density; ///< Worker output for fluid, kept separate from terrain density.
			danikk_framework::DynamicArray<uint8> materials; ///< Worker output for material IDs.
			danikk_framework::DynamicArray<glm::vec4> gradient; ///< Worker output for surface normals.
		};

		struct LodCacheEntry
		{
			LodCacheKey key; ///< Hash-table key identifying this cached chunk.
			uint64 terrain_revision = 0; ///< Terrain edit revision sampled into the arrays.
			uint64 last_used = 0; ///< LRU timestamp used to select an entry for eviction.
			bool has_positive_density = false; ///< Cached occupancy classification for fast LOD selection.
			danikk_framework::DynamicArray<float> terrain_density; ///< Pending upload of this chunk's terrain samples.
			danikk_framework::DynamicArray<float> fluid_density; ///< Pending upload of this chunk's fluid samples.
			danikk_framework::DynamicArray<uint8> materials; ///< Pending upload of this chunk's material IDs.
			danikk_framework::DynamicArray<glm::vec4> gradient; ///< Pending upload of this chunk's density gradients.
		};

		danikk_framework::Array<LodWindow, lod_count> lod_windows; ///< Resident CPU-side LOD volumes.
		danikk_framework::Array<LodGenerationJob, lod_count> generation_jobs; ///< Background tasks generating requested LOD volumes.
		danikk_framework::DynamicArray<LodCacheEntry> lod_cache_entries; ///< Fixed-slot CPU metadata and upload queue for the GPU chunk atlas.
		std::unordered_map<LodCacheKey, size_t, LodCacheKeyHash> lod_cache_index; ///< Maps chunk keys to stable atlas slots.
		uint64 lod_cache_clock; ///< Monotonic access counter for LRU ordering.
		PlanetId sampled_planet_id; ///< Planet currently selected for volume streaming.
		int sampled_base_lod; ///< Lowest-resolution index selected from camera altitude.
		glm::dvec3 sampled_camera_position; ///< Camera position in selected planet-local coordinates.
		double sampled_camera_height; ///< Camera height relative to the selected terrain surface.
		uint64 sampled_terrain_revision; ///< Terrain edit revision requested by the current windows.
		bool has_render_target; ///< True while the camera is associated with a planet.

		friend PlanetRenderSystem& getPlanetRenderSystem();
		friend class PlanetSurfaceRenderer;
		PlanetRenderSystem();
		PlanetRenderSystem(const PlanetRenderSystem&) = delete;
		PlanetRenderSystem& operator=(const PlanetRenderSystem&) = delete;

		void ensureGenerationJobs(const PlanetData& planet, int base_lod, const glm::dvec3& camera_position);
		void pollGenerationJobs();
		void invalidateInactiveWindows(PlanetId planet_id, int base_lod,
			const glm::dvec3& camera_position);
		int32 storeLodCacheChunk(const LodCacheKey& key, uint64 terrain_revision, bool has_positive_density,
			danikk_framework::DynamicArray<float>& terrain_density, danikk_framework::DynamicArray<float>& fluid_density,
			danikk_framework::DynamicArray<uint8>& materials,
			danikk_framework::DynamicArray<glm::vec4>& gradient);
		void removeLodCacheEntry(size_t index);
		bool isLodCacheSlotReferenced(size_t slot) const;
		static int targetBaseLod(double height, int maximum_lod);
		static size_t sampleIndex(uint32 x, uint32 y, uint32 z);
		static glm::dvec3 lodOrigin(int level, const glm::dvec3& camera_position, double block_sample_count);
		static LodCacheKey makeChunkCacheKey(PlanetId planet_id, int level, const glm::dvec3& lod_origin,
			uint32 chunk_x, uint32 chunk_y, uint32 chunk_z);
		static void generateLod(void* argument);

	public:
		void shutdown();
		void tick();
	};

	PlanetRenderSystem& getPlanetRenderSystem();
}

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

	/// @brief Streams CPU scalar-field LOD windows for the planet surface renderer.
	class PlanetRenderSystem
	{
		static constexpr uint32 lod_count = 8; ///< Number of local LOD volumes retained in the atlas.
		static constexpr uint32 block_samples = 16; ///< Samples along one axis of one generated block.
		static constexpr uint32 blocks_per_axis = 3; ///< Generated block count along each LOD-window axis.
		static constexpr uint32 samples_per_lod = block_samples * blocks_per_axis; ///< Sample side of one assembled LOD volume.
		static constexpr size_t lod_cache_capacity = 120; ///< Retained CPU windows, bounded to about 266 MiB of sample data.

		struct LodCacheKey
		{
			PlanetId planet_id = 0; ///< Planet whose scalar field produced the cached window.
			int lod_level = -1; ///< Absolute LOD represented by the window.
			int64 window_x = 0; ///< Snapped window coordinate in the LOD's 16-sample grid.
			int64 window_y = 0; ///< Snapped window coordinate in the LOD's 16-sample grid.
			int64 window_z = 0; ///< Snapped window coordinate in the LOD's 16-sample grid.

			bool operator==(const LodCacheKey& other) const;
		};

		struct LodCacheKeyHash
		{
			size_t operator()(const LodCacheKey& key) const;
		};

		struct LodWindow
		{
			danikk_framework::DynamicArray<float> density; ///< CPU density samples awaiting raycast upload.
			danikk_framework::DynamicArray<uint8> materials; ///< CPU material IDs aligned with density samples.
			danikk_framework::DynamicArray<glm::vec4> gradient; ///< Precomputed density gradients used for surface lighting.
			danikk_framework::DynamicArray<float> replacement_density; ///< Generated replacement samples retained until their GPU upload.
			danikk_framework::DynamicArray<uint8> replacement_materials; ///< Replacement material IDs aligned with replacement density.
			danikk_framework::DynamicArray<glm::vec4> replacement_gradient; ///< Replacement gradients aligned with replacement density.
			glm::dvec3 origin = glm::dvec3(0.0); ///< Planet-local origin of sample coordinate (0, 0, 0).
			glm::dvec3 replacement_origin = glm::dvec3(0.0); ///< Origin of the generated replacement window.
			int lod_level = -1; ///< Absolute terrain LOD represented by this slot.
			int replacement_lod_level = -1; ///< Absolute LOD represented by the replacement window.
			PlanetId planet_id = 0; ///< Planet identity that produced these samples.
			PlanetId replacement_planet_id = 0; ///< Planet identity that produced the replacement window.
			uint64 terrain_revision = 0; ///< Edit revision sampled into the arrays.
			uint64 replacement_terrain_revision = 0; ///< Edit revision sampled into the replacement arrays.
			bool has_positive_density = false; ///< True when at least one sample contains terrain or water.
			bool replacement_has_positive_density = false; ///< Occupancy flag for the pending replacement window.
			bool ready = false; ///< True after a generation task published its arrays.
			bool upload_pending = false; ///< True while the frame thread restores this window to its atlas slot.
			bool replacement_upload_pending = false; ///< True while the frame thread must upload and promote the replacement.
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
			danikk_framework::DynamicArray<float> density; ///< Worker output for signed terrain and water density.
			danikk_framework::DynamicArray<uint8> materials; ///< Worker output for material IDs.
			danikk_framework::DynamicArray<glm::vec4> gradient; ///< Worker output for surface normals.
		};

		struct LodCacheEntry
		{
			LodCacheKey key; ///< Hash-table key identifying this cached window.
			uint64 terrain_revision = 0; ///< Terrain edit revision sampled into the arrays.
			uint64 last_used = 0; ///< LRU timestamp used to select an entry for eviction.
			bool has_positive_density = false; ///< Cached occupancy classification for fast LOD selection.
			danikk_framework::DynamicArray<float> density; ///< Cached signed terrain and water density samples.
			danikk_framework::DynamicArray<uint8> materials; ///< Cached material IDs aligned with density samples.
			danikk_framework::DynamicArray<glm::vec4> gradient; ///< Cached density gradients used for surface lighting.
		};

		danikk_framework::Array<LodWindow, lod_count> lod_windows; ///< Resident CPU-side LOD volumes.
		danikk_framework::Array<LodGenerationJob, lod_count> generation_jobs; ///< Background tasks generating requested LOD volumes.
		danikk_framework::DynamicArray<LodCacheEntry> lod_cache_entries; ///< Bounded CPU cache for inactive LOD windows.
		std::unordered_map<LodCacheKey, size_t, LodCacheKeyHash> lod_cache_index; ///< Maps window keys to cache-entry indices.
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
		void cacheInactiveWindows(PlanetId planet_id, uint64 terrain_revision, int base_lod,
			const glm::dvec3& camera_position);
		void storeLodCacheWindow(const LodCacheKey& key, uint64 terrain_revision, bool has_positive_density,
			danikk_framework::DynamicArray<float>& density, danikk_framework::DynamicArray<uint8>& materials,
			danikk_framework::DynamicArray<glm::vec4>& gradient);
		bool restoreLodCacheWindow(const LodCacheKey& key, uint64 terrain_revision, bool& has_positive_density,
			danikk_framework::DynamicArray<float>& density, danikk_framework::DynamicArray<uint8>& materials,
			danikk_framework::DynamicArray<glm::vec4>& gradient);
		void removeLodCacheEntry(size_t index);
		static int targetBaseLod(double height, int maximum_lod);
		static size_t sampleIndex(uint32 x, uint32 y, uint32 z);
		static glm::dvec3 lodOrigin(int level, const glm::dvec3& camera_position, double block_sample_count);
		static LodCacheKey makeLodCacheKey(PlanetId planet_id, int level, const glm::dvec3& origin);
		static void generateLod(void* argument);

	public:
		void shutdown();
		void tick();
	};

	PlanetRenderSystem& getPlanetRenderSystem();
}

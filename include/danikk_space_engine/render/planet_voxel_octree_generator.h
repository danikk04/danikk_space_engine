#pragma once

#include <atomic>
#include <chrono>
#include <condition_variable>
#include <memory>
#include <mutex>
#include <thread>

#include <danikk_space_engine/render/planet_voxel_octree.h>

namespace danikk_space_engine
{
	struct PlanetData;
	struct PlanetTerrainEdits;

	/// @brief Expands a surface-voxel frontier outward from the camera ray hit.
	class PlanetVoxelOctreeGenerator
	{
		static constexpr double voxel_size = 0.5;
		static constexpr double render_window_size = voxel_size * planet_voxel_octree_window_voxels_per_axis;
		static constexpr double generation_window_size = render_window_size * 2.0;
		static constexpr double generation_window_half_size = generation_window_size * 0.5;
		static constexpr double chunk_world_size = voxel_size * planet_voxel_octree_chunk_voxels_per_axis;
		static constexpr double terrain_edit_invalidation_radius = 16.0;
		static constexpr uint32 target_refresh_tick_period = 10;
		static constexpr float target_raycast_max_distance = static_cast<float>(generation_window_size);
		static constexpr uint8 voxel_state_unknown = 0;
		static constexpr uint8 voxel_state_invalid = 1;
		static constexpr uint8 voxel_state_surface = 2;
		static constexpr size_t chunk_voxel_count = static_cast<size_t>(planet_voxel_octree_chunk_voxels_per_axis)
			* planet_voxel_octree_chunk_voxels_per_axis * planet_voxel_octree_chunk_voxels_per_axis;
		static constexpr size_t chunk_lookup_capacity = planet_voxel_octree_max_cached_chunk_count * 2;
		static constexpr size_t chunk_lookup_mask = chunk_lookup_capacity - 1;
		static constexpr size_t frontier_root_lookup_capacity = chunk_lookup_capacity;
		static constexpr size_t frontier_root_lookup_mask = frontier_root_lookup_capacity - 1;
		static constexpr size_t invalid_chunk_cache_index = static_cast<size_t>(-1);
		static constexpr uint32 frontier_root_chunk_span =
			1u << (planet_voxel_octree_chunk_tree_levels * 2);
		static constexpr uint32 frontier_child_path_bit_count = planet_voxel_octree_chunk_tree_levels * 6;
		static constexpr uint32 frontier_local_voxel_bit_count = 6;
		static_assert((chunk_lookup_capacity & chunk_lookup_mask) == 0);
		static_assert((frontier_root_lookup_capacity & frontier_root_lookup_mask) == 0);
		static_assert(frontier_child_path_bit_count + frontier_local_voxel_bit_count <= 32);

		struct GenerationJob
		{
			const PlanetData* planet = nullptr;
			std::shared_ptr<PlanetTerrainEdits> terrain_edits;
			glm::ivec3 voxel_coordinate = glm::ivec3(0);
			uint64 terrain_revision = 0;
			uint64 wave_id = 0;
			uint8 density_sample_states[15]{};
			bool result_is_surface = false;
			uint8 result_material_id = 0;
		};

		struct ChunkLookupEntry
		{
			PlanetId planet_id = 0;
			glm::ivec3 chunk_coordinate = glm::ivec3(0);
			size_t cache_index = invalid_chunk_cache_index;
		};

		struct FrontierRootLookupEntry
		{
			PlanetId planet_id = 0;
			glm::ivec3 root_coordinate = glm::ivec3(0);
			size_t root_index = invalid_chunk_cache_index;
		};

		std::mutex worker_mutex;
		std::condition_variable worker_condition;
		std::thread worker_thread;
		bool worker_stop_requested = false;
		bool worker_is_generating = false;
		PlanetId worker_planet_id = 0;
		glm::ivec3 worker_voxel_coordinate = glm::ivec3(0);
		danikk_framework::DynamicArray<std::shared_ptr<PlanetVoxelOctreeChunkData>> chunk_cache;
		danikk_framework::DynamicArray<ChunkLookupEntry> chunk_lookup;
		danikk_framework::DynamicArray<uint64> frontier_paths;
		danikk_framework::DynamicArray<uint64> frontier_voxel_masks;
		danikk_framework::DynamicArray<uint64> frontier_seed_masks;
		danikk_framework::DynamicArray<FrontierRootLookupEntry> frontier_root_lookup;
		std::shared_ptr<PlanetTerrainEdits> crawl_terrain_edits;
		std::atomic<std::shared_ptr<const PlanetVoxelOctreeSnapshot>> published_snapshot;
		std::atomic<PlanetId> selected_planet_id = 0;
		PlanetId target_planet_id = 0;
		glm::ivec3 target_voxel_coordinate = glm::ivec3(0);
		PlanetId crawl_planet_id = 0;
		glm::ivec3 crawl_seed_coordinate = glm::ivec3(0);
		glm::dvec3 generation_center = glm::dvec3(0.0);
		PlanetId render_planet_id = 0;
		glm::dvec3 render_window_origin = glm::dvec3(0.0);
		uint64 target_terrain_revision = 0;
		uint64 crawl_terrain_revision = 0;
		uint64 crawl_wave_id = 0;
		uint32 next_atlas_slot = 0;
		size_t frontier_read_index = 0;
		uint32 ticks_until_target_refresh = 0;
		bool has_target_voxel = false;
		bool has_crawl_seed = false;
		bool has_render_window = false;
		bool render_snapshot_dirty = false;
		bool branch_index_atlas_dirty = true;
		uint64 next_snapshot_revision = 1;
		uint64 branch_index_atlas_revision = 0;
		std::chrono::steady_clock::time_point last_snapshot_publish_time{};
		bool has_published_snapshot = false;

		friend PlanetVoxelOctreeGenerator& getPlanetVoxelOctreeGenerator();
		PlanetVoxelOctreeGenerator();
		~PlanetVoxelOctreeGenerator();
		PlanetVoxelOctreeGenerator(const PlanetVoxelOctreeGenerator&) = delete;
		PlanetVoxelOctreeGenerator& operator=(const PlanetVoxelOctreeGenerator&) = delete;

		static void generate(void* argument);
		void generationWorkerLoop();
		static size_t chunkVoxelIndex(uint32 x, uint32 y, uint32 z);
		static glm::ivec3 voxelChunkCoordinate(const glm::ivec3& voxel_coordinate);
		static glm::ivec3 voxelChunkOrigin(const glm::ivec3& voxel_coordinate);
		static size_t localVoxelIndex(const glm::ivec3& voxel_coordinate);
		static uint32 hashChunkKey(PlanetId planet_id, const glm::ivec3& chunk_coordinate);
		static uint32 hashFrontierRootKey(PlanetId planet_id, const glm::ivec3& root_coordinate);
		size_t findCachedChunk(PlanetId planet_id, const glm::ivec3& chunk_coordinate) const;
		void insertCachedChunk(PlanetId planet_id, const glm::ivec3& chunk_coordinate, size_t cache_index);
		size_t getOrCreateCachedChunk(PlanetId planet_id, const glm::ivec3& voxel_coordinate);
		size_t getOrCreateFrontierRoot(PlanetId planet_id, const glm::ivec3& chunk_coordinate);
		uint64 encodeFrontierVoxelPath(PlanetId planet_id, const glm::ivec3& voxel_coordinate);
		bool decodeFrontierVoxelPath(uint64 path, PlanetId& planet_id, glm::ivec3& voxel_coordinate) const;
		void clearFrontierVoxel(PlanetId planet_id, const glm::ivec3& voxel_coordinate);
		void makeCachedChunkMutable(size_t cache_index);
		uint8 getVoxelState(PlanetId planet_id, const glm::ivec3& voxel_coordinate) const;
		void enqueueVoxel(const glm::ivec3& voxel_coordinate, bool is_seed = false);
		void enqueueSeedVoxel(const glm::ivec3& voxel_coordinate);
		void enqueueSurfaceNeighbors(const glm::ivec3& voxel_coordinate);
		bool isWithinGenerationBoundary(const glm::ivec3& voxel_coordinate) const;
		void invalidateSurfaceCacheAroundTarget();
		void resetCrawl();
		void processGenerationCandidate(std::unique_lock<std::mutex>& lock);
		void publishSnapshotIfDue();
		std::shared_ptr<PlanetVoxelOctreeSnapshot> createRenderSnapshot(PlanetId planet_id,
			const glm::dvec3& window_origin);
		static std::shared_ptr<PlanetTerrainEdits> copyTerrainEdits(const PlanetTerrainEdits& source);
		static double sampleDensity(const GenerationJob& job, const glm::dvec3& position);
		static bool sampleDensityIsSolid(GenerationJob& job, uint32 sample_index, const glm::dvec3& position);
		static glm::ivec3 densitySampleOffset(uint32 sample_index);
		static MaterialId sampleMaterial(const GenerationJob& job, const glm::dvec3& position);
		static uint32 latticeHash3D(const glm::ivec3& cell);
		static float valueNoise3D(const glm::dvec3& point, float frequency);
		static float noiseSmoothstep(float edge0, float edge1, float value);
		static uint32 sampleColor(uint8 material_id, const glm::dvec3& position);
		void updateLookTarget();
		void updateRenderWindow();
		void updateCrawlTarget();

	public:
		void tick();
		void shutdown();
		std::shared_ptr<const PlanetVoxelOctreeSnapshot> getSnapshot() const;
		PlanetId getSelectedPlanetId() const;
	};

	PlanetVoxelOctreeGenerator& getPlanetVoxelOctreeGenerator();
}

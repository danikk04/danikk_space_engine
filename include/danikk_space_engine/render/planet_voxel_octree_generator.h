#pragma once

#include <atomic>
#include <memory>

#include <danikk_framework/thread.h>
#include <danikk_space_engine/render/planet_voxel_octree.h>

namespace danikk_space_engine
{
	struct PlanetData;
	struct PlanetTerrainEdits;

	/// @brief Generates the fixed 64-cubed voxel region selected by the camera ray.
	class PlanetVoxelOctreeGenerator
	{
		static constexpr double voxel_size = 0.5;
		static constexpr double generation_region_size = 32.0;
		static constexpr double render_window_size = voxel_size * planet_voxel_octree_window_voxels_per_axis;
		static constexpr double chunk_world_size = voxel_size * planet_voxel_octree_chunk_voxels_per_axis;
		static constexpr uint32 chunks_per_region_axis = static_cast<uint32>(generation_region_size / chunk_world_size);
		static constexpr uint32 target_refresh_tick_period = 6;
		static constexpr float target_raycast_max_distance = 1024.0f;
		static constexpr size_t chunk_voxel_count = static_cast<size_t>(planet_voxel_octree_chunk_voxels_per_axis)
			* planet_voxel_octree_chunk_voxels_per_axis * planet_voxel_octree_chunk_voxels_per_axis;

		struct GenerationJob
		{
			Task task;
			const PlanetData* planet = nullptr;
			std::shared_ptr<PlanetTerrainEdits> terrain_edits;
			glm::dvec3 chunk_origin = glm::dvec3(0.0);
			uint64 terrain_revision = 0;
			bool active = false;
			std::shared_ptr<PlanetVoxelOctreeChunkData> result;
		};

		GenerationJob job;
		danikk_framework::DynamicArray<std::shared_ptr<PlanetVoxelOctreeChunkData>> chunk_cache;
		std::atomic<std::shared_ptr<const PlanetVoxelOctreeSnapshot>> published_snapshot;
		std::atomic<PlanetId> selected_planet_id = 0;
		PlanetId target_planet_id = 0;
		glm::dvec3 target_region_origin = glm::dvec3(0.0);
		PlanetId render_planet_id = 0;
		glm::dvec3 render_window_origin = glm::dvec3(0.0);
		uint64 target_terrain_revision = 0;
		uint32 ticks_until_target_refresh = 0;
		bool has_target_region = false;
		bool has_render_window = false;
		bool render_snapshot_dirty = false;
		uint64 next_snapshot_revision = 1;

		friend PlanetVoxelOctreeGenerator& getPlanetVoxelOctreeGenerator();
		PlanetVoxelOctreeGenerator() = default;
		PlanetVoxelOctreeGenerator(const PlanetVoxelOctreeGenerator&) = delete;
		PlanetVoxelOctreeGenerator& operator=(const PlanetVoxelOctreeGenerator&) = delete;

		static void generate(void* argument);
		static size_t chunkVoxelIndex(uint32 x, uint32 y, uint32 z);
		static size_t findCachedChunk(const danikk_framework::DynamicArray<std::shared_ptr<PlanetVoxelOctreeChunkData>>& cache,
			PlanetId planet_id, const glm::dvec3& origin);
		std::shared_ptr<PlanetVoxelOctreeSnapshot> createRenderSnapshot(PlanetId planet_id,
			const glm::dvec3& window_origin);
		static std::shared_ptr<PlanetTerrainEdits> copyTerrainEdits(const PlanetTerrainEdits& source);
		static double sampleDensity(const GenerationJob& job, const glm::dvec3& position);
		static MaterialId sampleMaterial(const GenerationJob& job, const glm::dvec3& position);
		void updateLookTarget();
		void updateRenderWindow();
		void pollGeneration();

	public:
		void tick();
		void shutdown();
		std::shared_ptr<const PlanetVoxelOctreeSnapshot> getSnapshot() const;
		PlanetId getSelectedPlanetId() const;
	};

	PlanetVoxelOctreeGenerator& getPlanetVoxelOctreeGenerator();
}

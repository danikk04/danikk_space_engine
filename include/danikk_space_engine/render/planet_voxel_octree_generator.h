#pragma once

#include <atomic>
#include <memory>

#include <danikk_framework/thread.h>
#include <danikk_space_engine/render/planet_voxel_octree.h>

namespace danikk_space_engine
{
	struct PlanetData;
	struct PlanetTerrainEdits;

	/// @brief Generates one 256-cubed voxel LOD and stores surface materials in 4-cubed atlas bricks.
	class PlanetVoxelOctreeGenerator
	{
		static constexpr double voxel_size = 0.5;
		static constexpr double region_size = voxel_size * planet_voxel_octree_voxels_per_axis;
		static constexpr double rebuild_margin = region_size * 0.375;
		static constexpr size_t voxel_count = static_cast<size_t>(planet_voxel_octree_voxels_per_axis)
			* planet_voxel_octree_voxels_per_axis * planet_voxel_octree_voxels_per_axis;
		static constexpr size_t atlas_byte_count = voxel_count;

		struct GenerationJob
		{
			Task task;
			const PlanetData* planet = nullptr;
			std::shared_ptr<PlanetTerrainEdits> terrain_edits;
			glm::dvec3 origin = glm::dvec3(0.0);
			uint64 terrain_revision = 0;
			bool active = false;
			std::shared_ptr<PlanetVoxelOctreeSnapshot> result;
		};

		GenerationJob job;
		std::atomic<std::shared_ptr<const PlanetVoxelOctreeSnapshot>> published_snapshot;
		std::atomic<PlanetId> selected_planet_id = 0;
		uint64 next_snapshot_revision = 1;

		friend PlanetVoxelOctreeGenerator& getPlanetVoxelOctreeGenerator();
		PlanetVoxelOctreeGenerator() = default;
		PlanetVoxelOctreeGenerator(const PlanetVoxelOctreeGenerator&) = delete;
		PlanetVoxelOctreeGenerator& operator=(const PlanetVoxelOctreeGenerator&) = delete;

		static void generate(void* argument);
		static size_t voxelIndex(uint32 x, uint32 y, uint32 z);
		static std::shared_ptr<PlanetTerrainEdits> copyTerrainEdits(const PlanetTerrainEdits& source);
		static double sampleDensity(const GenerationJob& job, const glm::dvec3& position);
		static MaterialId sampleMaterial(const GenerationJob& job, const glm::dvec3& position);
		void pollGeneration();

	public:
		void tick();
		void shutdown();
		std::shared_ptr<const PlanetVoxelOctreeSnapshot> getSnapshot() const;
		PlanetId getSelectedPlanetId() const;
	};

	PlanetVoxelOctreeGenerator& getPlanetVoxelOctreeGenerator();
}

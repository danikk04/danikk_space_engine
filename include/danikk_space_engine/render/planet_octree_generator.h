#pragma once

#include <atomic>
#include <memory>

#include <danikk_framework/thread.h>
#include <danikk_space_engine/id.h>
#include <danikk_space_engine/render/planet_octree.h>

namespace danikk_space_engine
{
	struct PlanetData;
	struct PlanetTerrainEdits;

	/// @brief Builds nested terrain LOD shells into a dynamically growing sparse voxel octree.
	class PlanetOctreeGenerator
	{
		static constexpr bool lod_generation_enabled = false;
		static constexpr uint32 lod_count = 8;
		static constexpr double smallest_node_size = 0.5;
		static constexpr double smallest_lod_radius = 16.0;
		static constexpr uint32 cells_per_axis = 64;
		static constexpr uint32 samples_per_axis = cells_per_axis + 1;
		static constexpr uint32 surface_flag = 1u;
		static constexpr uint32 invalid_node = UINT32_MAX;
		static constexpr size_t maximum_node_count = (128ull * 1024ull * 1024ull) / sizeof(PlanetOctreeNode);

		struct GenerationJob
		{
			Task task;
			const PlanetData* planet = nullptr;
		std::shared_ptr<PlanetTerrainEdits> terrain_edits;
			glm::dvec3 camera_position = glm::dvec3(0.0);
			uint64 terrain_revision = 0;
			bool active = false;
			std::shared_ptr<PlanetOctreeSnapshot> result;
		};

		GenerationJob job;
		std::atomic<std::shared_ptr<const PlanetOctreeSnapshot>> published_snapshot;
		std::atomic<PlanetId> selected_planet_id = 0;
		glm::dvec3 last_generation_position = glm::dvec3(0.0);
		uint64 next_snapshot_revision = 1;

		friend PlanetOctreeGenerator& getPlanetOctreeGenerator();
		PlanetOctreeGenerator() = default;
		PlanetOctreeGenerator(const PlanetOctreeGenerator&) = delete;
		PlanetOctreeGenerator& operator=(const PlanetOctreeGenerator&) = delete;

		static void generate(void* argument);
		static size_t sampleIndex(uint32 x, uint32 y, uint32 z);
		static uint32 appendNode(PlanetOctreeSnapshot& snapshot, const PlanetOctreeNode& node);
		static std::shared_ptr<PlanetTerrainEdits> copyTerrainEdits(const PlanetTerrainEdits& source);
		static double sampleDensity(const GenerationJob& job, const glm::dvec3& position, double sample_step);
		static MaterialId sampleMaterial(const GenerationJob& job, const glm::dvec3& position);
		static void expandRootToContain(PlanetOctreeSnapshot& snapshot, const glm::vec3& minimum,
			const glm::vec3& maximum);
		static void insertSurface(PlanetOctreeSnapshot& snapshot, const glm::vec3& center,
			float half_extent, const glm::vec3& normal, uint32 material_id, uint32 lod_level);
		void pollGeneration();

	public:
		void tick();
		void shutdown();
		std::shared_ptr<const PlanetOctreeSnapshot> getSnapshot() const;
		PlanetId getSelectedPlanetId() const;
		static double nodeSize(uint32 lod_level);
		static double lodRadius(uint32 lod_level);
	};

	PlanetOctreeGenerator& getPlanetOctreeGenerator();
}

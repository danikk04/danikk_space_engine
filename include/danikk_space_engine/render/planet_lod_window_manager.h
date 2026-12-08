#pragma once

#include <atomic>
#include <memory>

#include <danikk_framework/array.h>
#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/render/planet_lod_generator.h>

namespace danikk_space_engine
{
	class PlanetData;

	/// @brief Streams LOD surface pages and combines them into one shared-origin BVH.
	class PlanetLodWindowManager
	{
	public:
		static constexpr uint32 lod_count = 8;
		static constexpr double base_voxel_step = 0.5;
		static constexpr uint32 cells_per_block = 16;
		static constexpr uint32 blocks_per_axis = 4;
		static constexpr uint32 cells_per_lod = cells_per_block * blocks_per_axis;
		static constexpr uint32 samples_per_lod = cells_per_lod + 1;
		static constexpr double base_window_radius = 0.5 * cells_per_lod * base_voxel_step;

		struct BvhSnapshot
		{
			danikk_framework::DynamicArray<PlanetBvhNode> nodes;
			glm::dvec3 anchor;
			PlanetId planet_id;
			int32 root_index;
			int32 base_lod;
			glm::vec4 window_coverage[lod_count]{}; ///< Window centre and inner half extent in BVH coordinates. Zero extent marks a pending window.
			uint64 revision;
		};

		struct Window
		{
			glm::dvec3 origin = glm::dvec3(0.0); ///< Planet-local origin of sample coordinate (0, 0, 0).
			int lod_level = -1; ///< Absolute terrain LOD represented by this page.
			PlanetId planet_id = 0; ///< Planet identity that produced this page.
			uint64 terrain_revision = 0; ///< Terrain revision sampled into the BVH.
			uint64 required_revision = 0; ///< Most recent revision needed by this window.
			bool ready = false; ///< True after a generated BVH page has been installed.
			danikk_framework::DynamicArray<PlanetBvhSurface> surfaces; ///< Page-local finite plane patches.
		};

	private:
		danikk_framework::Array<Window, lod_count> windows;
		PlanetLodGenerator lod_generator;
		std::atomic<std::shared_ptr<const BvhSnapshot>> published_bvh; ///< Complete tree currently available to the render thread.
		glm::dvec3 bvh_anchor = glm::dvec3(0.0); ///< Stable planet-local origin for the unified BVH coordinates.
		PlanetId bvh_planet_id = 0; ///< Planet whose surfaces currently populate the unified tree.
		int bvh_base_lod = -1; ///< Base LOD represented by the unified tree.
		uint64 bvh_revision = 0; ///< Changes whenever the unified BVH buffer contents change.
		bool bvh_dirty = true; ///< Set when a window or the shared coordinate origin changes.

		friend PlanetLodWindowManager& getPlanetLodWindowManager();
		PlanetLodWindowManager();
		void installResult(PlanetLodGenerator::Result& result, uint32 destination_index);
		void rebuildUnifiedBvh(PlanetId active_planet_id, int active_base_lod,
			const glm::dvec3& camera_position);

	public:
		void shutdown();
		void terrainEdited(PlanetId planet_id, uint64 revision, const glm::dvec3& center, double radius);
		void invalidateInactiveWindows(PlanetId planet_id, int base_lod, const glm::dvec3& camera_position);
		void pollGenerationJobs(PlanetId active_planet_id, int active_base_lod,
			const glm::dvec3& active_camera_position);
		void ensureGenerationJobs(const PlanetData& planet, int base_lod, const glm::dvec3& camera_position);
		std::shared_ptr<const BvhSnapshot> getBvhSnapshot() const;
		static size_t sampleIndex(uint32 x, uint32 y, uint32 z);
		static double voxelStep(int level);
		static int maximumLod(double planet_outer_radius);
		static glm::dvec3 lodOrigin(int level, const glm::dvec3& camera_position);
	};

	PlanetLodWindowManager& getPlanetLodWindowManager();
}

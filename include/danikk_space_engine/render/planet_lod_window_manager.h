#pragma once

#include <atomic>
#include <memory>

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
			danikk_framework::DynamicArray<PlanetBvhNode> nodes; ///< Compacted nodes uploaded to the GPU.
			size_t accumulated_node_count; ///< Nodes retained on the CPU, including inactive branches.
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
			uint64 terrain_revision = 0; ///< Terrain revision sampled into the BVH.
			uint64 required_revision = 0; ///< Most recent revision needed by this window.
			bool ready = false; ///< True after a generated BVH page has been installed.
			bool current = false; ///< True while this window contributes coverage around the camera.
			int32 root_index = -1; ///< Root of this window, or -1 for an empty or retired page.
		};

	private:
		danikk_framework::DynamicArray<Window> windows;
		danikk_framework::DynamicArray<PlanetBvhNode> bvh_nodes;
		PlanetLodGenerator lod_generator;
		std::atomic<std::shared_ptr<const BvhSnapshot>> published_bvh; ///< Complete tree currently available to the render thread.
		glm::dvec3 bvh_anchor = glm::dvec3(0.0); ///< Stable planet-local origin for the unified BVH coordinates.
		glm::dvec3 bvh_pack_camera_position = glm::dvec3(0.0); ///< Camera position used to order the published nodes.
		PlanetId bvh_planet_id = 0; ///< Planet whose surfaces currently populate the unified tree.
		int32 bvh_root_index = -1;
		uint64 bvh_revision = 0; ///< Changes whenever the unified BVH buffer contents change.
		bool bvh_dirty = true; ///< Set when a window or the shared coordinate origin changes.

		friend PlanetLodWindowManager& getPlanetLodWindowManager();
		PlanetLodWindowManager();
		Window* findWindow(int level, const glm::dvec3& origin);
		void retireWindow(Window& window);
		void installResult(const PlanetLodGenerator::Result& result);
		void pollGenerationJobs(PlanetId active_planet_id);
		void publishBvh(int base_lod, const glm::dvec3& window_position, const glm::dvec3& camera_position);

	public:
		void shutdown();
		void terrainEdited(PlanetId planet_id, uint64 revision, const glm::dvec3& center, double radius);
		void ensureGenerationJobs(const PlanetData& planet, int base_lod, const glm::dvec3& window_position,
			const glm::dvec3& camera_position);
		std::shared_ptr<const BvhSnapshot> getBvhSnapshot() const;
		static size_t sampleIndex(uint32 x, uint32 y, uint32 z);
		static double voxelStep(int level);
		static double maximumVisibleHalfExtent(double sea_level_radius);
		static int maximumVisibleLod(double sea_level_radius);
		static glm::dvec3 lodOrigin(int level, const glm::dvec3& camera_position);
	};

	PlanetLodWindowManager& getPlanetLodWindowManager();
}

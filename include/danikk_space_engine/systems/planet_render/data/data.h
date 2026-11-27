#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet_render/tree/tree.h>

namespace danikk_space_engine
{
	class MeshGenerationTelemetry;
	struct PlanetTerrainTreeTelemetry;
	enum class MeshDeletionReason : uint8;

	/** @brief Cached terrain rendering and streaming state for one currently relevant planet. */
	struct PlanetRenderData
	{
	private:
		/** @brief Per-node coverage decisions used by terrain streaming and cache maintenance. */
		struct TerrainNodeCoverage
		{
			/** @brief Whether this node is inside the active terrain render window. */
			bool in_render_region = false;
			/** @brief Whether this node itself is a target for mesh generation. */
			bool generation_coverage = false;
			/** @brief Whether this node must expand to reach target-generation descendants. */
			bool intersects_generation_coverage = false;
			/** @brief Whether the node or its descendants are needed by current render coverage. */
			bool needed_for_current_coverage = false;
			/** @brief Whether the octree traversal should materialize this node's children. */
			bool should_expand_node = false;
		};

		/** @brief Propagates the latest terrain revision into one cached node. */
		void synchronizeTerrainNodeRevision(PlanetTerrainNode& node,
			const glm::dvec3& node_center, double node_half_extent, const PlanetData& planet,
			bool terrain_changed);
		/** @brief Computes generation, render-retention, and child-expansion decisions for one node. */
		TerrainNodeCoverage classifyTerrainNodeCoverage(PlanetTerrainNode& node,
			const glm::dvec3& node_center, uint8 depth, double node_half_extent,
			const glm::dvec3& anchor, uint8 current_depth,
			const PlanetSettings& planet_settings, bool expand_coverage) const;
		/** @brief Adds one node's active-mesh and pending-job state to the diagnostics snapshot. */
		void recordTerrainNodeDiagnostics(const PlanetTerrainNode& node, double node_half_extent,
			uint32 now, PlanetTerrainTreeTelemetry& snapshot) const;
		/** @brief Checks whether this node's cached mesh has exceeded its retention time. */
		bool isTerrainNodeCacheExpired(const PlanetTerrainNode& node, uint32 now) const;
		/** @brief Evicts an expired mesh outside coverage and updates cache counters. */
		void evictExpiredTerrainNodeMesh(PlanetTerrainNode& node, bool needed_for_current_coverage,
			uint32 now, MeshGenerationTelemetry& telemetry, uint64& cached_mesh_count,
			uint64& active_mesh_count, uint64& evicted_mesh_count);
		/** @brief Removes an expired, unused leaf and advances traversal past the erased node. */
		bool removeUnusedTerrainLeaf(PlanetTerrainTree::Iterator& iterator,
			PlanetTerrainNodeIndex node_index, const PlanetTerrainNode& node,
			bool needed_for_current_coverage, uint32 now);

	public:
		/** @brief Canonical planet whose terrain runtime this record owns. */
		PlanetId planet_id;
		/** @brief Runtime incarnation token used to reject jobs after this cache is unloaded. */
		uint64 runtime_generation_id;
		/** @brief Terrain revision most recently synchronized into the cached octree. */
		uint64 terrain_tree_revision;
		/** @brief Adaptive terrain octree and its CPU/GPU mesh cache. */
		PlanetTerrainTree terrain_tree;
		/** @brief Edited regions awaiting propagation into the cached octree. */
		DynamicArray<PlanetTerrainDirtyRegion> pending_terrain_dirty_regions;
		/** @brief Latest camera position in the planet's local frame. */
		glm::dvec3 streaming_camera_position = glm::dvec3(0.0);
		/** @brief Minimum corner of the latest local AABB used to find relevant terrain nodes. */
		glm::dvec3 render_window_minimum = glm::dvec3(0.0);
		/** @brief Maximum corner of the latest local AABB used to find relevant terrain nodes. */
		glm::dvec3 render_window_maximum = glm::dvec3(0.0);
		/** @brief Latest camera height above the surface, negative when underground. */
		double streaming_height = 0.0;
		/** @brief Whether camera data has initialized streaming for this runtime. */
		bool terrain_streaming_active = false;

		/** @brief Creates a fresh terrain cache initialized to the planet's current terrain revision. */
		PlanetRenderData(const PlanetData& planet, const PlanetSettings& settings,
			uint64 runtime_generation_id);

		/** @brief Updates camera streaming state and expands the tree for current terrain coverage. */
		void updateTerrainStreaming(const PlanetData& planet,
			const glm::dvec3& camera_position,
			double height, const PlanetSettings& settings, MeshGenerationTelemetry& telemetry);
		/** @brief Maintains edits, coverage, mesh cache, pruning, and diagnostics in one tree pass. */
		size_t processTerrainNodes(const PlanetData& planet, const PlanetSettings& planet_settings,
			MeshGenerationTelemetry& telemetry, bool expand_coverage);
		/** @brief Keeps an inactive runtime's cache maintained without requesting new coverage. */
		void maintainTerrainCache(const PlanetData& planet, const PlanetSettings& planet_settings,
			MeshGenerationTelemetry& telemetry);
		/** @brief Returns the surface-projected camera anchor used by generation and render coverage. */
		glm::dvec3 getTerrainCoverageAnchor() const;
		/** @brief Computes the target octree depth from this runtime's camera height. */
		uint8 getCurrentTerrainDepth() const;
		/** @brief Computes the target octree depth from height using power-of-two node widths. */
		uint8 getTerrainDepth(double height) const;
		/** @brief Releases every cached GPU mesh and clears this runtime's octree. */
		void destroyTerrainTree(MeshGenerationTelemetry& telemetry, MeshDeletionReason reason);
	};
}

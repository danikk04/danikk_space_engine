#pragma once

#include <danikk_framework/dynamic_array.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet_render/terrain_tree.h>

namespace danikk_space_engine
{
	class MeshGenerationTelemetry;
	enum class MeshDeletionReason : uint8;

	/** @brief Cached terrain rendering and streaming state for one currently relevant planet. */
	struct PlanetRenderData
	{
		/** @brief Canonical planet whose terrain runtime this record owns. */
		PlanetId planet_id;
		/** @brief Runtime incarnation token used to reject jobs after this cache is unloaded. */
		uint64 runtime_generation_id;
		/** @brief Terrain revision most recently synchronized into the cached octree. */
		uint64 terrain_tree_revision;
		/** @brief Adaptive terrain octree and its CPU/GPU mesh cache. */
		PlanetTerrainTree terrain_tree;
		/** @brief Nodes needed for current generation coverage and hierarchical render coverage. */
		DynamicArray<PlanetTerrainNodeId> terrain_generation_selection;
		/** @brief Nodes selected for drawing in the current coverage stage. */
		DynamicArray<PlanetTerrainNodeId> terrain_render_selection;
		/** @brief Coverage stage shared by generation and rendering selections, from zero to four. */
		uint8 terrain_coverage_stage = 0;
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
		/** @brief Detail scale selected for the latest camera position. */
		double streaming_detail_scale = 0.0;
		/** @brief Whether camera data has initialized streaming for this runtime. */
		bool terrain_streaming_active = false;

		/** @brief Creates a fresh terrain cache initialized to the planet's current terrain revision. */
		PlanetRenderData(const PlanetData& planet, const PlanetSettings& settings,
			uint64 runtime_generation_id);

		/** @brief Updates the tree and staged selections when the camera's terrain region changes. */
		void updateTerrainStreaming(const PlanetData& planet,
			const glm::dvec3& camera_position,
			double height, const PlanetSettings& settings, MeshGenerationTelemetry& telemetry);
		/** @brief Selects generation nodes for the current stage and camera region. */
		void updateTerrainGenerationSelection(const PlanetSettings& planet_settings);
		/** @brief Traverses only relevant tree branches, creating missing children on demand. */
		void collectTerrainGenerationSelectionNode(PlanetTerrainNodeId node_id, uint8 depth,
			const PlanetSettings& planet_settings, const glm::dvec3& anchor,
			uint8 current_depth, uint8 generation_diameter);
		/** @brief Selects drawable nodes for the current stage and camera region. */
		void updateTerrainRenderSelection(const PlanetSettings& planet_settings);
		/** @brief Recursively selects a non-overlapping octree cover, refining toward the camera. */
		void collectTerrainRenderSelectionNode(PlanetTerrainNodeId node_id, uint8 depth,
			const PlanetSettings& planet_settings, const glm::dvec3& anchor,
			uint8 current_depth, uint8 coarsest_depth, uint8 render_diameter,
			uint8 center_cutout_diameter);
		/** @brief Advances coverage only after every generation target has a current mesh. */
		bool advanceTerrainCoverageStage(const PlanetSettings& planet_settings);
		/** @brief Computes the target octree depth at this runtime's camera anchor. */
		uint8 getCurrentTerrainDepth() const;
		/** @brief Computes the target octree depth for the supplied camera state. */
		uint8 getTerrainDepth(const glm::dvec3& camera_position, double height,
			double detail_scale) const;
		/** @brief Applies pending edits and enforces the adaptive tree node limit. */
		void applyTerrainChangesToTree(const PlanetData& planet, MeshGenerationTelemetry& telemetry);
		/** @brief Records terrain tree and mesh-job diagnostics for this runtime. */
		void recordDiagnostics(MeshGenerationTelemetry& telemetry, size_t target_node_count,
			size_t detail_scale_adjustments, double detail_scale) const;
		/** @brief Releases every cached GPU mesh and clears this runtime's octree. */
		void destroyTerrainTree(MeshGenerationTelemetry& telemetry, MeshDeletionReason reason);
	};
}

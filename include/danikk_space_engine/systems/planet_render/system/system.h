#pragma once

#include <danikk_framework/sparse_pool_64.h>
#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>
#include <danikk_space_engine/systems/planet_render/data/data.h>

namespace danikk_space_engine
{
	class MeshGenerationTelemetry;
	enum class MeshDeletionReason : uint8;
	struct PlanetTerrainTreeTelemetry;

	/** @brief Owns lazily allocated planet terrain render runtimes and draws their active meshes. */
	class PlanetRenderSystem
	{
		/** @brief World providing canonical planets, camera state, generation, and telemetry. */
		World& world;
		/** @brief Runtime records are created for relevant planets and retained for cache maintenance. */
		danikk_framework::SparsePool64<PlanetRenderData> planet_render_data;
		/** @brief Monotonic token preventing stale jobs from targeting a re-created runtime. */
		uint64 next_runtime_generation_id = 1;
		/** @brief A terrain node selected for mesh generation during the latest render-system tick. */
		struct TerrainMeshGenerationCandidate
		{
			/** @brief Canonical planet owning this node. */
			PlanetId planet_id = 0;
			/** @brief Node slot in the planet's terrain tree. */
			PlanetTerrainNodeIndex node_index = PlanetTerrainTree::invalid_node_index;
			/** @brief Runtime identity used to reject candidates from a replaced cache. */
			uint64 runtime_generation_id = 0;
			/** @brief Node identity used to reject candidates from a replaced tree node. */
			uint64 node_generation_id = 0;
			/** @brief Node center cached so job creation does not need a tree traversal. */
			glm::dvec3 node_center = glm::dvec3(0.0);
			/** @brief Squared distance from the camera to the nearest point on the node bounds. */
			double distance_squared = 0.0;
			/** @brief Octree depth used for generation-priority balancing. */
			uint8 depth = 0;
			/** @brief Pending jobs plus earlier same-depth candidates in this scheduling batch. */
			uint32 pending_jobs_at_depth = 0;
		};
		/** @brief The best terrain generation candidates collected across all planet trees this tick. */
		Array<TerrainMeshGenerationCandidate, 8> terrain_mesh_generation_candidates;
		/** @brief Number of valid entries in the fixed terrain candidate array. */
		uint8 terrain_mesh_generation_candidate_count = 0;
		/** @brief Per-node coverage decisions used by terrain streaming and cache maintenance. */
		struct TerrainNodeCoverage
		{
			/** @brief Whether the node intersects the active terrain render window. */
			bool in_render_region = false;
			/** @brief Whether this node is a target for terrain mesh generation. */
			bool generation_coverage = false;
			/** @brief Whether descendants intersect the active generation coverage. */
			bool intersects_generation_coverage = false;
			/** @brief Whether the node or descendants are retained for current coverage. */
			bool needed_for_current_coverage = false;
			/** @brief Whether traversal should create children for this node. */
			bool should_expand_node = false;
		};

		/** @brief Finds the active terrain runtime for a canonical planet ID. */
		PlanetRenderData* findPlanetRenderData(PlanetId planet_id);
		/** @brief Finds the active terrain runtime without allowing mutation. */
		const PlanetRenderData* findPlanetRenderData(PlanetId planet_id) const;
		/** @brief Tests whether a planet is close or large enough in the view to need terrain meshes. */
		bool isPlanetRenderRelevant(const PlanetData& planet, double& surface_height) const;
		/** @brief Creates a runtime record or returns the existing record for a planet. */
		PlanetRenderData& ensurePlanetRenderData(const PlanetData& planet);
		/** @brief Updates one planet's render data for active streaming or inactive cache maintenance. */
		void tickPlanetRender(const PlanetData& planet, PlanetRenderData& render_data,
			bool relevant);
		/** @brief Cancels mesh jobs and releases the runtime record for one planet ID. */
		void removePlanetRenderData(PlanetId planet_id, MeshDeletionReason reason);
		/** @brief Returns whether the first candidate has higher priority than the second. */
		bool isTerrainMeshGenerationCandidateHigherPriority(
			const TerrainMeshGenerationCandidate& first,
			const TerrainMeshGenerationCandidate& second) const;
		/** @brief Inserts a candidate into the bounded, priority-ordered terrain candidate array. */
		void addTerrainMeshGenerationCandidate(const TerrainMeshGenerationCandidate& candidate);
		/** @brief Removes a scheduled candidate so later requests can use the next-best entry. */
		void removeTerrainMeshGenerationCandidate(const MeshGenerationJob& job);
		/** @brief Draws the active terrain meshes with the current shader matrices. */
		void drawTerrainMeshes();
		/** @brief Checks whether every renderable child can replace its parent in the cutout. */
		bool areChildrenReadyForCutout(const PlanetData& planet, PlanetRenderData& render_data,
			const PlanetTerrainTree::Iterator& parent_iterator);
		/** @brief Tests whether a node belongs to the current mesh-generation coverage. */
		bool isTerrainNodeInGenerationCoverage(const PlanetRenderData& render_data,
			const PlanetTerrainNode& node, const glm::dvec3& node_center,
			const PlanetSettings& planet_settings) const;
		/** @brief Releases all cached terrain meshes owned by the runtime. */
		void destroyTerrainTree(PlanetRenderData& render_data, MeshGenerationTelemetry& telemetry,
			MeshDeletionReason reason);
		/** @brief Computes the surface-projected anchor for terrain coverage around the camera. */
		glm::dvec3 getTerrainCoverageAnchor(const PlanetRenderData& render_data) const;
		/** @brief Converts a camera height into the corresponding target octree depth. */
		uint8 getTerrainDepth(const PlanetRenderData& render_data, double height) const;
		/** @brief Calculates base and render/generation depth bounds for one runtime. */
		void updateTargetDepths(PlanetRenderData& render_data);
		/** @brief Invalidates cached node meshes intersecting newly edited terrain. */
		void synchronizeTerrainNodeRevision(PlanetRenderData& render_data, PlanetTerrainNode& node,
			const glm::dvec3& node_center, double node_half_extent, const PlanetData& planet,
			bool terrain_changed);
		/** @brief Determines coverage, cache retention, and subdivision for one terrain node. */
		TerrainNodeCoverage classifyTerrainNodeCoverage(PlanetRenderData& render_data,
			PlanetTerrainNode& node, const glm::dvec3& node_center, uint8 depth,
			double node_half_extent, const glm::dvec3& anchor, uint8 current_depth,
			const PlanetSettings& planet_settings, bool expand_coverage) const;
		/** @brief Adds a node's cache and pending-job state to the terrain diagnostics. */
		void recordTerrainNodeDiagnostics(const PlanetTerrainNode& node, double node_half_extent,
			uint32 now, PlanetTerrainTreeTelemetry& snapshot) const;
		/** @brief Checks whether the cached node has exceeded its retention interval. */
		bool isTerrainNodeCacheExpired(const PlanetTerrainNode& node, uint32 now) const;
		/** @brief Removes an expired mesh outside the active terrain coverage. */
		void evictExpiredTerrainNodeMesh(PlanetTerrainNode& node,
			bool needed_for_current_coverage, uint32 now, MeshGenerationTelemetry& telemetry,
			uint64& cached_mesh_count, uint64& active_mesh_count, uint64& evicted_mesh_count);
		/** @brief Erases an unused expired leaf and advances traversal beyond it. */
		bool removeUnusedTerrainLeaf(PlanetRenderData& render_data,
			PlanetTerrainTree::Iterator& iterator, PlanetTerrainNodeIndex node_index,
			const PlanetTerrainNode& node, bool needed_for_current_coverage, uint32 now);
		/** @brief Updates node coverage, mesh cache, edit revisions, and octree expansion. */
		size_t processTerrainNodes(PlanetRenderData& render_data, const PlanetData& planet,
			const PlanetSettings& planet_settings, MeshGenerationTelemetry& telemetry,
			bool expand_coverage);

	public:
		/** @brief Binds this renderer to its owning world. */
		explicit PlanetRenderSystem(World& world) : world(world)
		{
			terrain_mesh_generation_candidates.resize(8);
		}
		/** @brief Releases runtime trees and GPU meshes while the graphics context is still alive. */
		void shutdown();
		/** @brief Updates relevance, lazily creates runtimes, and streams active planet terrain. */
		void tick();
		/** @brief Removes one planet's cached render runtime before canonical planet data is deleted. */
		void destroyPlanet(PlanetId planet_id);
		/** @brief Adds an edit region to an existing runtime for precise mesh invalidation. */
		void markTerrainDirty(PlanetId planet_id, const PlanetTerrainDirtyRegion& region);
		/** @brief Finds the next missing terrain mesh for an available mesh-generation slot. */
		bool findNextMeshGenerationJob(MeshGenerationJob& job, double& distance_squared);
		/** @brief Validates a queued terrain job against planet and render-runtime generations. */
		bool isMeshGenerationJobWanted(const MeshGenerationJob& job) const;
		/** @brief Updates a runtime node's pending job identity. */
		void setMeshGenerationJobPending(const MeshGenerationJob& job, bool pending);
		/** @brief Installs a completed CPU mesh into the matching active terrain runtime. */
		void acceptGeneratedTerrainNodeMesh(const MeshGenerationJob& job);
		/** @brief Draws active planet terrain, using separate far and near depth ranges when needed. */
		void renderPlanetTerrainMeshes();
	};
}

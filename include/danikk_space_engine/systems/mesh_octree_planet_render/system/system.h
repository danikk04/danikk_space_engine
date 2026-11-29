#pragma once

#include <danikk_framework/sparse_pool_64.h>
#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/data/data.h>

namespace danikk_space_engine
{
	class WorldBody;

	/**
	 * @brief Draws planet terrain from an octree of cached meshes.
	 *
	 * The tick selects nodes for mesh generation from the camera's terrain coverage.
	 * Accepted meshes are cached per node. Rendering selects the active LOD coverage
	 * and draws the matching Transvoxel transitions when that generator is in use.
	 */
	class MeshOctreePlanetRenderSystem
	{
		/** @brief World providing canonical planets, camera state, and mesh generation. */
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
		/** @brief Relation of a terrain node to the generation and render AABBs at its depth. */
		enum class TerrainRenderArea : uint8
		{
			outside_generation_aabb,
			generation_only,
			between_aabbs,
			inside_inner_aabb
		};
		/** @brief The best terrain generation candidates collected across all planet trees this tick. */
		Array<TerrainMeshGenerationCandidate, 8> terrain_mesh_generation_candidates;
		/** @brief Number of valid entries in the fixed terrain candidate array. */
		uint8 terrain_mesh_generation_candidate_count = 0;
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
		void removePlanetRenderData(PlanetId planet_id);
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
		/** @brief Classifies a node against the generation AABB and both render AABBs. */
		TerrainRenderArea checkNodeArea(const PlanetRenderData& render_data,
			const glm::dvec3& node_center, uint32 depth) const;
		/** @brief Dispatches one node to the recursive handler for its render-area classification. */
		void drawTerrainNode(PlanetRenderData& render_data, const PlanetData& planet,
			const WorldBody& body, PlanetTerrainTree::Iterator iterator,
			uint32 (&drawn_meshes_by_depth)[256], uint32& expanded_target_nodes,
			uint32& target_nodes_by_base_depth, uint32& target_nodes_with_current_mesh,
			uint32& target_nodes_with_gpu_mesh, uint32& target_nodes_with_material_ranges,
			uint32 (&visited_nodes_by_depth)[256]);
		/** @brief Skips a node outside the outer terrain render AABB. */
		void drawTerrainNodeOutsideArea(PlanetTerrainTree::Iterator iterator);
		/** @brief Renders the mesh assigned to the node's LOD shell, falling back to descendants if absent. */
		void drawTerrainNodeBetweenAreas(PlanetRenderData& render_data, const PlanetData& planet,
			const WorldBody& body, PlanetTerrainTree::Iterator iterator,
			uint32 (&drawn_meshes_by_depth)[256], uint32& expanded_target_nodes,
			uint32& target_nodes_by_base_depth, uint32& target_nodes_with_current_mesh,
			uint32& target_nodes_with_gpu_mesh, uint32& target_nodes_with_material_ranges,
			uint32 (&visited_nodes_by_depth)[256]);
		/** @brief Suppresses this node inside the finer cutout and recursively processes its children. */
		void drawTerrainNodeInsideArea(PlanetRenderData& render_data, const PlanetData& planet,
			const WorldBody& body, PlanetTerrainTree::Iterator iterator,
			uint32 (&drawn_meshes_by_depth)[256], uint32& expanded_target_nodes,
			uint32& target_nodes_by_base_depth, uint32& target_nodes_with_current_mesh,
			uint32& target_nodes_with_gpu_mesh, uint32& target_nodes_with_material_ranges,
			uint32 (&visited_nodes_by_depth)[256]);
		/** @brief Draws a node mesh and updates its last-used timestamp and depth counter. */
		void drawTerrainNodeMesh(const WorldBody& body, PlanetTerrainNode& node, uint32 depth,
			uint32 (&drawn_meshes_by_depth)[256], uint8 transition_faces = 0, float node_width = 0.0f);
		/** @brief Selects ready terrain nodes and keeps a parent when its replacement is incomplete. */
		bool collectTransvoxelCoverage(const PlanetRenderData& render_data, PlanetTerrainTree::Iterator iterator, DynamicArray<PlanetTerrainNodeIndex>& selected) const;
		/** @brief Draws the selected cover and enables transitions where its neighbors are finer. */
		void drawTransvoxelTerrain(PlanetRenderData& render_data, const WorldBody& body, uint32 (&drawn_meshes_by_depth)[256]);
		void destroyTerrainNodeMeshes(PlanetTerrainNode& node);
		/** @brief Recursively dispatches the allocated children of one octree node. */
		void drawTerrainNodeChildren(PlanetRenderData& render_data, const PlanetData& planet,
			const WorldBody& body, PlanetTerrainTree::Iterator iterator,
			uint32 (&drawn_meshes_by_depth)[256], uint32& expanded_target_nodes,
			uint32& target_nodes_by_base_depth, uint32& target_nodes_with_current_mesh,
			uint32& target_nodes_with_gpu_mesh, uint32& target_nodes_with_material_ranges,
			uint32 (&visited_nodes_by_depth)[256]);
		/** @brief Releases all cached terrain meshes owned by the runtime. */
		void destroyTerrainTree(PlanetRenderData& render_data);
		/** @brief Converts a camera height into the corresponding target octree depth. */
		uint8 getTerrainDepth(const PlanetRenderData& render_data, double height) const;
		/** @brief Calculates base and render/generation depth bounds for one runtime. */
		void updateTargetDepths(PlanetRenderData& render_data);
		/** @brief Invalidates cached node meshes intersecting newly edited terrain. */
		void synchronizeTerrainNodeRevision(PlanetRenderData& render_data, PlanetTerrainNode& node,
			const glm::dvec3& node_center, double node_half_extent, const PlanetData& planet,
			bool terrain_changed);
		/** @brief Checks whether the cached node has exceeded its retention interval. */
		bool isTerrainNodeCacheExpired(const PlanetTerrainNode& node, uint32 now) const;
		/** @brief Removes an expired mesh outside the active terrain coverage. */
		void evictExpiredTerrainNodeMesh(PlanetTerrainNode& node,
			bool needed_for_current_coverage, uint32 now);
		/** @brief Erases an unused expired leaf and advances traversal beyond it. */
		bool removeUnusedTerrainLeaf(PlanetRenderData& render_data,
			PlanetTerrainTree::Iterator& iterator, PlanetTerrainNodeIndex node_index,
			const PlanetTerrainNode& node, bool needed_for_current_coverage, uint32 now);
		/** @brief Recursively sweeps cached meshes in a branch outside the active detail AABB. */
		void cacheCheck(PlanetRenderData& render_data, const PlanetData& planet,
			const PlanetSettings& planet_settings, PlanetTerrainTree::Iterator iterator);
		/** @brief Dispatches terrain-tree tick work by the node's AABB render-area relation. */
		void processTerrainNode(PlanetRenderData& render_data, const PlanetData& planet,
			const PlanetSettings& planet_settings, PlanetTerrainTree::Iterator iterator,
			bool terrain_changed, bool cache_sweep_due,
			uint32 now, int32 minimum_generation_depth, int32 maximum_generation_depth,
			uint8 maximum_detail_depth, size_t generation_depth_count,
			TerrainMeshGenerationCandidate* level_candidates, uint8* level_candidate_counts,
			uint32* level_pending_job_counts, uint32* aabb_target_counts_by_depth,
			size_t& target_node_count, uint64& child_expansion_failures);
		/** @brief Delegates an outside-AABB subtree to the recursive cache sweep. */
		void processTerrainNodeOutsideArea(PlanetRenderData& render_data, const PlanetData& planet,
			const PlanetSettings& planet_settings, PlanetTerrainTree::Iterator iterator,
			bool cache_sweep_due);
		/** @brief Processes one LOD-shell node for cache state and mesh generation. */
		void processTerrainNodeBetweenAreas(PlanetRenderData& render_data, const PlanetData& planet,
			const PlanetSettings& planet_settings, PlanetTerrainTree::Iterator iterator,
			bool terrain_changed, bool cache_sweep_due, uint32 now,
			int32 minimum_generation_depth, int32 maximum_generation_depth,
			uint8 maximum_detail_depth, size_t generation_depth_count,
			TerrainMeshGenerationCandidate* level_candidates, uint8* level_candidate_counts,
			uint32* level_pending_job_counts, uint32* aabb_target_counts_by_depth,
			size_t& target_node_count, uint64& child_expansion_failures);
		/** @brief Processes an inner-cutout node and recursively ticks its children. */
		void processTerrainNodeInsideArea(PlanetRenderData& render_data, const PlanetData& planet,
			const PlanetSettings& planet_settings, PlanetTerrainTree::Iterator iterator,
			bool terrain_changed, bool cache_sweep_due,
			uint32 now, int32 minimum_generation_depth, int32 maximum_generation_depth,
			uint8 maximum_detail_depth, size_t generation_depth_count,
			TerrainMeshGenerationCandidate* level_candidates, uint8* level_candidate_counts,
			uint32* level_pending_job_counts, uint32* aabb_target_counts_by_depth,
			size_t& target_node_count, uint64& child_expansion_failures);
		/** @brief Updates one node's revisions, cache accounting, and generation candidate state. */
		bool processTerrainNodeCoverage(PlanetRenderData& render_data, const PlanetData& planet,
			const PlanetSettings& planet_settings, PlanetTerrainTree::Iterator& iterator,
			TerrainRenderArea render_area,
			bool terrain_changed, uint32 now, int32 minimum_generation_depth,
			int32 maximum_generation_depth, size_t generation_depth_count,
			TerrainMeshGenerationCandidate* level_candidates, uint8* level_candidate_counts,
			uint32* level_pending_job_counts, size_t& target_node_count);
		/** @brief Updates node coverage, mesh cache, edit revisions, and octree expansion. */
		size_t processTerrainNodes(PlanetRenderData& render_data, const PlanetData& planet,
			const PlanetSettings& planet_settings, bool expand_coverage);

	public:
		/** @brief Reads the base terrain LOD depth for a planet with active streaming. */
		bool getTargetTerrainDepth(PlanetId planet_id, uint8& depth) const;
		/** @brief Binds this renderer to its owning world. */
		explicit MeshOctreePlanetRenderSystem(World& world) : world(world)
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

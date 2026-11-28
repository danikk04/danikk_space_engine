#pragma once

#include <danikk_framework/sparse_pool_64.h>
#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>
#include <danikk_space_engine/systems/planet_render/data/data.h>

namespace danikk_space_engine
{
	enum class MeshDeletionReason : uint8;

	/** @brief Owns lazily allocated planet terrain render runtimes and draws their active meshes. */
	class PlanetRenderSystem
	{
		/** @brief World providing canonical planets, camera state, generation, and telemetry. */
		World& world;
		/** @brief Runtime records are created for relevant planets and retained for cache maintenance. */
		danikk_framework::SparsePool64<PlanetRenderData> planet_render_data;
		/** @brief Monotonic token preventing stale jobs from targeting a re-created runtime. */
		uint64 next_runtime_generation_id = 1;

		/** @brief Finds the active terrain runtime for a canonical planet ID. */
		PlanetRenderData* findPlanetRenderData(PlanetId planet_id);
		/** @brief Finds the active terrain runtime without allowing mutation. */
		const PlanetRenderData* findPlanetRenderData(PlanetId planet_id) const;
		/** @brief Tests whether a planet is close or large enough in the view to need terrain meshes. */
		bool isPlanetRenderRelevant(const PlanetData& planet, double& surface_height) const;
		/** @brief Creates a runtime record or returns the existing record for a planet. */
		PlanetRenderData& ensurePlanetRenderData(const PlanetData& planet);
		/** @brief Processes one canonical planet and routes it to active streaming or cache maintenance. */
		void tickPlanet(const PlanetData& planet);
		/** @brief Updates one planet's render data for active streaming or inactive cache maintenance. */
		void tickPlanetRender(const PlanetData& planet, PlanetRenderData& render_data,
			bool relevant, double surface_height);
		/** @brief Cancels mesh jobs and releases the runtime record for one planet ID. */
		void removePlanetRenderData(PlanetId planet_id, MeshDeletionReason reason);
		/** @brief Selects from the least-busy LOD by walking relevant octree branches directly. */
		bool findNextMeshGenerationJobInTree(const PlanetData& planet,
			PlanetRenderData& render_data, MeshGenerationJob& job, double& distance_squared);
		/** @brief Draws the active terrain meshes with the current shader matrices. */
		void drawTerrainMeshes();
		/** @brief Checks whether every renderable child can replace its parent in the cutout. */
		bool areChildrenReadyForCutout(const PlanetData& planet, PlanetRenderData& render_data,
			const PlanetTerrainTree::Iterator& parent_iterator);

	public:
		/** @brief Binds this renderer to its owning world. */
		explicit PlanetRenderSystem(World& world) : world(world) {}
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

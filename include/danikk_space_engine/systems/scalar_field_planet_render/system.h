#pragma once

#include <danikk_space_engine/render/mesh.h>
#include <danikk_space_engine/render/shader.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/systems/planet/edit.h>
#include <danikk_framework/thread.h>

namespace danikk_space_engine
{
	class PlanetSystem;
	struct PlanetData;

	/** @brief Streams local scalar-field windows and raycasts them into the terrain framebuffer. */
	class ScalarFieldPlanetRenderSystem
	{
	public:
		ScalarFieldPlanetRenderSystem() = default;
		/** Loads shaders and allocates the 3D atlases and fullscreen triangle. */
		void init();
		/** Selects the nearest planet and stages samples before replacing the visible LOD set. */
		void tick();
		/** Raycasts the active LOD windows, resolves terrain depth, composites the result, and draws water. */
		void render();
		/** Waits for worker jobs and releases GPU and CPU resources owned by this system. */
		void shutdown();
		/** Queues an edit region so affected local samples can be refreshed. */
		void markTerrainDirty(PlanetId planet_id, const PlanetTerrainDirtyRegion& region);
		/** Invalidates this planet's resident windows and waits for jobs that reference it. */
		void forgetPlanet(PlanetId planet_id);
		/** Waits for active generation jobs that hold a pointer to this planet's data. */
		void waitForPlanetGeneration(PlanetId planet_id);

	private:
		/** Maximum number of LOD windows addressable in each 3D atlas. */
		static constexpr int maximum_lod_count = 2;
		/** Total LOD slots, including the fixed planet grid. */
		static constexpr int active_lod_count = 2;
		/** Atlas slot for the grid centered on the planet. Local slots are ordered before it. */
		static constexpr int planet_lod_slot = active_lod_count - 1;

		/** CPU-side samples and coverage state for one resident LOD window. */
		struct LodWindow
		{
			/** Integer coordinates of the central block in the current terrain basis. */
			glm::dvec3 center_block = glm::dvec3(0.0);
			/** Encoded terrain density samples copied to the terrain density atlas. */
			DynamicArray<uint16> density;
			/** Encoded ocean floor depths ready for upload to the water atlas. */
			DynamicArray<uint16> ocean_floor_depth;
			/** Material IDs corresponding to density samples, copied to the material atlas. */
			DynamicArray<uint8> materials;
			/** Packed density gradients corresponding to samples, copied to the gradient atlas. */
			DynamicArray<uint16> gradient;
			/** Whether the resident window contains a complete set of blocks. */
			bool ready = false;
			/** True after CPU samples are published and until render() uploads them to GPU atlases. */
			bool gpu_upload_pending = false;
		};

		static constexpr int detail_batch_size = 24;
		struct DetailBlock
		{
			/** Integer position in the planet-local block grid. */
			glm::dvec3 coordinate = glm::dvec3(0.0);
			/** Packed classification and water flag for the sampled block. */
			uint32 entry = 0;
		};

		/** Worker input and staged output for one asynchronous LOD generation job. */
		struct LodGenerationJob
		{
			/** Handle used by tick() to detect completion and wait before reading the output. */
			danikk_framework::Task task;
			/** True while the worker may access the job's buffers and planet pointer. */
			bool is_active = false;
			/** Planet identity guards against publishing output for a planet that is no longer selected. */
			PlanetId planet_id = 0;
			/** Destination slot shared by the CPU window array and GPU texture atlases. */
			int lod_index = -1;
			/** Absolute LOD level used to derive the sampling step. */
			int lod_level = 0;
			/** Integer coordinates of the central block being generated. */
			glm::dvec3 target_center_block = glm::dvec3(0.0);
			/** Mask of blocks that cannot be reused from the resident window. */
			uint32 blocks_to_generate = 0;
			/** Orientation of the cubic sample window. */
			glm::dmat3 terrain_basis = glm::dmat3(1.0);
			/** Distance in meters between neighboring scalar-field samples. */
			double step = 1.0;
			/** Terrain revision captured when scheduled; used to detect stale job inputs. */
			uint64 terrain_revision = 0;
			/** Live planet data read by the worker; edits can race with generation (see warning in generation.cpp). */
			const PlanetData* planet = nullptr;
			/** Detail blocks awaiting generation or upload, ordered like the output buffers. */
			Array<DetailBlock, detail_batch_size> detail_blocks;
			/** Worker output: encoded terrain scalar-field values. */
			DynamicArray<uint16> density;
			/** Worker output: signed depth of the original terrain surface below sea level. */
			DynamicArray<uint16> ocean_floor_depth;
			/** Worker output: material IDs for surface samples. */
			DynamicArray<uint8> materials;
			/** Worker output: packed density gradients used by the raycast shader for surface normals. */
			DynamicArray<uint16> gradient;
		};

		/** Raycasts the active local terrain/material/gradient atlases into hit color and ray distance. */
		Shader surface_raycast_shader;
		/** Converts local hit color and ray distance into full-resolution scene color and depth. */
		Shader terrain_hit_resolve_shader;
		/** Composites the fluid volume over the scene without writing depth. */
		Shader water_composite_shader;
		/** Upscales terrain color and depth into the main framebuffer. */
		Shader terrain_upscale_shader;
		/** Fullscreen triangle shared by the terrain, resolve, and composite passes. */
		Mesh fullscreen_mesh;
		/** 3D atlas containing normalized terrain density for each LOD slot. */
		uint32 local_density_texture = 0;
		/** 3D atlas containing ocean floor depth divided by the sample step for each LOD slot. */
		uint32 ocean_floor_depth_texture = 0;
		/** 3D atlas containing terrain and fluid material IDs for local samples. */
		uint32 local_material_texture = 0;
		/** 3D atlas containing precomputed density gradients used for lighting normals. */
		uint32 local_gradient_texture = 0;
		/** GPU table mapping local block coordinates to statuses and atlas slots. */
		uint32 detail_table_texture = 0;
		/** CPU copy of the ring table, used for generation and slot allocation. */
		DynamicArray<uint32> detail_entries;
		/** Half-resolution raycast output: shaded color and linear hit distance in alpha. */
		uint32 terrain_hit_color_texture = 0;
		/** First water interval along the ray. A negative entry marks a submerged near plane. */
		uint32 water_hit_texture = 0;
		/** Resolved terrain color sampled by the composite pass. */
		uint32 terrain_resolved_color_texture = 0;
		/** Framebuffer receiving the local scalar-field raycast output. */
		uint32 local_terrain_framebuffer = 0;
		/** Framebuffer holding resolved color and terrain depth for composition and water occlusion. */
		uint32 resolved_terrain_framebuffer = 0;
		/** Resolved scene depth, sampled to stop the water ray at the nearest opaque object. */
		uint32 terrain_depth_texture = 0;
		/** Current dimensions of the half-resolution terrain framebuffers; zero means unallocated. */
		glm::ivec2 terrain_framebuffer_size = glm::ivec2(0);
		/** Planet whose windows are currently resident in the local atlases; zero means none. */
		PlanetId sampled_planet_id = 0;
		/** Stable orientation shared by the grids that follow the camera. */
		glm::dmat3 terrain_basis = glm::dmat3(1.0);
		/** CPU-side resident window metadata, indexed identically to the 3D atlas slots. */
		Array<LodWindow, maximum_lod_count> lod_windows{LodWindow{}, maximum_lod_count};
		/** Bounded set of concurrent workers, with each slot generating the matching LOD window. */
		Array<LodGenerationJob, active_lod_count> lod_generation_jobs{LodGenerationJob{}, active_lod_count};
		/** Terrain revision represented by the last fully current set of resident windows. */
		uint64 sampled_terrain_revision = 0;
		/** Terrain edit regions awaiting refresh of overlapping sample windows. */
		DynamicArray<PlanetTerrainDirtyRegion> pending_dirty_regions;

		/** Invalidates all resident window metadata and drops pending edit regions. */
		void resetWindow();
		/** Recreates half-resolution color/depth targets when the viewport size changes. */
		void resizeTerrainFramebuffer(const glm::ivec2& size);
		/** Deletes framebuffer attachments and resets their handles and dimensions. */
		void releaseTerrainFramebuffer();
		/** Collects completed samples for the pending set without replacing the visible LOD set. */
		void pollLodGenerationJobs(const PlanetData& planet);
		/** Publishes a completed job to CPU-side resident data and defers atlas upload to render(). */
		void publishLodSamples(int index);
		/** Uploads resident LOD windows whose CPU samples have not reached the GPU atlases yet. */
		void uploadPendingLodSamples();
		/** Starts generation for one LOD slot unless its worker is already active. */
		void scheduleLodGeneration(const PlanetData& planet, int lod, int lod_level,
			const glm::dvec3& center_block, const glm::dmat3& basis);
		/** Worker entry point that samples density, surface materials, and density gradients. */
		static void generateLod(void* argument);
		static void generateLodBlock(LodGenerationJob& job, const glm::ivec3& block);
		static uint32 sampleLodBlock(LodGenerationJob& job, const glm::dvec3& grid_first,
			DynamicArray<uint16>& density, DynamicArray<uint16>& ocean, DynamicArray<uint8>& materials, DynamicArray<uint16>& gradient);
		static void generateDetailBatch(void* argument);
		void tickDetail(const PlanetData& planet, const glm::dvec3& camera_position);
		void uploadDetail();
	};

	ScalarFieldPlanetRenderSystem& getScalarFieldPlanetRenderSystem();
}

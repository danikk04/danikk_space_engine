#pragma once

#include <danikk_framework/array.h>
#include <danikk_framework/dynamic_array.h>
#include <danikk_framework/thread.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	namespace render
	{
		class PlanetSurfaceRenderer;
	}

	class PlanetData;

	/** @brief Streams CPU scalar-field LOD windows for the planet surface renderer. */
	class PlanetRenderSystem
	{
		static constexpr uint32 lod_count = 8; 		/** Number of local LOD volumes retained in the atlas. */
		static constexpr uint32 block_samples = 16; 	/** Samples along one axis of one generated block. */
		static constexpr uint32 blocks_per_axis = 3; 	/** Generated block count along each LOD-window axis. */
		static constexpr uint32 samples_per_lod = block_samples * blocks_per_axis; 	/** Sample side of one assembled LOD volume. */

		struct LodWindow
		{
			danikk_framework::DynamicArray<float> density; 		/** CPU density samples awaiting raycast upload. */
			danikk_framework::DynamicArray<uint8> materials; 		/** CPU material IDs aligned with density samples. */
			danikk_framework::DynamicArray<glm::vec4> gradient; 	/** Precomputed density gradients used for surface lighting. */
			glm::dvec3 origin = glm::dvec3(0.0); 	/** Planet-local origin of sample coordinate (0, 0, 0). */
			int lod_level = -1; 			/** Absolute terrain LOD represented by this slot. */
			PlanetId planet_id = 0; 		/** Planet identity that produced these samples. */
			uint64 terrain_revision = 0; 		/** Edit revision sampled into the arrays. */
			bool ready = false; 			/** True after a generation task published its arrays. */
			bool upload_pending = false; 		/** True until the frame thread uploads this volume. */
		};

		struct LodGenerationJob
		{
			danikk_framework::Task task; 		/** Worker task generating this LOD window. */
			const PlanetData* planet = nullptr; 	/** Live planet data read by the worker. */
			glm::dvec3 origin = glm::dvec3(0.0); 	/** Planet-local origin of the requested sample window. */
			double step = 1.0; 			/** Metres represented by one sample interval. */
			int lod_level = -1; 			/** Absolute LOD requested for this job. */
			uint64 terrain_revision = 0; 		/** Terrain revision captured when the job was scheduled. */
			bool active = false; 			/** True while the worker may access the job's arrays. */
			danikk_framework::DynamicArray<float> density; 		/** Worker output for signed terrain and water density. */
			danikk_framework::DynamicArray<uint8> materials; 		/** Worker output for material IDs. */
			danikk_framework::DynamicArray<glm::vec4> gradient; 	/** Worker output for surface normals. */
		};

		danikk_framework::Array<LodWindow, lod_count> lod_windows; 	/** Resident CPU-side LOD volumes. */
		danikk_framework::Array<LodGenerationJob, lod_count> generation_jobs; 	/** Background tasks generating requested LOD volumes. */
		PlanetId sampled_planet_id; 			/** Planet currently selected for volume streaming. */
		int sampled_base_lod; 			/** Lowest-resolution index selected from camera altitude. */
		glm::dvec3 sampled_camera_position; 		/** Camera position in selected planet-local coordinates. */
		double sampled_camera_height; 		/** Camera height relative to the selected terrain surface. */
		uint64 sampled_terrain_revision; 		/** Terrain edit revision requested by the current windows. */
		bool has_render_target; 			/** True while the camera is associated with a planet. */

		friend PlanetRenderSystem& getPlanetRenderSystem();
		friend class render::PlanetSurfaceRenderer;
		PlanetRenderSystem();
		PlanetRenderSystem(const PlanetRenderSystem&) = delete;
		PlanetRenderSystem& operator=(const PlanetRenderSystem&) = delete;

		void ensureGenerationJobs(const PlanetData& planet, int base_lod, const glm::dvec3& camera_position);
		void pollGenerationJobs();
		static void generateLod(void* argument);

	public:
		void shutdown();
		void tick();
	};

	PlanetRenderSystem& getPlanetRenderSystem();
}

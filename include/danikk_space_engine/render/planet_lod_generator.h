#pragma once

#include <danikk_framework/array.h>
#include <danikk_framework/dynamic_array.h>
#include <danikk_framework/thread.h>
#include <danikk_space_engine/id.h>
#include <danikk_space_engine/render/planet_bvh.h>

namespace danikk_space_engine
{
	class PlanetData;

	/// @brief Schedules asynchronous LOD surface extraction and four-way BVH generation.
	class PlanetLodGenerator
	{
	public:
		static constexpr uint32 job_capacity = 8;
		static constexpr uint32 maximum_active_jobs = 2;

		struct Result
		{
			const PlanetData* planet = nullptr; ///< Planet whose scalar field was sampled.
			glm::dvec3 origin = glm::dvec3(0.0); ///< Planet-local origin of the generated volume.
			int lod_level = -1; ///< Absolute LOD represented by the generated volume.
			uint64 terrain_revision = 0; ///< Terrain revision sampled by the job.
			bool succeeded = false; ///< False when the worker threw while generating samples.
			danikk_framework::DynamicArray<PlanetBvhSurface> surfaces; ///< Page-local terrain and fluid patches.
		};

	private:
		struct GenerationJob
		{
			danikk_framework::Task task; ///< Worker task generating this LOD volume.
			const PlanetData* planet = nullptr; ///< Live planet data read by the worker.
			glm::dvec3 origin = glm::dvec3(0.0); ///< Planet-local origin of the requested sample volume.
			double step = 1.0; ///< Metres represented by one sample interval.
			int lod_level = -1; ///< Absolute LOD requested for this job.
			uint64 terrain_revision = 0; ///< Terrain revision captured when the job was scheduled.
			bool active = false; ///< True while the worker may access the job's arrays.
			danikk_framework::DynamicArray<PlanetBvhSurface> surfaces; ///< Cubes generated along the terrain boundary.
		};

		danikk_framework::Array<GenerationJob, job_capacity> jobs; ///< Fixed worker slots for concurrent LOD generation.

		static void generate(void* argument);

	public:
		PlanetLodGenerator();
		void shutdown();
		bool hasMatchingJob(const PlanetData& planet, uint64 terrain_revision, int lod_level,
			const glm::dvec3& origin) const;
		bool startJob(uint32 job_index, const PlanetData& planet, const glm::dvec3& origin,
			double step, int lod_level, uint64 terrain_revision);
		bool takeCompleted(Result& result);
	};
}

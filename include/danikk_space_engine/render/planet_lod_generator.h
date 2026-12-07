#pragma once

#include <danikk_framework/array.h>
#include <danikk_framework/dynamic_array.h>
#include <danikk_framework/thread.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	class PlanetData;

	/// @brief Schedules asynchronous LOD volume generation and returns completed sample arrays.
	class PlanetLodGenerator
	{
	public:
		static constexpr uint32 job_capacity = 8;

		struct Result
		{
			const PlanetData* planet = nullptr; ///< Planet whose scalar field was sampled.
			glm::dvec3 origin = glm::dvec3(0.0); ///< Planet-local origin of the generated volume.
			int lod_level = -1; ///< Absolute LOD represented by the generated volume.
			uint64 terrain_revision = 0; ///< Terrain revision sampled by the job.
			bool succeeded = false; ///< False when the worker threw while generating samples.
			bool has_positive_density = false; ///< True when the volume contains solid terrain or fluid.
			danikk_framework::DynamicArray<float> terrain_density; ///< Generated signed terrain-density samples.
			danikk_framework::DynamicArray<float> fluid_density; ///< Generated fluid-density samples.
			danikk_framework::DynamicArray<uint8> materials; ///< Generated material IDs.
			danikk_framework::DynamicArray<glm::vec4> gradient; ///< Generated terrain-density gradients.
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
			bool has_positive_density = false; ///< Worker result indicating whether the volume contains terrain or fluid.
			bool active = false; ///< True while the worker may access the job's arrays.
			danikk_framework::DynamicArray<float> terrain_density; ///< Worker output for signed terrain density.
			danikk_framework::DynamicArray<float> fluid_density; ///< Worker output for fluid density.
			danikk_framework::DynamicArray<uint8> materials; ///< Worker output for material IDs.
			danikk_framework::DynamicArray<glm::vec4> gradient; ///< Worker output for surface gradients.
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

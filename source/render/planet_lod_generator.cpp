#include <span>
#include <utility>

#include <danikk_space_engine/render/planet_lod_generator.h>
#include <danikk_space_engine/render/planet_lod_window_manager.h>
#include <danikk_space_engine/systems/material/data.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	PlanetLodGenerator::PlanetLodGenerator()
	{
		jobs.resize(job_capacity);
	}

	void PlanetLodGenerator::shutdown()
	{
		for(GenerationJob& job : jobs)
		{
			if(job.active)
			{
				job.task.waitFor();
				job.active = false;
			}
		}
		for(GenerationJob& job : jobs)
		{
			job = {};
		}
	}

	bool PlanetLodGenerator::hasMatchingJob(const PlanetData& planet, uint64 terrain_revision, int lod_level,
		const glm::dvec3& origin) const
	{
		for(const GenerationJob& job : jobs)
		{
			if(job.active && job.planet == &planet && job.terrain_revision == terrain_revision
				&& job.lod_level == lod_level && job.origin == origin)
			{
				return true;
			}
		}
		return false;
	}

	bool PlanetLodGenerator::startJob(uint32 job_index, const PlanetData& planet, const glm::dvec3& origin,
		double step, int lod_level, uint64 terrain_revision)
	{
		GenerationJob& job = jobs[job_index];
		if(job.active)
		{
			return false;
		}
		constexpr uint32 sample_count_per_lod = PlanetLodWindowManager::samples_per_lod
			* PlanetLodWindowManager::samples_per_lod * PlanetLodWindowManager::samples_per_lod;
		job.planet = &planet;
		job.origin = origin;
		job.step = step;
		job.lod_level = lod_level;
		job.terrain_revision = terrain_revision;
		job.has_positive_density = false;
		job.terrain_density.resize(sample_count_per_lod);
		job.fluid_density.resize(sample_count_per_lod);
		job.materials.resize(sample_count_per_lod, uint8(0));
		job.gradient.resize(sample_count_per_lod, glm::vec4(0.0f));
		job.active = true;
		job.task = danikk_framework::Task(&PlanetLodGenerator::generate, &job);
		job.task.run();
		return true;
	}

	bool PlanetLodGenerator::takeCompleted(Result& result)
	{
		for(GenerationJob& job : jobs)
		{
			if(!job.active || !job.task.isEnd())
			{
				continue;
			}
			result.succeeded = true;
			try
			{
				job.task.waitFor();
			}
			catch(...)
			{
				result.succeeded = false;
			}
			result.planet = job.planet;
			result.origin = job.origin;
			result.lod_level = job.lod_level;
			result.terrain_revision = job.terrain_revision;
			result.has_positive_density = job.has_positive_density;
			result.terrain_density = std::move(job.terrain_density);
			result.fluid_density = std::move(job.fluid_density);
			result.materials = std::move(job.materials);
			result.gradient = std::move(job.gradient);
			job.active = false;
			job.planet = nullptr;
			job.task = danikk_framework::Task{};
			return true;
		}
		return false;
	}

	void PlanetLodGenerator::generate(void* argument)
	{
		GenerationJob& job = *static_cast<GenerationJob*>(argument);
		//warning This worker samples live PlanetData; terrain edits may mutate its octree concurrently.
		constexpr uint32 sample_count_per_lod = PlanetLodWindowManager::samples_per_lod
			* PlanetLodWindowManager::samples_per_lod * PlanetLodWindowManager::samples_per_lod;
		job.has_positive_density = false;
		for(uint8& material : job.materials)
		{
			material = 0;
		}
		DynamicArray<uint8> material_mask(sample_count_per_lod, uint8(0));
		DynamicArray<uint8> water_mask(sample_count_per_lod, uint8(0));
		DynamicArray<uint8> exterior_mask(sample_count_per_lod, uint8(0));
		DynamicArray<uint8> empty_sample_classification(sample_count_per_lod, uint8(0));
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(job.planet->settings_id);
		for(uint32 z = 0; z < PlanetLodWindowManager::samples_per_lod; ++z)
		{
			for(uint32 y = 0; y < PlanetLodWindowManager::samples_per_lod; ++y)
			{
				for(uint32 x = 0; x < PlanetLodWindowManager::samples_per_lod; ++x)
				{
					const size_t index = PlanetLodWindowManager::sampleIndex(x, y, z);
					const glm::dvec3 position = job.origin + glm::dvec3(x, y, z) * job.step;
					const double terrain_density = PlanetSystem::sampleDensity(*job.planet, position,
						PlanetTerrainMode::cave_field_with_edits, job.step);
					const double fluid_density = settings.radius - glm::length(position);
					bool excavated_land = false;
					if(fluid_density > terrain_density && fluid_density > 0.0
						&& !job.planet->terrain_edits.ids.empty())
					{
						const double unedited_terrain_density = PlanetSystem::sampleDensity(*job.planet, position,
							PlanetTerrainMode::cave_field, job.step);
						excavated_land = unedited_terrain_density > 0.0
							&& terrain_density < unedited_terrain_density;
					}
					const double effective_fluid_density = excavated_land ? -1.0 : fluid_density;
					job.terrain_density[index] = static_cast<float>(terrain_density / job.step);
					job.fluid_density[index] = static_cast<float>(effective_fluid_density / job.step);
					// Keep LOD windows whose fluid boundary may cross between grid samples.
					// The stored fluid field is normalized by step, so sqrt(3)/2 bounds
					// the distance from any point in a voxel to its nearest corner sample.
					job.has_positive_density |= terrain_density > 0.0
						|| effective_fluid_density / job.step > -0.8660254037844386;
					material_mask[index] = terrain_density > 0.0 ? 1 : 0;
					water_mask[index] = effective_fluid_density > terrain_density
						&& effective_fluid_density > 0.0 ? 1 : 0;
				}
			}
		}
		const std::span<uint8> material_span(job.materials.data(), job.materials.size());
		const bool has_terrain_edits = !job.planet->terrain_edits.ids.empty();
		constexpr size_t corner_offsets[8] = {
			0, 1, PlanetLodWindowManager::samples_per_lod, PlanetLodWindowManager::samples_per_lod + 1,
			PlanetLodWindowManager::samples_per_lod * PlanetLodWindowManager::samples_per_lod,
			PlanetLodWindowManager::samples_per_lod * PlanetLodWindowManager::samples_per_lod + 1,
			PlanetLodWindowManager::samples_per_lod * PlanetLodWindowManager::samples_per_lod + PlanetLodWindowManager::samples_per_lod,
			PlanetLodWindowManager::samples_per_lod * PlanetLodWindowManager::samples_per_lod
				+ PlanetLodWindowManager::samples_per_lod + 1};
		for(uint32 z = 0; z + 1 < PlanetLodWindowManager::samples_per_lod; ++z)
		{
			for(uint32 y = 0; y + 1 < PlanetLodWindowManager::samples_per_lod; ++y)
			{
				for(uint32 x = 0; x + 1 < PlanetLodWindowManager::samples_per_lod; ++x)
				{
					const size_t base = PlanetLodWindowManager::sampleIndex(x, y, z);
					uint8 solid_corners = 0;
					for(uint32 corner = 0; corner < 8; ++corner)
					{
						if(job.terrain_density[base + corner_offsets[corner]] > 0.0f)
						{
							solid_corners |= static_cast<uint8>(1u << corner);
						}
					}
					if(solid_corners == 0 || solid_corners == 0xff)
					{
						continue;
					}
					bool has_excavated_empty_corner = false;
					for(uint32 corner = 0; corner < 8; ++corner)
					{
						if((solid_corners & (1u << corner)) != 0)
						{
							continue;
						}
						const size_t index = base + corner_offsets[corner];
						if(empty_sample_classification[index] == 0)
						{
							const glm::dvec3 position = job.origin + glm::dvec3(
								static_cast<double>(x + (corner & 1)),
								static_cast<double>(y + ((corner >> 1) & 1)),
								static_cast<double>(z + ((corner >> 2) & 1))) * job.step;
							const double unedited_density = has_terrain_edits
								? PlanetSystem::sampleDensity(*job.planet, position, PlanetTerrainMode::cave_field, job.step)
								: -1.0;
							empty_sample_classification[index] = unedited_density > 0.0 ? 2 : 1;
						}
						has_excavated_empty_corner |= empty_sample_classification[index] == 2;
					}
					for(uint32 corner = 0; corner < 8; ++corner)
					{
						if((solid_corners & (1u << corner)) != 0)
						{
							const size_t index = base + corner_offsets[corner];
						material_mask[index] = 1;
							exterior_mask[index] |= has_excavated_empty_corner ? 1 : 0;
						}
					}
				}
			}
		}
		for(size_t index = 0; index < exterior_mask.size(); ++index)
		{
			exterior_mask[index] = material_mask[index] != 0 && exterior_mask[index] == 0 ? 1 : 0;
		}
		const std::span<const uint8> mask_span(material_mask.data(), material_mask.size());
		const std::span<const uint8> exterior_span(exterior_mask.data(), exterior_mask.size());
		glm::ivec3 first_changed(static_cast<int>(PlanetLodWindowManager::samples_per_lod));
		glm::ivec3 last_changed(-1);
		PlanetSystem::sampleMaterialChunk(*job.planet, job.origin,
			glm::ivec3(PlanetLodWindowManager::samples_per_lod), job.step, PlanetTerrainMode::heightmap_with_edits,
			material_span, first_changed, last_changed, mask_span, exterior_span);
		for(size_t index = 0; index < job.materials.size(); ++index)
		{
			if(water_mask[index] != 0)
			{
				job.materials[index] = static_cast<uint8>(default_materials::water);
			}
		}
		for(uint32 z = 0; z < PlanetLodWindowManager::samples_per_lod; ++z)
		{
			for(uint32 y = 0; y < PlanetLodWindowManager::samples_per_lod; ++y)
			{
				for(uint32 x = 0; x < PlanetLodWindowManager::samples_per_lod; ++x)
				{
					const uint32 xm = x == 0 ? x : x - 1;
					const uint32 xp = x + 1 == PlanetLodWindowManager::samples_per_lod ? x : x + 1;
					const uint32 ym = y == 0 ? y : y - 1;
					const uint32 yp = y + 1 == PlanetLodWindowManager::samples_per_lod ? y : y + 1;
					const uint32 zm = z == 0 ? z : z - 1;
					const uint32 zp = z + 1 == PlanetLodWindowManager::samples_per_lod ? z : z + 1;
					const float dx = job.terrain_density[PlanetLodWindowManager::sampleIndex(xp, y, z)]
						- job.terrain_density[PlanetLodWindowManager::sampleIndex(xm, y, z)];
					const float dy = job.terrain_density[PlanetLodWindowManager::sampleIndex(x, yp, z)]
						- job.terrain_density[PlanetLodWindowManager::sampleIndex(x, ym, z)];
					const float dz = job.terrain_density[PlanetLodWindowManager::sampleIndex(x, y, zp)]
						- job.terrain_density[PlanetLodWindowManager::sampleIndex(x, y, zm)];
					const glm::vec3 normal = glm::normalize(glm::vec3(dx, dy, dz) + glm::vec3(1e-8f));
					job.gradient[PlanetLodWindowManager::sampleIndex(x, y, z)] = glm::vec4(normal, 0.0f);
				}
			}
		}
	}
}

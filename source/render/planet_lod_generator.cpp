#include <span>
#include <utility>

#include <danikk_space_engine/render/planet_bvh.h>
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
		uint32 active_job_count = 0;
		for(const GenerationJob& active_job : jobs)
		{
			active_job_count += active_job.active ? 1u : 0u;
		}
		if(active_job_count >= maximum_active_jobs)
		{
			return false;
		}
		job.planet = &planet;
		job.origin = origin;
		job.step = step;
		job.lod_level = lod_level;
		job.terrain_revision = terrain_revision;
		job.surfaces.resize(0);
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
			result.surfaces = std::move(job.surfaces);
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
		constexpr uint32 sample_edge = PlanetLodWindowManager::samples_per_lod;
		constexpr size_t sample_count = static_cast<size_t>(sample_edge) * sample_edge * sample_edge;
		DynamicArray<float> terrain_density(sample_count, 0.0f);
		DynamicArray<float> fluid_density(sample_count, 0.0f);
		DynamicArray<uint8> materials(sample_count, uint8(0));
		DynamicArray<uint8> material_mask(sample_count, uint8(0));
		DynamicArray<uint8> water_mask(sample_count, uint8(0));
		DynamicArray<uint8> exterior_mask(sample_count, uint8(0));
		DynamicArray<uint8> empty_sample_classification(sample_count, uint8(0));
		DynamicArray<glm::vec3> terrain_gradient(sample_count, glm::vec3(0.0f));
		DynamicArray<glm::vec3> fluid_gradient(sample_count, glm::vec3(0.0f));
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(job.planet->settings_id);
		for(uint32 z = 0; z < sample_edge; ++z)
		{
			for(uint32 y = 0; y < sample_edge; ++y)
			{
				for(uint32 x = 0; x < sample_edge; ++x)
				{
					const size_t index = PlanetLodWindowManager::sampleIndex(x, y, z);
					const glm::dvec3 position = job.origin + glm::dvec3(x, y, z) * job.step;
					const double terrain_sample = PlanetSystem::sampleDensity(*job.planet, position,
						PlanetTerrainMode::cave_field_with_edits, job.step);
					const double sea_level_sample = settings.radius - glm::length(position);
					bool excavated_land = false;
					if(terrain_sample <= 0.0 && sea_level_sample > 0.0
						&& !job.planet->terrain_edits.ids.empty())
					{
						const double unedited_terrain_sample = PlanetSystem::sampleDensity(*job.planet, position,
							PlanetTerrainMode::cave_field, job.step);
						excavated_land = unedited_terrain_sample > 0.0 && terrain_sample < unedited_terrain_sample;
					}
					const double fluid_sample = excavated_land ? -1.0
						: glm::min(sea_level_sample, -terrain_sample);
					terrain_density[index] = static_cast<float>(terrain_sample / job.step);
					fluid_density[index] = static_cast<float>(fluid_sample / job.step);
					material_mask[index] = terrain_sample > 0.0 ? 1 : 0;
					water_mask[index] = terrain_sample <= 0.0 && fluid_sample > 0.0 ? 1 : 0;
				}
			}
		}
		const bool has_terrain_edits = !job.planet->terrain_edits.ids.empty();
		constexpr size_t corner_offsets[8] = {
			0, 1, sample_edge, sample_edge + 1,
			sample_edge * sample_edge, sample_edge * sample_edge + 1,
			sample_edge * sample_edge + sample_edge,
			sample_edge * sample_edge + sample_edge + 1};
		for(uint32 z = 0; z + 1 < sample_edge; ++z)
		{
			for(uint32 y = 0; y + 1 < sample_edge; ++y)
			{
				for(uint32 x = 0; x + 1 < sample_edge; ++x)
				{
					const size_t base = PlanetLodWindowManager::sampleIndex(x, y, z);
					uint8 solid_corners = 0;
					for(uint32 corner = 0; corner < 8; ++corner)
					{
						if(terrain_density[base + corner_offsets[corner]] > 0.0f)
						{
							solid_corners |= static_cast<uint8>(1u << corner);
						}
					}
					if(solid_corners != 0 && solid_corners != 0xff)
					{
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
								exterior_mask[index] |= has_excavated_empty_corner ? 0 : 1;
							}
						}
					}
				}
			}
		}
		const std::span<uint8> material_span(materials.data(), materials.size());
		const std::span<const uint8> mask_span(material_mask.data(), material_mask.size());
		const std::span<const uint8> exterior_span(exterior_mask.data(), exterior_mask.size());
		glm::ivec3 first_changed(static_cast<int>(sample_edge));
		glm::ivec3 last_changed(-1);
		PlanetSystem::sampleMaterialChunk(*job.planet, job.origin, glm::ivec3(sample_edge), job.step,
			PlanetTerrainMode::heightmap_with_edits, material_span, first_changed, last_changed, mask_span,
			exterior_span);
		for(size_t index = 0; index < sample_count; ++index)
		{
			if(water_mask[index] != 0)
			{
				materials[index] = static_cast<uint8>(default_materials::water);
			}
		}
		for(uint32 z = 0; z < sample_edge; ++z)
		{
			for(uint32 y = 0; y < sample_edge; ++y)
			{
				for(uint32 x = 0; x < sample_edge; ++x)
				{
					const uint32 xm = x == 0 ? x : x - 1;
					const uint32 xp = x + 1 == sample_edge ? x : x + 1;
					const uint32 ym = y == 0 ? y : y - 1;
					const uint32 yp = y + 1 == sample_edge ? y : y + 1;
					const uint32 zm = z == 0 ? z : z - 1;
					const uint32 zp = z + 1 == sample_edge ? z : z + 1;
					const size_t index = PlanetLodWindowManager::sampleIndex(x, y, z);
					terrain_gradient[index] = glm::vec3(
						terrain_density[PlanetLodWindowManager::sampleIndex(xp, y, z)]
							- terrain_density[PlanetLodWindowManager::sampleIndex(xm, y, z)],
						terrain_density[PlanetLodWindowManager::sampleIndex(x, yp, z)]
							- terrain_density[PlanetLodWindowManager::sampleIndex(x, ym, z)],
						terrain_density[PlanetLodWindowManager::sampleIndex(x, y, zp)]
							- terrain_density[PlanetLodWindowManager::sampleIndex(x, y, zm)]);
					fluid_gradient[index] = glm::vec3(
						fluid_density[PlanetLodWindowManager::sampleIndex(xp, y, z)]
							- fluid_density[PlanetLodWindowManager::sampleIndex(xm, y, z)],
						fluid_density[PlanetLodWindowManager::sampleIndex(x, yp, z)]
							- fluid_density[PlanetLodWindowManager::sampleIndex(x, ym, z)],
						fluid_density[PlanetLodWindowManager::sampleIndex(x, y, zp)]
							- fluid_density[PlanetLodWindowManager::sampleIndex(x, y, zm)]);
				}
			}
		}
		const uint32 edge_corners[12][2] = {
			{0, 1}, {2, 3}, {4, 5}, {6, 7}, {0, 2}, {1, 3},
			{4, 6}, {5, 7}, {0, 4}, {1, 5}, {2, 6}, {3, 7}};
		for(uint32 z = 0; z + 1 < sample_edge; ++z)
		{
			for(uint32 y = 0; y + 1 < sample_edge; ++y)
			{
				for(uint32 x = 0; x + 1 < sample_edge; ++x)
				{
					const uint32 corner_x[8] = {x, x + 1, x, x + 1, x, x + 1, x, x + 1};
					const uint32 corner_y[8] = {y, y, y + 1, y + 1, y, y, y + 1, y + 1};
					const uint32 corner_z[8] = {z, z, z, z, z + 1, z + 1, z + 1, z + 1};
					float corner_density[2][8];
					glm::vec3 corner_gradient[2][8];
					uint8 patch_material[2] = {0, static_cast<uint8>(default_materials::water)};
					for(uint32 corner = 0; corner < 8; ++corner)
					{
						const size_t index = PlanetLodWindowManager::sampleIndex(
							corner_x[corner], corner_y[corner], corner_z[corner]);
						corner_density[0][corner] = terrain_density[index];
						corner_density[1][corner] = fluid_density[index];
						corner_gradient[0][corner] = terrain_gradient[index];
						corner_gradient[1][corner] = fluid_gradient[index];
						if(corner_density[0][corner] > 0.0f && materials[index] != 0)
						{
							patch_material[0] = materials[index];
						}
					}
					for(uint32 medium = 0; medium < 2; ++medium)
					{
						glm::vec3 crossing_sum(0.0f);
						glm::vec3 normal_sum(0.0f);
						uint32 crossing_count = 0;
						for(uint32 edge = 0; edge < 12; ++edge)
						{
							const uint32 first_corner = edge_corners[edge][0];
							const uint32 second_corner = edge_corners[edge][1];
							const float first_density = corner_density[medium][first_corner];
							const float second_density = corner_density[medium][second_corner];
							if((first_density > 0.0f) == (second_density > 0.0f))
							{
								continue;
							}
							const float fraction = glm::clamp(first_density / (first_density - second_density), 0.0f, 1.0f);
							const glm::vec3 first_position(corner_x[first_corner], corner_y[first_corner], corner_z[first_corner]);
							const glm::vec3 second_position(corner_x[second_corner], corner_y[second_corner], corner_z[second_corner]);
							crossing_sum += glm::mix(first_position, second_position, fraction);
							normal_sum += glm::mix(corner_gradient[medium][first_corner],
								corner_gradient[medium][second_corner], fraction);
							++crossing_count;
						}
						if(crossing_count == 0)
						{
							continue;
						}
						const glm::vec3 point = crossing_sum / static_cast<float>(crossing_count) * static_cast<float>(job.step);
						const glm::vec3 normal = glm::normalize(normal_sum + glm::vec3(1e-8f));
						PlanetBvhSurface surface{};
						surface.point_radius = glm::vec4(point, static_cast<float>(job.step * 0.9));
						surface.normal = glm::vec4(normal, 0.0f);
						surface.metadata = glm::uvec4(patch_material[medium], medium == 0 ? 2u : 1u,
							static_cast<uint32>(job.lod_level), 0u);
						job.surfaces.push(surface);
					}
				}
			}
		}
	}
}

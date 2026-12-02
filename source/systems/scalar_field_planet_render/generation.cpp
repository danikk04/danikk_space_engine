#include "internal.h"
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	using namespace scalar_field_planet_render_internal;

	//warning The worker reads live PlanetData; terrain edits during this task can race with the edit octree.
	void ScalarFieldPlanetRenderSystem::generateLod(void* argument)
	{
		LodGenerationJob& job = *static_cast<LodGenerationJob*>(argument);
		const glm::dvec3 first_position = job.center - job.terrain_basis * glm::dvec3(half_side * job.step);
		job.density.resize(lod_sample_count, uint16(0));
		job.fluid_density.resize(lod_sample_count, uint16(0));
		job.materials.resize(lod_sample_count, uint8(0));
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(job.planet->settings_id);
		const bool remove_radial_density = job.step >= radial_density_step;
		DynamicArray<uint16> density_residual;
		if(remove_radial_density)
		{
			density_residual.resize(lod_sample_count, uint16(0));
		}
		int terrain_density_state = 0;
		job.density_state = 0;
		for(int z = 0; z < samples_per_lod; ++z)
		{
			for(int y = 0; y < samples_per_lod; ++y)
			{
				for(int x = 0; x < samples_per_lod; ++x)
				{
					const size_t sample = sampleIndex(x, y, z);
					const glm::dvec3 position = first_position + job.terrain_basis * (glm::dvec3(x, y, z) * job.step);
					const double terrain_density = PlanetSystem::sampleDensity(*job.planet, position,
						PlanetTerrainMode::cave_field_with_edits, job.step);
					const double fluid_density = settings.radius - glm::length(position);
					job.density[sample] = encodeDensity(terrain_density, job.step);
					job.fluid_density[sample] = encodeDensity(fluid_density, job.step);
					if(remove_radial_density)
					{
						density_residual[sample] = encodeDensity(terrain_density - fluid_density, job.step);
					}
					terrain_density_state |= densityState(job.density[sample]);
					if(fluid_density > 0.0 && terrain_density < 0.0)
					{
						job.materials[sample] = static_cast<uint8>(default_materials::water);
					}
				}
			}
		}
		if(terrain_density_state == mixed_density)
		{
			const DynamicArray<uint8> empty_affected;
			const DynamicArray<uint8> excavated = job.lod_index > 0
				? classifyExcavatedSamples(*job.planet, job.center, job.terrain_basis, job.step, job.density) : DynamicArray<uint8>();
			DynamicArray<uint8> sample_mask(lod_sample_count, uint8(0));
			DynamicArray<uint8> exterior_mask(lod_sample_count, uint8(0));
			DynamicArray<uint8> dirty_materials(lod_sample_count, uint8(0));
			markSurfaceSamples(job.density, empty_affected, excavated, sample_mask, exterior_mask, dirty_materials);
			const std::span<uint8> materials(job.materials.data(), job.materials.size());
			const std::span<const uint8> mask(sample_mask.data(), sample_mask.size());
			const std::span<const uint8> exterior(exterior_mask.data(), exterior_mask.size());
			glm::ivec3 first_changed(samples_per_lod);
			glm::ivec3 last_changed(-1);
			PlanetSystem::sampleMaterialChunk(*job.planet, first_position, glm::ivec3(samples_per_lod),
				job.step, PlanetTerrainMode::heightmap_with_edits, materials, first_changed, last_changed, mask, exterior, job.terrain_basis);
		}
		DynamicArray<uint16> combined_density(lod_sample_count, uint16(0));
		for(size_t sample = 0; sample < lod_sample_count; ++sample)
		{
			const float terrain_density = glm::unpackHalf1x16(job.density[sample]);
			const float fluid_density = glm::unpackHalf1x16(job.fluid_density[sample]);
			combined_density[sample] = glm::packHalf1x16(glm::max(terrain_density, fluid_density));
			job.density_state |= densityState(combined_density[sample]);
		}
		const glm::ivec3 density_first(0);
		const glm::ivec3 density_last(cells_per_lod);
		glm::ivec3 gradient_first(0);
		glm::ivec3 gradient_last(cells_per_lod);
		buildDensityGradient(job.density, density_first, density_last, job.gradient, gradient_first, gradient_last);
		// Classification and gradients use the full field. The distant atlas stores its residual.
		if(remove_radial_density)
		{
			job.density = static_cast<DynamicArray<uint16>&&>(density_residual);
		}
	}

	void ScalarFieldPlanetRenderSystem::scheduleLodGeneration(const PlanetData& planet, int index,
		int base_lod_level, const glm::dvec3& center, const glm::dmat3& basis)
	{
		LodGenerationJob& job = lod_generation_jobs[index];
		if(job.is_active)
		{
			return;
		}
		job.planet_id = planet.id;
		job.lod_index = index;
		job.base_lod_level = base_lod_level;
		job.center = center;
		job.terrain_basis = basis;
		job.step = lodStep(base_lod_level + index);
		job.terrain_revision = planet.terrain_revision;
		job.planet = &planet;
		job.task = danikk_framework::Task(&ScalarFieldPlanetRenderSystem::generateLod, &job);
		job.is_active = true;
		job.task.run();
	}

	void ScalarFieldPlanetRenderSystem::pollLodGenerationJobs(const PlanetData& planet,
		int base_lod_level, const glm::dmat3& basis)
	{
		for(LodGenerationJob& job : lod_generation_jobs)
		{
			if(!job.is_active || !job.task.isEnd())
			{
				continue;
			}
			bool completed = true;
			try
			{
				job.task.waitFor();
			}
			catch(...)
			{
				completed = false;
			}
			const bool matches_pending_set = completed && job.planet_id == planet.id
				&& job.terrain_revision == planet.terrain_revision
				&& job.base_lod_level == base_lod_level && sameTerrainBasis(job.terrain_basis, basis);
			if(!matches_pending_set)
			{
				job.planet_id = 0;
				job.density.clear();
				job.fluid_density.clear();
				job.materials.clear();
				job.gradient.clear();
			}
			job.is_active = false;
			job.task = danikk_framework::Task{};
			job.planet = nullptr;
		}
	}
}

#include "internal.h"
#include <danikk_framework/log.h>
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	using namespace scalar_field_planet_render_internal;

	//warning The worker reads live PlanetData; terrain edits during this task can race with the edit octree.
	void ScalarFieldPlanetRenderSystem::generateLod(void* argument)
	{
		LodGenerationJob& job = *static_cast<LodGenerationJob*>(argument);
		if(job.lod_index == planet_lod_slot)
		{
			job.density.resize(planet_sample_count * 2);
			job.gradient.resize(planet_sample_count * 4);
			constexpr int planet_block_count = planet_blocks_per_axis * planet_blocks_per_axis * planet_blocks_per_axis;
			for(int index = 0; index < planet_block_count; ++index)
			{
				generateLodBlock(job, blockPosition(index, planet_blocks_per_axis));
			}
			return;
		}
		for(int index = 0; index < block_count; ++index)
		{
			if((job.blocks_to_generate & (uint32(1) << index)) != 0)
			{
				generateLodBlock(job, blockPosition(index));
			}
		}
	}

	void ScalarFieldPlanetRenderSystem::generateLodBlock(LodGenerationJob& job, const glm::ivec3& block)
	{
		const glm::ivec3 destination = block * samples_per_block;
		const bool global = job.lod_index == planet_lod_slot;
		const double extent = global ? planet_half_side : half_side;
		const glm::dvec3 grid_first = job.target_center_block * double(samples_per_block) + glm::dvec3(destination) - (extent + block_halo);
		const glm::dvec3 first_position = job.terrain_basis * (grid_first * job.step);
		const glm::dvec3 block_center = first_position + job.terrain_basis * glm::dvec3((block_sample_side - 1) * 0.5 * job.step);
		DynamicArray<uint16> density(block_sample_count, uint16(0));
		DynamicArray<uint16> ocean_depths(block_sample_count, uint16(0));
		DynamicArray<uint8> material_ids(block_sample_count, uint8(0));
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(job.planet->settings_id);
		const bool remove_radial_density = job.step >= radial_density_step;
		const double block_extent = glm::length(glm::dvec3((block_sample_side - 1) * 0.5 * job.step));
		if(global && remove_radial_density && std::abs(glm::length(block_center) - settings.radius) > terrainReliefBound(settings) + block_extent
			&& job.planet->terrain_edits.collectIntersectingEdits(block_center - block_extent, block_center + block_extent).empty())
		{
			return;
		}
		DynamicArray<uint16> density_residual;
		if(remove_radial_density)
		{
			density_residual.resize(block_sample_count, uint16(0));
		}
		int terrain_density_state = 0;
		for(int z = 0; z < block_sample_side; ++z)
		{
			for(int y = 0; y < block_sample_side; ++y)
			{
				for(int x = 0; x < block_sample_side; ++x)
				{
					const size_t sample = blockSampleIndex(x, y, z);
					const glm::dvec3 position = job.terrain_basis * ((grid_first + glm::dvec3(x, y, z)) * job.step);
					double surface_density = 0.0;
					const double terrain_density = PlanetSystem::sampleDensity(*job.planet, position,
						PlanetTerrainMode::cave_field_with_edits, job.step, &surface_density);
					const double sea_depth = settings.radius - glm::length(position);
					// Store the signed depth of the original ocean floor below sea level.
					// Removing radial distance preserves shallow water even in coarse LODs.
					const double ocean_floor_depth = sea_depth - surface_density;
					density[sample] = encodeDensity(terrain_density, job.step);
					ocean_depths[sample] = encodeDensity(ocean_floor_depth, job.step);
					if(remove_radial_density)
					{
						density_residual[sample] = encodeDensity(terrain_density - sea_depth, job.step);
					}
					terrain_density_state |= densityState(density[sample]);
					if(sea_depth > 0.0 && sea_depth < ocean_floor_depth && terrain_density < 0.0)
					{
						material_ids[sample] = static_cast<uint8>(default_materials::water);
					}
				}
			}
		}
		if(terrain_density_state == mixed_density)
		{
			const DynamicArray<uint8> empty_affected;
			const DynamicArray<uint8> excavated = job.lod_index > 0
				? classifyExcavatedSamples(*job.planet, block_center, job.terrain_basis, job.step, density) : DynamicArray<uint8>();
			DynamicArray<uint8> sample_mask(block_sample_count, uint8(0));
			DynamicArray<uint8> exterior_mask(block_sample_count, uint8(0));
			DynamicArray<uint8> dirty_materials(block_sample_count, uint8(0));
			markSurfaceSamples(density, empty_affected, excavated, sample_mask, exterior_mask, dirty_materials);
			const std::span<uint8> materials(material_ids.data(), material_ids.size());
			const std::span<const uint8> mask(sample_mask.data(), sample_mask.size());
			const std::span<const uint8> exterior(exterior_mask.data(), exterior_mask.size());
			glm::ivec3 first_changed(block_sample_side);
			glm::ivec3 last_changed(-1);
			PlanetSystem::sampleMaterialChunk(*job.planet, first_position, glm::ivec3(block_sample_side),
				job.step, PlanetTerrainMode::heightmap_with_edits, materials, first_changed, last_changed, mask, exterior, job.terrain_basis);
		}
		DynamicArray<uint16> gradient;
		buildBlockDensityGradient(density, gradient);
		if(global)
		{
			const DynamicArray<uint16>& stored_density = remove_radial_density ? density_residual : density;
			for(int z = 0; z < samples_per_block; ++z)
			{
				for(int y = 0; y < samples_per_block; ++y)
				{
					for(int x = 0; x < samples_per_block; ++x)
					{
						const size_t from = blockSampleIndex(x + block_halo, y + block_halo, z + block_halo);
						const size_t to = (size_t(destination.z + z) * planet_samples_per_axis + destination.y + y) * planet_samples_per_axis + destination.x + x;
						job.density[to * 2] = stored_density[from];
						job.density[to * 2 + 1] = ocean_depths[from];
						std::copy_n(gradient.data() + from * 3, 3, job.gradient.data() + to * 4);
						job.gradient[to * 4 + 3] = glm::packHalf1x16(float(material_ids[from]));
					}
				}
			}
			return;
		}
		// The halo supplies neighbors for central differences and material classification.
		const glm::ivec3 source(block_halo);
		copyLodBlock(job.density, samples_per_lod, destination, remove_radial_density ? density_residual : density, block_sample_side, source);
		copyLodBlock(job.ocean_floor_depth, samples_per_lod, destination, ocean_depths, block_sample_side, source);
		copyLodBlock(job.materials, samples_per_lod, destination, material_ids, block_sample_side, source);
		copyLodBlock(job.gradient, samples_per_lod, destination, gradient, block_sample_side, source, 3);
	}

	void ScalarFieldPlanetRenderSystem::scheduleLodGeneration(const PlanetData& planet, int index,
		int lod_level, const glm::dvec3& center_block, const glm::dmat3& basis, bool reuse_blocks)
	{
		LodGenerationJob& job = lod_generation_jobs[index];
		if(job.is_active)
		{
			return;
		}
		job.planet_id = planet.id;
		job.lod_index = index;
		job.lod_level = lod_level;
		job.target_center_block = center_block;
		job.terrain_basis = basis;
		job.step = lodStep(lod_level);
		job.terrain_revision = planet.terrain_revision;
		job.planet = &planet;
		if(index == planet_lod_slot)
		{
			danikk_framework::formatLogInfo("Start planet terrain LOD generation: level=% planet=%", lod_level, planet.id);
		}
		else
		{
			danikk_framework::formatLogInfo("Start local terrain LOD generation: level=% planet=%", lod_level, planet.id);
		}
		if(index == planet_lod_slot)
		{
			job.task = danikk_framework::Task(&ScalarFieldPlanetRenderSystem::generateLod, &job);
			job.is_active = true;
			job.task.run();
			return;
		}
		job.density.resize(lod_sample_count);
		job.ocean_floor_depth.resize(lod_sample_count);
		job.materials.resize(lod_sample_count);
		job.gradient.resize(lod_sample_count * 3);
		job.blocks_to_generate = all_lod_blocks;
		if(reuse_blocks)
		{
			const LodWindow& resident = lod_windows[index];
			const glm::dvec3 shift = center_block - resident.center_block;
			for(int block_index = 0; block_index < block_count; ++block_index)
			{
				const glm::ivec3 block = blockPosition(block_index);
				const glm::dvec3 old_block = glm::dvec3(block) + shift;
				if(glm::any(glm::lessThan(old_block, glm::dvec3(0.0))) || glm::any(glm::greaterThanEqual(old_block, glm::dvec3(blocks_per_axis))))
				{
					continue;
				}
				const glm::ivec3 from = glm::ivec3(old_block) * samples_per_block;
				const glm::ivec3 to = block * samples_per_block;
				copyLodBlock(job.density, samples_per_lod, to, resident.density, samples_per_lod, from);
				copyLodBlock(job.ocean_floor_depth, samples_per_lod, to, resident.ocean_floor_depth, samples_per_lod, from);
				copyLodBlock(job.materials, samples_per_lod, to, resident.materials, samples_per_lod, from);
				copyLodBlock(job.gradient, samples_per_lod, to, resident.gradient, samples_per_lod, from, 3);
				job.blocks_to_generate &= ~(uint32(1) << block_index);
			}
		}

		job.task = danikk_framework::Task(&ScalarFieldPlanetRenderSystem::generateLod, &job);
		job.is_active = true;
		job.task.run();
	}

	void ScalarFieldPlanetRenderSystem::pollLodGenerationJobs(const PlanetData& planet)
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
				&& job.terrain_revision == planet.terrain_revision;
			if(!matches_pending_set)
			{
				job.planet_id = 0;
				job.density.clear();
				job.ocean_floor_depth.clear();
				job.materials.clear();
				job.gradient.clear();
			}
			job.is_active = false;
			job.task = danikk_framework::Task{};
			job.planet = nullptr;
		}
	}
}

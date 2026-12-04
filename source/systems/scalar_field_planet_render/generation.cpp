#include "internal.h"
#include <danikk_space_engine/systems/planet/data.h>
#include <danikk_space_engine/systems/planet/system.h>

namespace danikk_space_engine
{
	using namespace scalar_field_planet_render_internal;

	//warning The worker reads live PlanetData; terrain edits during this task can race with the edit octree.
	void ScalarFieldPlanetRenderSystem::generateLod(void* argument)
	{
		LodGenerationJob& job = *static_cast<LodGenerationJob*>(argument);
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
		const glm::dvec3 grid_first = job.target_center_block * double(samples_per_block) + glm::dvec3(destination) - (half_side + block_halo);
		DynamicArray<uint16> density;
		DynamicArray<uint16> ocean_depths;
		DynamicArray<uint8> material_ids;
		DynamicArray<uint16> gradient;
		sampleLodBlock(job, grid_first, density, ocean_depths, material_ids, gradient);
		// The halo supplies neighbors for central differences and material classification.
		const glm::ivec3 source(block_halo);
		copyLodBlock(job.density, samples_per_lod, destination, density, block_sample_side, source);
		copyLodBlock(job.ocean_floor_depth, samples_per_lod, destination, ocean_depths, block_sample_side, source);
		copyLodBlock(job.materials, samples_per_lod, destination, material_ids, block_sample_side, source);
		copyLodBlock(job.gradient, samples_per_lod, destination, gradient, block_sample_side, source, 3);
	}

	uint32 ScalarFieldPlanetRenderSystem::sampleLodBlock(LodGenerationJob& job, const glm::dvec3& grid_first,
		DynamicArray<uint16>& density, DynamicArray<uint16>& ocean_depths, DynamicArray<uint8>& material_ids, DynamicArray<uint16>& gradient)
	{
		const glm::dvec3 first_position = job.terrain_basis * (grid_first * job.step);
		const glm::dvec3 block_center = first_position + job.terrain_basis * glm::dvec3((block_sample_side - 1) * 0.5 * job.step);
		density.resize(block_sample_count, uint16(0));
		ocean_depths.resize(block_sample_count, uint16(0));
		material_ids.resize(block_sample_count, uint8(0));
		const PlanetSettings& settings = PlanetSystem::getPlanetSettings(job.planet->settings_id);
		const bool remove_radial_density = job.step >= radial_density_step;
		DynamicArray<uint16> density_residual;
		if(remove_radial_density)
		{
			density_residual.resize(block_sample_count, uint16(0));
		}
		const bool detailed = job.lod_index == 0;
		const double extent = glm::length(glm::dvec3(samples_per_block * 0.5 * job.step));
		const double center_depth = settings.radius - glm::length(block_center);
		const double min_depth = glm::max(0.0, center_depth - extent - 0.01);
		const double max_depth = center_depth + extent + 0.01;
		constexpr int first_core_sample = block_halo;
		constexpr int last_core_sample = block_halo + samples_per_block;
		int terrain_density_state = 0;
		float minimum_floor = 65504.0f;
		float maximum_floor = -65504.0f;

		for(int pass = detailed ? 0 : 1; pass < 2; ++pass)
		{
			const bool faces_only = pass == 0;
			const bool ocean_only = detailed && !faces_only && terrain_density_state != mixed_density;
			if(ocean_only && max_depth < 0.0)
			{
				return uint32(terrain_density_state);
			}

			const int first = faces_only || ocean_only ? first_core_sample : 0;
			const int last = faces_only || ocean_only ? last_core_sample : block_sample_side - 1;
			for(int z = first; z <= last; ++z)
			{
				for(int y = first; y <= last; ++y)
				{
					const bool edge_row = y == first_core_sample || y == last_core_sample
						|| z == first_core_sample || z == last_core_sample;
					const int stride = faces_only && !edge_row ? samples_per_block : 1;
					for(int x = first; x <= last; x += stride)
					{
						const bool in_core = x >= first_core_sample && x <= last_core_sample
							&& y >= first_core_sample && y <= last_core_sample
							&& z >= first_core_sample && z <= last_core_sample;
						const bool on_face = in_core && (edge_row || x == first_core_sample || x == last_core_sample);
						if(detailed && !faces_only && on_face)
						{
							continue;
						}
						const size_t sample = blockSampleIndex(x, y, z);
						const glm::dvec3 position = job.terrain_basis * ((grid_first + glm::dvec3(x, y, z)) * job.step);
						const double sea_depth = settings.radius - glm::length(position);
						double surface_density = 0.0;
						const PlanetTerrainMode mode = ocean_only ? PlanetTerrainMode::heightmap : PlanetTerrainMode::cave_field_with_edits;
						const double terrain_density = PlanetSystem::sampleDensity(*job.planet, position, mode, job.step, &surface_density);
						// Store the signed depth of the original ocean floor below sea level.
						const double ocean_floor_depth = sea_depth - surface_density;
						ocean_depths[sample] = encodeDensity(ocean_floor_depth, job.step);
						if(in_core)
						{
							const float floor = glm::unpackHalf1x16(ocean_depths[sample]);
							minimum_floor = glm::min(minimum_floor, floor);
							maximum_floor = glm::max(maximum_floor, floor);
						}
						if(ocean_only)
						{
							continue;
						}
						const uint16 encoded = encodeDensity(terrain_density, job.step);
						density[sample] = encoded;
						if(faces_only)
						{
							// Treat a common sign on all faces as uniform, even if a cavity is enclosed.
							terrain_density_state |= (encoded & 0x7fffu) <= 0x0010u ? mixed_density : densityState(encoded);
						}
						if(remove_radial_density)
						{
							density_residual[sample] = encodeDensity(terrain_density - sea_depth, job.step);
						}
						if(sea_depth > 0.0 && sea_depth < ocean_floor_depth && terrain_density < 0.0)
						{
							material_ids[sample] = static_cast<uint8>(default_materials::water);
						}
					}
				}
			}
		}
		if(terrain_density_state == mixed_density || job.lod_index != 0)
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
		if(terrain_density_state == mixed_density || job.lod_index != 0)
		{
			buildBlockDensityGradient(density, gradient);
		}
		if(remove_radial_density)
		{
			density = static_cast<DynamicArray<uint16>&&>(density_residual);
		}
		uint32 water_state = 0;
		if(max_depth >= 0.0 && maximum_floor * job.step > min_depth)
		{
			water_state = minimum_floor * job.step > max_depth + 0.01 ? detail_full_water : detail_water;
		}
		return uint32(terrain_density_state) | water_state;
	}

	void ScalarFieldPlanetRenderSystem::generateDetailBatch(void* argument)
	{
		LodGenerationJob& job = *static_cast<LodGenerationJob*>(argument);
		const size_t sample_count = job.detail_blocks.size() * block_sample_count;
		job.density.resize(sample_count);
		job.ocean_floor_depth.resize(sample_count);
		job.materials.resize(sample_count);
		job.gradient.resize(sample_count * 3);
		for(size_t i = 0; i < job.detail_blocks.size(); ++i)
		{
			DetailBlock& block = job.detail_blocks[i];
			const glm::dvec3 first = block.coordinate * double(samples_per_block) - double(block_halo);
			DynamicArray<uint16> density;
			DynamicArray<uint16> ocean;
			DynamicArray<uint8> materials;
			DynamicArray<uint16> gradient;
			block.entry = sampleLodBlock(job, first, density, ocean, materials, gradient);
			const size_t offset = i * block_sample_count;
			if((block.entry & 3u) == detail_mixed)
			{
				std::copy_n(density.data(), block_sample_count, job.density.data() + offset);
				std::copy_n(materials.data(), block_sample_count, job.materials.data() + offset);
				std::copy_n(gradient.data(), block_sample_count * 3, job.gradient.data() + offset * 3);
			}
			if((block.entry & detail_water) != 0)
			{
				std::copy_n(ocean.data(), block_sample_count, job.ocean_floor_depth.data() + offset);
			}
		}
	}

	void ScalarFieldPlanetRenderSystem::scheduleLodGeneration(const PlanetData& planet, int index,
		int lod_level, const glm::dvec3& center_block, const glm::dmat3& basis)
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
		job.density.resize(lod_sample_count);
		job.ocean_floor_depth.resize(lod_sample_count);
		job.materials.resize(lod_sample_count);
		job.gradient.resize(lod_sample_count * 3);
		job.blocks_to_generate = all_lod_blocks;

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
				job.detail_blocks.clear();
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

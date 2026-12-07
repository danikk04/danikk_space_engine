#include <cstring>

#include <danikk_space_engine/render/planet_lod_chunk_uploader.h>
#include <danikk_space_engine/render/planet_render_system.h>

namespace danikk_space_engine
{
	void PlanetLodChunkUploader::releaseFrameUploads(PlanetLodTextureAtlas& atlas, uint32 frame_index)
	{
		atlas.releaseFrameUploads(frame_index);
	}

	void PlanetLodChunkUploader::uploadPendingChunks(PlanetRenderSystem& planet_system,
		PlanetLodTextureAtlas& atlas, VkCommandBuffer command_buffer, uint32 frame_index)
	{
		constexpr size_t chunk_sample_count = PlanetRenderSystem::chunk_texture_size
			* PlanetRenderSystem::chunk_texture_size * PlanetRenderSystem::chunk_texture_size;
		uint32 uploaded_chunk_count = 0;
		for(size_t slot = 0; slot < planet_system.lod_cache_entries.size()
			&& uploaded_chunk_count < PlanetRenderSystem::max_chunk_uploads_per_frame; ++slot)
		{
			PlanetRenderSystem::LodCacheEntry& entry = planet_system.lod_cache_entries[slot];
			if(entry.key.planet_id == 0 || entry.terrain_density.size() == 0)
			{
				continue;
			}
			if(entry.terrain_density.size() != chunk_sample_count || entry.fluid_density.size() != chunk_sample_count
				|| entry.materials.size() != chunk_sample_count || entry.gradient.size() != chunk_sample_count)
			{
				planet_system.removeLodCacheEntry(slot);
				continue;
			}
			const uint32 atlas_slot = static_cast<uint32>(slot);
			const uint32 x = (atlas_slot % PlanetRenderSystem::chunk_cache_slots_per_axis)
				* PlanetRenderSystem::chunk_texture_size;
			const uint32 y = ((atlas_slot / PlanetRenderSystem::chunk_cache_slots_per_axis)
				% PlanetRenderSystem::chunk_cache_slots_per_axis) * PlanetRenderSystem::chunk_texture_size;
			const uint32 z = (atlas_slot / (PlanetRenderSystem::chunk_cache_slots_per_axis
				* PlanetRenderSystem::chunk_cache_slots_per_axis)) * PlanetRenderSystem::chunk_texture_size;
			atlas.recordChunkUpload(command_buffer, frame_index, x, y, z, PlanetRenderSystem::chunk_texture_size,
				entry.terrain_density.data(), entry.fluid_density.data(), entry.materials.data(), entry.gradient.data(),
				entry.terrain_density.size());
			entry.terrain_density.resize(0);
			entry.fluid_density.resize(0);
			entry.materials.resize(0);
			entry.gradient.resize(0);
			++uploaded_chunk_count;
		}
		for(uint32 lod_index = 0; lod_index < PlanetRenderSystem::lod_count; ++lod_index)
		{
			PlanetRenderSystem::LodWindow& lod = planet_system.lod_windows[lod_index];
			if(!lod.replacement_upload_pending)
			{
				continue;
			}
			const int expected_lod = planet_system.sampled_base_lod + static_cast<int>(lod_index);
			if(lod.replacement_planet_id != planet_system.sampled_planet_id
				|| lod.replacement_lod_level != expected_lod
				|| lod.replacement_origin != PlanetRenderSystem::lodOrigin(expected_lod,
					planet_system.sampled_camera_position, PlanetRenderSystem::block_samples))
			{
				lod.replacement_upload_pending = false;
				lod.replacement_lod_level = -1;
				continue;
			}
			bool all_chunks_ready = true;
			bool cache_entry_missing = false;
			bool has_positive_density = false;
			int32 chunk_index = 0;
			int32 resolved_chunk_slots[27];
			for(uint32 chunk_z = 0; chunk_z < PlanetRenderSystem::blocks_per_axis; ++chunk_z)
			{
				for(uint32 chunk_y = 0; chunk_y < PlanetRenderSystem::blocks_per_axis; ++chunk_y)
				{
					for(uint32 chunk_x = 0; chunk_x < PlanetRenderSystem::blocks_per_axis; ++chunk_x, ++chunk_index)
					{
						const PlanetRenderSystem::LodCacheKey key = PlanetRenderSystem::makeChunkCacheKey(
							lod.replacement_planet_id, expected_lod, lod.replacement_origin,
							chunk_x, chunk_y, chunk_z);
						const auto found = planet_system.lod_cache_index.find(key);
						if(found == planet_system.lod_cache_index.end()
							|| planet_system.lod_cache_entries[found->second].terrain_revision
								!= lod.replacement_terrain_revision)
						{
							cache_entry_missing = true;
							all_chunks_ready = false;
							continue;
						}
						PlanetRenderSystem::LodCacheEntry& entry = planet_system.lod_cache_entries[found->second];
						all_chunks_ready &= entry.terrain_density.size() == 0;
						has_positive_density |= entry.has_positive_density;
						resolved_chunk_slots[chunk_index] = static_cast<int32>(found->second);
					}
				}
			}
			if(cache_entry_missing)
			{
				lod.replacement_upload_pending = false;
				lod.replacement_lod_level = -1;
				continue;
			}
			if(!all_chunks_ready)
			{
				continue;
			}
			std::memcpy(lod.chunk_cache_slots, resolved_chunk_slots, sizeof(resolved_chunk_slots));
			lod.origin = lod.replacement_origin;
			lod.lod_level = lod.replacement_lod_level;
			lod.planet_id = lod.replacement_planet_id;
			lod.terrain_revision = lod.replacement_terrain_revision;
			lod.has_positive_density = has_positive_density;
			lod.ready = true;
			lod.replacement_upload_pending = false;
		}
	}
}

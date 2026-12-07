#include <span>

#include <danikk_space_engine/render/planet_lod_chunk_uploader.h>
#include <danikk_space_engine/render/planet_lod_window_manager.h>

namespace danikk_space_engine
{
	void PlanetLodChunkUploader::releaseFrameUploads(PlanetLodTextureAtlas& atlas, uint32 frame_index)
	{
		atlas.releaseFrameUploads(frame_index);
	}

	void PlanetLodChunkUploader::uploadPendingChunks(PlanetLodWindowManager& lod_window_manager,
		PlanetLodTextureAtlas& atlas, PlanetId sampled_planet_id, int sampled_base_lod,
		const glm::dvec3& sampled_camera_position, VkCommandBuffer command_buffer, uint32 frame_index)
	{
		constexpr size_t chunk_sample_count = PlanetLodWindowManager::chunk_texture_size
			* PlanetLodWindowManager::chunk_texture_size * PlanetLodWindowManager::chunk_texture_size;
		uint32 uploaded_chunk_count = 0;
		for(size_t slot = 0; slot < lod_window_manager.getChunkUploadSlotCount()
			&& uploaded_chunk_count < PlanetLodWindowManager::max_chunk_uploads_per_frame; ++slot)
		{
			const PlanetLodChunkCache::Entry& entry = lod_window_manager.getChunkUploadEntry(slot);
			if(entry.key.planet_id == 0 || entry.terrain_density.size() == 0)
			{
				continue;
			}
			if(entry.terrain_density.size() != chunk_sample_count || entry.fluid_density.size() != chunk_sample_count
				|| entry.materials.size() != chunk_sample_count || entry.gradient.size() != chunk_sample_count)
			{
				lod_window_manager.removeChunk(slot);
				continue;
			}
			const uint32 atlas_slot = static_cast<uint32>(slot);
			const uint32 x = (atlas_slot % PlanetLodChunkCache::slots_per_axis)
				* PlanetLodWindowManager::chunk_texture_size;
			const uint32 y = ((atlas_slot / PlanetLodChunkCache::slots_per_axis)
				% PlanetLodChunkCache::slots_per_axis) * PlanetLodWindowManager::chunk_texture_size;
			const uint32 z = (atlas_slot / (PlanetLodChunkCache::slots_per_axis
				* PlanetLodChunkCache::slots_per_axis)) * PlanetLodWindowManager::chunk_texture_size;
			atlas.recordChunkUpload(command_buffer, frame_index, x, y, z, PlanetLodWindowManager::chunk_texture_size,
				entry.terrain_density.data(), entry.fluid_density.data(), entry.materials.data(), entry.gradient.data(),
				entry.terrain_density.size());
			lod_window_manager.markChunkUploaded(slot);
			++uploaded_chunk_count;
		}
		for(uint32 lod_index = 0; lod_index < PlanetLodWindowManager::lod_count; ++lod_index)
		{
			const PlanetLodWindowManager::Window& lod = lod_window_manager.getWindow(lod_index);
			if(!lod.replacement_upload_pending)
			{
				continue;
			}
			const int expected_lod = sampled_base_lod + static_cast<int>(lod_index);
			if(lod.replacement_planet_id != sampled_planet_id || lod.replacement_lod_level != expected_lod
				|| lod.replacement_origin != PlanetLodWindowManager::lodOrigin(expected_lod,
					sampled_camera_position, PlanetLodWindowManager::block_samples))
			{
				lod_window_manager.cancelReplacementUpload(lod_index);
				continue;
			}
			bool all_chunks_ready = true;
			bool cache_entry_missing = false;
			bool has_positive_density = false;
			int32 chunk_index = 0;
			int32 resolved_chunk_slots[27];
			for(uint32 chunk_z = 0; chunk_z < PlanetLodWindowManager::blocks_per_axis; ++chunk_z)
			{
				for(uint32 chunk_y = 0; chunk_y < PlanetLodWindowManager::blocks_per_axis; ++chunk_y)
				{
					for(uint32 chunk_x = 0; chunk_x < PlanetLodWindowManager::blocks_per_axis; ++chunk_x, ++chunk_index)
					{
						const PlanetLodChunkCache::Key key = PlanetLodWindowManager::makeChunkCacheKey(
							lod.replacement_planet_id, expected_lod, lod.replacement_origin,
							chunk_x, chunk_y, chunk_z);
						const int32 cache_slot = lod_window_manager.findChunk(key);
						if(cache_slot < 0 || lod_window_manager.getChunkUploadEntry(cache_slot).terrain_revision
							!= lod.replacement_terrain_revision)
						{
							cache_entry_missing = true;
							all_chunks_ready = false;
							continue;
						}
						const PlanetLodChunkCache::Entry& entry = lod_window_manager.getChunkUploadEntry(cache_slot);
						all_chunks_ready &= entry.terrain_density.size() == 0;
						has_positive_density |= entry.has_positive_density;
						resolved_chunk_slots[chunk_index] = cache_slot;
					}
				}
			}
			if(cache_entry_missing)
			{
				lod_window_manager.cancelReplacementUpload(lod_index);
				continue;
			}
			if(!all_chunks_ready)
			{
				continue;
			}
			lod_window_manager.completeReplacementUpload(lod_index,
				std::span<const int32>(resolved_chunk_slots), has_positive_density);
		}
	}
}

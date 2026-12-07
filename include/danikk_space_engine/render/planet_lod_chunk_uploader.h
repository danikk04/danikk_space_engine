#pragma once

#include <danikk_space_engine/id.h>
#include <danikk_space_engine/render/planet_lod_texture_atlas.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	class PlanetLodWindowManager;

	/// @brief Uploads generated LOD chunks and promotes complete replacement windows.
	class PlanetLodChunkUploader
	{
	public:
		static void releaseFrameUploads(PlanetLodTextureAtlas& atlas, uint32 frame_index);
		static void uploadPendingChunks(PlanetLodWindowManager& lod_window_manager, PlanetLodTextureAtlas& atlas,
			PlanetId sampled_planet_id, int sampled_base_lod, const glm::dvec3& sampled_camera_position,
			VkCommandBuffer command_buffer, uint32 frame_index);
	};
}

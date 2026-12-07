#pragma once

#include <danikk_space_engine/render/planet_lod_texture_atlas.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	class PlanetRenderSystem;

	/// @brief Uploads generated LOD chunks and promotes complete replacement windows.
	class PlanetLodChunkUploader
	{
	public:
		static void releaseFrameUploads(PlanetLodTextureAtlas& atlas, uint32 frame_index);
		static void uploadPendingChunks(PlanetRenderSystem& planet_system, PlanetLodTextureAtlas& atlas,
			VkCommandBuffer command_buffer, uint32 frame_index);
	};
}

#pragma once

#include <cstddef>

#include <danikk_space_engine/vulkan/texture_3d.h>
#include <vulkan/vulkan.h>

namespace danikk_space_engine
{
	/// @brief Owns the GPU texture atlases used to sample planet LOD chunks.
	class PlanetLodTextureAtlas
	{
		Texture3D terrain_density_texture; ///< Atlas of signed terrain density samples.
		Texture3D fluid_density_texture; ///< Atlas of fluid density samples kept separate from terrain.
		Texture3D material_texture; ///< Atlas of material IDs associated with terrain samples.
		Texture3D gradient_texture; ///< Atlas of precomputed terrain-density gradients.

	public:
		void init(uint32 atlas_edge);
		void shutdown();
		void releaseFrameUploads(uint32 frame_index);
		void recordChunkUpload(VkCommandBuffer command_buffer, uint32 frame_index, uint32 x, uint32 y, uint32 z,
			uint32 chunk_edge, const float* terrain_density, const float* fluid_density, const uint8* materials,
			const glm::vec4* gradient, size_t sample_count);
		const Texture3D& getTerrainDensityTexture() const;
		const Texture3D& getFluidDensityTexture() const;
		const Texture3D& getMaterialTexture() const;
		const Texture3D& getGradientTexture() const;
	};
}

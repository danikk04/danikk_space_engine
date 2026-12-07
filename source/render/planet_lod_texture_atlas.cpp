#include <danikk_space_engine/render/planet_lod_texture_atlas.h>

namespace danikk_space_engine
{
	void PlanetLodTextureAtlas::init(uint32 atlas_edge)
	{
		terrain_density_texture.init(atlas_edge, atlas_edge, atlas_edge, VK_FORMAT_R32_SFLOAT, VK_FILTER_LINEAR);
		fluid_density_texture.init(atlas_edge, atlas_edge, atlas_edge, VK_FORMAT_R32_SFLOAT, VK_FILTER_LINEAR);
		material_texture.init(atlas_edge, atlas_edge, atlas_edge, VK_FORMAT_R8_UINT, VK_FILTER_NEAREST);
		gradient_texture.init(atlas_edge, atlas_edge, atlas_edge, VK_FORMAT_R32G32B32A32_SFLOAT, VK_FILTER_LINEAR);
	}

	void PlanetLodTextureAtlas::shutdown()
	{
		terrain_density_texture.shutdown();
		fluid_density_texture.shutdown();
		material_texture.shutdown();
		gradient_texture.shutdown();
	}

	void PlanetLodTextureAtlas::releaseFrameUploads(uint32 frame_index)
	{
		terrain_density_texture.releaseFrameUploads(frame_index);
		fluid_density_texture.releaseFrameUploads(frame_index);
		material_texture.releaseFrameUploads(frame_index);
		gradient_texture.releaseFrameUploads(frame_index);
	}

	void PlanetLodTextureAtlas::recordChunkUpload(VkCommandBuffer command_buffer, uint32 frame_index, uint32 x, uint32 y,
		uint32 z, uint32 chunk_edge, const float* terrain_density, const float* fluid_density, const uint8* materials,
		const glm::vec4* gradient, size_t sample_count)
	{
		terrain_density_texture.recordUploadRegion(command_buffer, frame_index, x, y, z, chunk_edge, chunk_edge,
			chunk_edge, terrain_density, sample_count * sizeof(float));
		fluid_density_texture.recordUploadRegion(command_buffer, frame_index, x, y, z, chunk_edge, chunk_edge,
			chunk_edge, fluid_density, sample_count * sizeof(float));
		material_texture.recordUploadRegion(command_buffer, frame_index, x, y, z, chunk_edge, chunk_edge,
			chunk_edge, materials, sample_count * sizeof(uint8));
		gradient_texture.recordUploadRegion(command_buffer, frame_index, x, y, z, chunk_edge, chunk_edge,
			chunk_edge, gradient, sample_count * sizeof(glm::vec4));
	}

	const Texture3D& PlanetLodTextureAtlas::getTerrainDensityTexture() const
	{
		return terrain_density_texture;
	}

	const Texture3D& PlanetLodTextureAtlas::getFluidDensityTexture() const
	{
		return fluid_density_texture;
	}

	const Texture3D& PlanetLodTextureAtlas::getMaterialTexture() const
	{
		return material_texture;
	}

	const Texture3D& PlanetLodTextureAtlas::getGradientTexture() const
	{
		return gradient_texture;
	}
}

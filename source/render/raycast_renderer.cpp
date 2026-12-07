#include <span>

#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/render/planet_lod_chunk_uploader.h>
#include <danikk_space_engine/render/planet_lod_window_manager.h>
#include <danikk_space_engine/render/planet_render_selector.h>
#include <danikk_space_engine/render/raycast_renderer.h>
#include <danikk_space_engine/systems/camera/camera.h>

namespace danikk_space_engine
{
	RaycastRenderer& getRaycastRenderer()
	{
		static RaycastRenderer renderer;
		return renderer;
	}

	void RaycastRenderer::init()
	{
		if(raycast_pass.isInitialized())
		{
			formatFatalError("RaycastRenderer is already initialized");
		}
		const uint32 atlas_edge = PlanetLodChunkCache::slots_per_axis
			* PlanetLodWindowManager::chunk_texture_size;
		lod_texture_atlas.init(atlas_edge);
		frame_resources.init();
		raycast_pass.init(frame_resources.getLayout());
		texture_lod_level_compute_pass.init(frame_resources.getLayout());
	}

	void RaycastRenderer::shutdown()
	{
		raycast_pass.shutdown();
		texture_lod_level_compute_pass.shutdown();
		frame_resources.shutdown();
		lod_texture_atlas.shutdown();
	}

	void RaycastRenderer::prepareFrame(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index)
	{
		PlanetRenderSelector& planet_selector = getPlanetRenderSelector();
		PlanetLodWindowManager& lod_window_manager = getPlanetLodWindowManager();
		PlanetLodChunkUploader::releaseFrameUploads(lod_texture_atlas, frame_index);
		PlanetLodChunkUploader::uploadPendingChunks(lod_window_manager, lod_texture_atlas,
			planet_selector.getSampledPlanetId(), planet_selector.getSampledBaseLod(),
			planet_selector.getSampledCameraPosition(), command_buffer, frame_index);
		if(raycast_pass.ensureTarget(extent))
		{
			frame_resources.updateTargetDescriptors(raycast_pass.getTargetSampler(), raycast_pass.getTargetView());
		}
		const bool has_ready_lod = lod_window_manager.hasReadyWindow(
			planet_selector.getSampledPlanetId(), planet_selector.getSampledBaseLod());
		const bool should_raycast = planet_selector.hasRenderTarget()
			&& planet_selector.getSampledPlanetId() != 0 && has_ready_lod;
		if(should_raycast)
		{
			const VkExtent2D& target_extent = raycast_pass.getTargetExtent();
			PlanetRenderUniforms uniforms{};
			int32 chunk_cache_slots[PlanetLodWindowManager::lod_count * 27];
			uint32 collision_mask_words[PlanetLodChunkCache::capacity
				* PlanetLodChunkCache::CollisionMask::word_count];
			RaycastUniformLoader::load(planet_selector, lod_window_manager, extent.width, extent.height,
				target_extent.width, target_extent.height, uniforms,
				std::span<int32>(chunk_cache_slots, PlanetLodWindowManager::lod_count * 27));
			lod_window_manager.copyCollisionMasks(std::span<uint32>(collision_mask_words));
			frame_resources.uploadFrameData(frame_index, uniforms,
				std::span<const int32>(chunk_cache_slots, PlanetLodWindowManager::lod_count * 27),
				std::span<const uint32>(collision_mask_words));
			frame_resources.updateFrameDescriptors(frame_index, lod_texture_atlas,
				raycast_pass.getTargetSampler(), raycast_pass.getTargetView());
		}
		const VkDescriptorSet descriptor_set = frame_resources.getSet(frame_index);
		raycast_pass.record(command_buffer, descriptor_set, should_raycast);
		if(raycast_pass.isInitialized() && should_raycast)
		{
			texture_lod_level_compute_pass.record(command_buffer, descriptor_set,
				frame_resources.getTextureLodLevelBuffer(frame_index));
		}
	}

	void RaycastRenderer::releasePipeline()
	{
		raycast_pass.releasePipeline();
		texture_lod_level_compute_pass.releasePipeline();
	}

	void RaycastRenderer::rebuildPipeline()
	{
		raycast_pass.rebuildPipeline(frame_resources.getLayout());
		texture_lod_level_compute_pass.rebuildPipeline(frame_resources.getLayout());
	}

	bool RaycastRenderer::isInitialized() const
	{
		return raycast_pass.isInitialized();
	}

	VkImageView RaycastRenderer::getTargetView() const
	{
		return raycast_pass.getTargetView();
	}

	VkDescriptorSetLayout RaycastRenderer::getDescriptorLayout() const
	{
		return frame_resources.getLayout();
	}

	VkDescriptorSet RaycastRenderer::getFrameDescriptorSet(uint32 frame_index) const
	{
		return frame_resources.getSet(frame_index);
	}

	const Shader& RaycastRenderer::getVertexShader() const
	{
		return raycast_pass.getVertexShader();
	}
}

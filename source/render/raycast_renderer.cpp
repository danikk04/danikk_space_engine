#include <span>

#include <danikk_space_engine/core/error.h>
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
		frame_resources.init();
		raycast_pass.init(frame_resources.getLayout());
		texture_lod_level_compute_pass.init(frame_resources.getLayout());
	}

	void RaycastRenderer::shutdown()
	{
		raycast_pass.shutdown();
		texture_lod_level_compute_pass.shutdown();
		frame_resources.shutdown();
	}

	void RaycastRenderer::prepareFrame(VkCommandBuffer command_buffer, const VkExtent2D& extent, uint32 frame_index)
	{
		PlanetRenderSelector& planet_selector = getPlanetRenderSelector();
		const auto bvh = getPlanetLodWindowManager().getBvhSnapshot();
		if(raycast_pass.ensureTarget(extent))
		{
			frame_resources.updateTargetDescriptors(raycast_pass.getTargetSampler(), raycast_pass.getTargetView());
		}
		const bool should_raycast = planet_selector.hasRenderTarget()
			&& bvh && bvh->root_index >= 0 && bvh->planet_id == planet_selector.getSampledPlanetId();
		if(should_raycast)
		{
			const VkExtent2D& target_extent = raycast_pass.getTargetExtent();
			PlanetRenderUniforms uniforms{};
			RaycastUniformLoader::load(planet_selector, extent.width, extent.height,
				target_extent.width, target_extent.height, bvh->root_index,
				glm::vec3(planet_selector.getSampledCameraPosition() - bvh->anchor), uniforms);
			uniforms.base_lod = bvh->base_lod;
			static_assert(std::size(uniforms.lod_window_coverage) == PlanetLodWindowManager::lod_count);
			for(uint32 index = 0; index < PlanetLodWindowManager::lod_count; ++index)
			{
				uniforms.lod_window_coverage[index] = bvh->window_coverage[index];
			}
			frame_resources.uploadFrameData(frame_index, uniforms,
				std::span<const PlanetBvhNode>(bvh->nodes.begin(), bvh->nodes.size()), bvh->revision);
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

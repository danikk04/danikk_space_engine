#pragma once

#include <danikk_engine/mesh.h>
#include <danikk_engine/shader.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/systems/planet/edit.h>

namespace danikk_space_engine
{
	class World;

	/** @brief Draws a local window of the planet's density field directly on the GPU. */
	class ScalarFieldPlanetRenderSystem
	{
	public:
		explicit ScalarFieldPlanetRenderSystem(World& world);
		void init();
		void tick();
		void render();
		void shutdown();
		void markTerrainDirty(PlanetId planet_id, const PlanetTerrainDirtyRegion& region);
		void forgetPlanet(PlanetId planet_id);

	private:
		World& world;
		Shader raycast_shader;
		Shader terrain_composite_shader;
		Mesh fullscreen_mesh;
		uint32 density_texture = 0;
		uint32 material_texture = 0;
		uint32 terrain_framebuffer = 0;
		uint32 terrain_color_texture = 0;
		uint32 terrain_depth_texture = 0;
		glm::ivec2 terrain_framebuffer_size = glm::ivec2(0);
		PlanetId sampled_planet_id = 0;
		glm::ivec3 window_minimum_chunk = glm::ivec3(0);
		uint64 sampled_terrain_revision = 0;
		DynamicArray<PlanetTerrainDirtyRegion> pending_dirty_regions;

		void resetWindow();
		void resizeTerrainFramebuffer(const glm::ivec2& size);
		void releaseTerrainFramebuffer();
		void uploadChunk(PlanetId planet_id, const glm::ivec3& chunk, const glm::ivec3& first_sample, const glm::ivec3& last_sample);
	};
}

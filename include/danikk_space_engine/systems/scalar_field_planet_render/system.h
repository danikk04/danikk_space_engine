#pragma once

#include <danikk_engine/mesh.h>
#include <danikk_engine/shader.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/systems/planet/edit.h>

namespace danikk_space_engine
{
	class World;
	class PlanetSystem;

	/** @brief Draws nested windows of the planet's density field directly on the GPU. */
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
		static constexpr int maximum_lod_count = 32;

		struct LodWindow
		{
			glm::dvec3 center = glm::dvec3(0.0);
			DynamicArray<uint16> density;
			DynamicArray<uint8> materials;
			int density_state = 0;
		};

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
		Array<LodWindow, maximum_lod_count> lod_windows{LodWindow{}, maximum_lod_count};
		uint64 sampled_terrain_revision = 0;
		DynamicArray<PlanetTerrainDirtyRegion> pending_dirty_regions;

		void resetWindow();
		void resizeTerrainFramebuffer(const glm::ivec2& size);
		void releaseTerrainFramebuffer();
		void refreshLod(const PlanetSystem& planets, PlanetId planet_id, int lod, const glm::dvec3& center, bool rebuild);
	};
}

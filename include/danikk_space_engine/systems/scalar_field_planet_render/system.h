#pragma once

#include <danikk_engine/mesh.h>
#include <danikk_engine/shader.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/systems/planet/edit.h>

namespace danikk_space_engine
{
	class World;
	class PlanetSystem;

	/** @brief Raycasts local density windows and a cached global density field. */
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
		static constexpr int maximum_lod_count = 16;

		struct LodWindow
		{
			glm::dvec3 center = glm::dvec3(0.0);
			DynamicArray<uint16> density;
			DynamicArray<uint8> materials;
			int density_state = 0;
		};

		World& world;
		Shader terrain_raycast_shaders[2];
		Shader terrain_composite_shader;
		Mesh fullscreen_mesh;
		// Each pair holds the field and material textures. Slot zero holds the local atlases.
		// Slots 1 to 64 match PlanetSystem's planet IDs.
		Array<glm::uvec2, 65> terrain_textures;
		uint32 terrain_framebuffers[2] = {};
		uint32 terrain_color_textures[2] = {};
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

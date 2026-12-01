#pragma once

#include <danikk_engine/mesh.h>
#include <danikk_engine/shader.h>
#include <danikk_space_engine/default.h>
#include <danikk_space_engine/systems/planet/edit.h>
#include <danikk_framework/thread.h>

namespace danikk_space_engine
{
	class World;
	class PlanetSystem;
	struct PlanetData;

	/** @brief Raycasts local density windows stored in 3D texture atlases. */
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
		void waitForPlanetGeneration(PlanetId planet_id);

	private:
		static constexpr int maximum_lod_count = 16;
		static constexpr int active_lod_count = 8;

		struct LodWindow
		{
			glm::dvec3 center = glm::dvec3(0.0);
			DynamicArray<uint16> density;
			DynamicArray<uint8> materials;
			int density_state = 0;
		};

		struct LodGenerationJob
		{
			danikk_framework::Task task;
			bool is_active = false;
			PlanetId planet_id = 0;
			int lod_index = -1;
			int base_lod_level = 0;
			glm::dvec3 center = glm::dvec3(0.0);
			glm::dmat3 terrain_basis = glm::dmat3(1.0);
			double step = 1.0;
			uint64 terrain_revision = 0;
			const PlanetData* planet = nullptr;
			DynamicArray<uint16> density;
			DynamicArray<uint8> materials;
			DynamicArray<uint16> gradient;
			int density_state = 0;
		};

		World& world;
		Shader terrain_raycast_shaders[3];
		Shader terrain_composite_shader;
		Mesh fullscreen_mesh;
		glm::uvec2 local_terrain_textures = glm::uvec2(0);
		uint32 local_gradient_texture = 0;
		uint32 terrain_framebuffers[2] = {};
		uint32 terrain_color_textures[2] = {};
		uint32 terrain_depth_texture = 0;
		glm::ivec2 terrain_framebuffer_size = glm::ivec2(0);
		PlanetId sampled_planet_id = 0;
		glm::dmat3 terrain_basis = glm::dmat3(1.0);
		Array<LodWindow, maximum_lod_count> lod_windows{LodWindow{}, maximum_lod_count};
		Array<LodGenerationJob, active_lod_count> lod_generation_jobs{LodGenerationJob{}, active_lod_count};
		uint64 sampled_terrain_revision = 0;
		int sampled_lod_base_level = -1;
		DynamicArray<PlanetTerrainDirtyRegion> pending_dirty_regions;

		void resetWindow();
		void resizeTerrainFramebuffer(const glm::ivec2& size);
		void releaseTerrainFramebuffer();
		void pollLodGenerationJobs(const PlanetData& planet);
		void scheduleLodGeneration(const PlanetData& planet, int lod, int base_lod_level, const glm::dvec3& center);
		static void generateLod(void* argument);
	};
}

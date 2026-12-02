#pragma once

#include <danikk_space_engine/render/dynamic_mesh.h>
#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	class World;

	/** @brief Builds and draws a single mesh for the active bullet tracers. */
	class BulletRenderSystem
	{
	public:
		explicit BulletRenderSystem(World& world);
		void init() {}
		void shutdown();
		void render();

	private:
		World& world;
		DynamicMesh<DefaultVertex> tracer_geometry;
		Mesh tracer_mesh;
	};
}

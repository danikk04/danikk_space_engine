#pragma once

#include <danikk_engine/dynamic_mesh.h>
#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	class World;

	/** @brief Builds and draws a single mesh for the active bullet tracers. */
	class BulletRenderSystem
	{
	public:
		explicit BulletRenderSystem(World& world);
		void render();
		void deinit();

	private:
		World& world;
		DynamicMesh<DefaultVertex> tracer_geometry;
		Mesh tracer_mesh;
	};
}

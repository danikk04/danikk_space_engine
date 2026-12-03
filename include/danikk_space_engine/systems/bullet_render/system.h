#pragma once

#include <danikk_space_engine/render/dynamic_mesh.h>
#include <danikk_space_engine/default.h>

namespace danikk_space_engine
{
	/** @brief Builds and draws a single mesh for the active bullet tracers. */
	class BulletRenderSystem
	{
	public:
		BulletRenderSystem() = default;
		void init() {}
		void shutdown();
		void render();

	private:
		DynamicMesh<DefaultVertex> tracer_geometry;
		Mesh tracer_mesh;
	};

	BulletRenderSystem& getBulletRenderSystem();
}

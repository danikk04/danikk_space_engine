#pragma once

namespace danikk_space_engine
{
	/** @brief Placeholder for Vulkan bullet tracer rendering from simulation bullet state. */
	class BulletRenderSystem
	{
	public:
		BulletRenderSystem() = default;
		void init() {}
		void shutdown();
		void render();

	private:
	};

	BulletRenderSystem& getBulletRenderSystem();
}

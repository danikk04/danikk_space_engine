#pragma once

namespace danikk_space_engine
{
	/** @brief Placeholder for Vulkan human rendering from simulation pose and skin data. */
	class HumanRenderSystem
	{
	public:
		HumanRenderSystem() = default;
		void init();
		void shutdown();
		void render();
	};

	HumanRenderSystem& getHumanRenderSystem();
}

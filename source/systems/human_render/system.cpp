#include <danikk_space_engine/systems/human_render/system.h>

namespace danikk_space_engine
{
	void HumanRenderSystem::init()
	{
		// Vulkan human pipelines and skin resources will be initialized here.
	}

	void HumanRenderSystem::shutdown()
	{
		// Vulkan human resources will be released here.
	}

	void HumanRenderSystem::render()
	{
		// Vulkan human rendering will consume poses, equipment, and Minecraft skin data.
	}

	HumanRenderSystem& getHumanRenderSystem() { static HumanRenderSystem system; return system; }
}

#include <danikk_space_engine/systems/bullet_render/system.h>

namespace danikk_space_engine
{
	void BulletRenderSystem::render()
	{
		// Vulkan bullet rendering will build tracer geometry from active BulletData.
	}

	void BulletRenderSystem::shutdown()
	{
		// Vulkan bullet buffers will be released here after their owning device is shut down.
	}

	BulletRenderSystem& getBulletRenderSystem() { static BulletRenderSystem system; return system; }
}

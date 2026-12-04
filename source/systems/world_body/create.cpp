#include <danikk_space_engine/systems/world_body/system.h>

namespace danikk_space_engine
{
	/** @copydoc WorldBodySystem::createWorldBody */
	WorldBodyId WorldBodySystem::createWorldBody()
	{
		const size_t index = world_bodies.emplace();
		if(index >= UINT32_MAX)
		{
			formatFatalError("WorldBody ID space exhausted");
		}
		return static_cast<WorldBodyId>(index);
	}
}

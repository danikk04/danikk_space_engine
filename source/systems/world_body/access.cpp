#include <danikk_space_engine/systems/world_body/system.h>

namespace danikk_space_engine
{
	bool WorldBodySystem::isWorldBodyActive(WorldBodyId id) const { return world_bodies.isOccupied(id); }

	WorldBodyId WorldBodySystem::findActiveWorldBodyId(WorldBodyId first_id) const
	{
		return static_cast<WorldBodyId>(world_bodies.findOccupiedFrom(first_id));
	}

	WorldBody& WorldBodySystem::getWorldBody(WorldBodyId id)
	{
		return const_cast<WorldBody&>(static_cast<const WorldBodySystem&>(*this).getWorldBody(id));
	}

	const WorldBody& WorldBodySystem::getWorldBody(WorldBodyId id) const
	{
		const WorldBody* body = world_bodies.get(id);
		if(body == nullptr)
		{
			formatFatalError("Invalid world body ID %", id);
		}
		return *body;
	}

	size_t WorldBodySystem::getWorldBodySlotCount() const { return world_bodies.slotCount(); }

	WorldBodySystem& getWorldBodySystem() { static WorldBodySystem system; return system; }
}

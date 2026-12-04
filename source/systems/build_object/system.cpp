#include <danikk_space_engine/systems/build_object/system.h>

#include <danikk_framework/log.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/build_part/system.h>

namespace danikk_space_engine
{
	void BuildObjectSystem::init()
	{
		danikk_framework::formatLogInfo("Init BuildObjectSystem");
	}

	void BuildObjectSystem::shutdown()
	{
		for(size_t index = build_objects.findOccupiedFrom(0); index != build_objects.invalid_index; index = build_objects.findOccupiedFrom(index + 1))
		{
			destroyBuildObject(static_cast<BuildObjectId>(index));
		}
		build_objects = {};
		world_body_to_build_object = DynamicArray<BuildObjectId>();
		danikk_framework::formatLogInfo("Shutdown BuildObjectSystem");
	}

	BuildObjectId BuildObjectSystem::createBuildObject(WorldBodyId world_body_id)
	{
		if(!getWorldBodySystem().isWorldBodyActive(world_body_id))
			danikk_space_engine::formatFatalError("Cannot attach a BuildObject to inactive WorldBody %", world_body_id);
		while(world_body_to_build_object.size() <= world_body_id)
			world_body_to_build_object.push(static_cast<BuildObjectId>(-1));
		if(world_body_to_build_object[world_body_id] != static_cast<BuildObjectId>(-1))
			danikk_space_engine::formatFatalError("WorldBody % already has a BuildObject", world_body_id);
		const size_t index = build_objects.emplace();
		if(index >= UINT32_MAX)
		{
			formatFatalError("BuildObject ID space exhausted");
		}
		const BuildObjectId id = static_cast<BuildObjectId>(index);
		BuildObject& object = build_objects[id];
		object.world_body_id = world_body_id;
		world_body_to_build_object[world_body_id] = id;
		return id;
	}

	void BuildObjectSystem::destroyBuildObject(BuildObjectId id)
	{
		if(!build_objects.isOccupied(id)) return;
		BuildObject& object = build_objects[id];
		getBuildPartSystem().destroyBuildPartsForObject(id);
		const WorldBodyId body_id = object.world_body_id;
		if(body_id < world_body_to_build_object.size()
			&& world_body_to_build_object[body_id] == id)
			world_body_to_build_object[body_id] = static_cast<BuildObjectId>(-1);
		build_objects.erase(id);
	}

	void BuildObjectSystem::destroyBuildObjectForWorldBody(WorldBodyId world_body_id)
	{
		const BuildObjectId id = findBuildObjectId(world_body_id);
		if(id != static_cast<BuildObjectId>(-1)) destroyBuildObject(id);
	}

	bool BuildObjectSystem::hasBuildObject(WorldBodyId world_body_id) const
	{
		return findBuildObjectId(world_body_id) != static_cast<BuildObjectId>(-1);
	}

	BuildObjectId BuildObjectSystem::findBuildObjectId(WorldBodyId world_body_id) const
	{
		if(world_body_id >= world_body_to_build_object.size()) return static_cast<BuildObjectId>(-1);
		const BuildObjectId id = world_body_to_build_object[world_body_id];
		return build_objects.isOccupied(id) ? id : static_cast<BuildObjectId>(-1);
	}

	bool BuildObjectSystem::isBuildObjectActive(BuildObjectId id) const { return build_objects.isOccupied(id); }

	BuildObject& BuildObjectSystem::getBuildObject(BuildObjectId id)
	{
		if(!build_objects.isOccupied(id)) danikk_space_engine::formatFatalError("Invalid BuildObject ID %", id);
		return build_objects[id];
	}

	const BuildObject& BuildObjectSystem::getBuildObject(BuildObjectId id) const
	{
		if(!build_objects.isOccupied(id)) danikk_space_engine::formatFatalError("Invalid BuildObject ID %", id);
		return build_objects[id];
	}

	BuildObjectId BuildObjectSystem::findActiveBuildObjectId(BuildObjectId first_id) const
	{
		return static_cast<BuildObjectId>(build_objects.findOccupiedFrom(first_id));
	}

	void BuildObjectSystem::render()
	{
		// Vulkan construction geometry will be rebuilt and drawn from BuildPart state.
	}

	BuildObjectSystem& getBuildObjectSystem() { static BuildObjectSystem system; return system; }
}

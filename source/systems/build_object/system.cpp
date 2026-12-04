#include <danikk_space_engine/systems/build_object/system.h>

#include <danikk_framework/log.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/build_part/system.h>
#include <danikk_space_engine/systems/build_part_mesh_generator/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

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
		if(object.detail_mesh.mesh != nullptr)
		{
			destroyMeshRenderData(object.detail_mesh);
		}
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
		BuildPartMeshGenerator::rebuildNearestDirtyMesh();
		const CameraSystem& camera = getCameraSystem();
		const glm::dvec3 camera_position = camera.getWorldPosition();
		getStaticAssetCollection().base3d_shader.use();
		camera.applyProjection();
		camera.applyViewMatrix();
		for(BuildObjectId object_id = findActiveBuildObjectId(); object_id != UINT32_MAX;
			object_id = findActiveBuildObjectId(object_id + 1))
		{
			const BuildObject& object = getBuildObject(object_id);
			const WorldBodyId body_id = object.world_body_id;
			if(!getWorldBodySystem().isWorldBodyActive(body_id)) continue;
			const WorldBody& body = getWorldBodySystem().getWorldBody(body_id);
			if(glm::length(body.position - camera_position) > 10000.0) continue;
			if(object.detail_mesh.mesh == nullptr) continue;

			const glm::dvec3 relative_position = body.position
				+ body.rotation * object.detail_mesh_position - camera_position;
			mat4 rotation(1.0f);
			rotation[0] = vec4(vec3(body.rotation * glm::dvec3(1.0, 0.0, 0.0)), 0.0f);
			rotation[1] = vec4(vec3(body.rotation * glm::dvec3(0.0, 1.0, 0.0)), 0.0f);
			rotation[2] = vec4(vec3(body.rotation * glm::dvec3(0.0, 0.0, 1.0)), 0.0f);
			drawMeshRenderData(object.detail_mesh,
				glm::translate(mat4(1.0f), vec3(relative_position)) * rotation);
		}
	}

	BuildObjectSystem& getBuildObjectSystem() { static BuildObjectSystem system; return system; }
}

#include <danikk_space_engine/systems/build_part/system.h>

#include <danikk_framework/log.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/systems/build_object/system.h>
#include <danikk_space_engine/systems/build_object/data.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/geometry/build_part.h>

namespace danikk_space_engine
{
	void BuildPartSystem::init()
	{
		danikk_framework::formatLogInfo("Init BuildPartSystem");
	}

	void BuildPartSystem::shutdown()
	{
		for(size_t index = build_parts.findOccupiedFrom(0); index != build_parts.invalid_index; index = build_parts.findOccupiedFrom(index + 1))
		{
			destroyBuildPart(static_cast<BuildPartId>(index));
		}
		build_parts = {};
		danikk_framework::formatLogInfo("Shutdown BuildPartSystem");
	}

	BuildPartId BuildPartSystem::createBuildPart(BuildObjectId build_object_id,
		BuildPartShape shape, const glm::dvec3& body_local_position,
		const mat4& rotation, const vec3& size)
	{
		if(!getBuildObjectSystem().isBuildObjectActive(build_object_id))
			danikk_space_engine::formatFatalError("Cannot attach a BuildPart to inactive BuildObject %", build_object_id);
		const size_t index = build_parts.emplace();
		if(index >= UINT32_MAX)
		{
			formatFatalError("BuildPart ID space exhausted");
		}
		const BuildPartId id = static_cast<BuildPartId>(index);
		BuildPart& part = build_parts[id];
		part.build_object_id = build_object_id;
		part.shape = shape;
		part.body_local_position = body_local_position;
		part.rotation = rotation;
		part.size = size;
		BuildObject& object = getBuildObjectSystem().getBuildObject(build_object_id);
		object.build_part_ids.push(id);
		object.detail_mesh_dirty = true;
		return id;
	}

	void BuildPartSystem::updateBuildPart(BuildPartId id, BuildPartShape shape,
		const glm::dvec3& body_local_position, const mat4& rotation, const vec3& size,
		float construction_progress)
	{
		if(!build_parts.isOccupied(id)) danikk_space_engine::formatFatalError("Invalid BuildPart ID %", id);
		BuildPart& part = build_parts[id];
		if(!getBuildObjectSystem().isBuildObjectActive(part.build_object_id))
			danikk_space_engine::formatFatalError("BuildPart % references an inactive BuildObject", id);
		part.shape = shape;
		part.body_local_position = body_local_position;
		part.rotation = rotation;
		part.size = size;
		part.construction_progress = construction_progress;
		BuildObject& object = getBuildObjectSystem().getBuildObject(part.build_object_id);
		if(getWorldBodySystem().isWorldBodyActive(object.world_body_id))
		{
			WorldBody& body = getWorldBodySystem().getWorldBody(object.world_body_id);
			double shape_radius = 0.0;
			for(const vec3& vertex : getBuildPartGeometry(shape).positions)
				shape_radius = glm::max(shape_radius, static_cast<double>(glm::length(
					rotation * vec4(vertex * size, 0.0f))));
			body.collision_radius = glm::max(body.collision_radius,
				glm::length(body_local_position) + shape_radius);
		}
		object.detail_mesh_dirty = true;
	}

	void BuildPartSystem::destroyBuildPart(BuildPartId id)
	{
		if(!build_parts.isOccupied(id)) return;
		const BuildObjectId object_id = build_parts[id].build_object_id;
		if(getBuildObjectSystem().isBuildObjectActive(object_id))
		{
			BuildObject& object = getBuildObjectSystem().getBuildObject(object_id);
			for(size_t index = 0; index < object.build_part_ids.size(); ++index)
			{
				if(object.build_part_ids[index] != id) continue;
				for(size_t move = index + 1; move < object.build_part_ids.size(); ++move)
					object.build_part_ids[move - 1] = object.build_part_ids[move];
				object.build_part_ids.resize(object.build_part_ids.size() - 1);
				object.detail_mesh_dirty = true;
				break;
			}
		}
		build_parts.erase(id);
	}

	void BuildPartSystem::destroyBuildPartsForObject(BuildObjectId build_object_id)
	{
		if(!getBuildObjectSystem().isBuildObjectActive(build_object_id)) return;
		BuildObject& object = getBuildObjectSystem().getBuildObject(build_object_id);
		while(object.build_part_ids.size() > 0)
			destroyBuildPart(object.build_part_ids[object.build_part_ids.size() - 1]);
	}

	bool BuildPartSystem::isBuildPartActive(BuildPartId id) const { return build_parts.isOccupied(id); }

	const BuildPart& BuildPartSystem::getBuildPart(BuildPartId id) const
	{
		if(!build_parts.isOccupied(id)) danikk_space_engine::formatFatalError("Invalid BuildPart ID %", id);
		return build_parts[id];
	}


	BuildPartSystem& getBuildPartSystem() { static BuildPartSystem system; return system; }
}

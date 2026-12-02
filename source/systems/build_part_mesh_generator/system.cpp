#include <limits>

#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/geometry/build_part.h>
#include <danikk_space_engine/material.h>
#include <danikk_space_engine/systems/build_object/system.h>
#include <danikk_space_engine/systems/build_part/system.h>
#include <danikk_space_engine/systems/build_part_mesh_generator/system.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	void BuildPartMeshGenerator::rebuildNearestDirtyMesh(World& world)
	{
		PROFILER_WATCH();
		BuildObjectSystem& objects = world.getBuildObjectSystem();
		const WorldBodySystem& bodies = world.getWorldBodySystem();
		const glm::dvec3 camera_position = world.getCameraSystem().getWorldPosition();
		BuildObject* nearest_object = nullptr;
		double nearest_distance_squared = std::numeric_limits<double>::infinity();
		for(BuildObjectId id : objects.getUsedBuildObjectIds())
		{
			BuildObject& object = objects.getBuildObject(id);
			if(!object.detail_mesh_dirty || !bodies.isWorldBodyActive(object.world_body_id))
			{
				continue;
			}
			const glm::dvec3 offset = bodies.getWorldBody(object.world_body_id).position - camera_position;
			const double distance_squared = glm::dot(offset, offset);
			if(nearest_object == nullptr || distance_squared < nearest_distance_squared)
			{
				nearest_object = &object;
				nearest_distance_squared = distance_squared;
			}
		}
		if(nearest_object != nullptr)
		{
			rebuildMesh(world.getBuildPartSystem(), *nearest_object);
			nearest_object->detail_mesh_dirty = false;
		}
	}

	void BuildPartMeshGenerator::rebuildMesh(const BuildPartSystem& parts, BuildObject& object)
	{
		PROFILER_WATCH();
		size_t vertex_count = 0;
		size_t triangle_count = 0;
		const BuildPart* first_part = nullptr;
		for(BuildPartId id : object.build_part_ids)
		{
			if(!parts.isBuildPartActive(id))
			{
				continue;
			}
			const BuildPart& part = parts.getBuildPart(id);
			if(first_part == nullptr)
			{
				first_part = &part;
			}
			const BuildPartGeometry& geometry = getBuildPartGeometry(part.shape);
			vertex_count += geometry.positions.size();
			triangle_count += geometry.triangles.size();
		}
		if(triangle_count == 0)
		{
			destroyMeshRenderData(object.detail_mesh);
			object.detail_mesh_position = glm::dvec3(0.0);
			return;
		}

		DynamicArray<vec3> positions;
		DynamicArray<uint32> indices;
		DynamicArray<MaterialId> materials;
		positions.reserve(vertex_count);
		indices.reserve(triangle_count * 3);
		materials.resize(triangle_count, default_materials::build_part);
		const glm::dvec3 mesh_position = first_part->body_local_position;
		for(BuildPartId id : object.build_part_ids)
		{
			if(!parts.isBuildPartActive(id))
			{
				continue;
			}
			const BuildPart& part = parts.getBuildPart(id);
			const BuildPartGeometry& geometry = getBuildPartGeometry(part.shape);
			const vec3 position(part.body_local_position - mesh_position);
			const uint32 first_vertex = static_cast<uint32>(positions.size());
			for(const vec3& local_position : geometry.positions)
			{
				const vec3 scaled_position = local_position * part.size;
				const vec3 rotated_position = vec3(part.rotation * vec4(scaled_position, 0.0f));
				positions.push(position + rotated_position);
			}
			for(const CubeTriangle& triangle : geometry.triangles)
			{
				for(uint8 corner = 0; corner < 3; ++corner)
				{
					indices.push(first_vertex + triangle.points[corner]);
				}
			}
		}
		createMeshRenderData(object.detail_mesh, positions.data(), positions.size(), indices.data(), indices.size(), materials.data(), materials.size());
		object.detail_mesh_position = mesh_position;
	}
}

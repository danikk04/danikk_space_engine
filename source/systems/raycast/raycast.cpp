#include <cmath>
#include <danikk_space_engine/systems/world_body/system.h>
#include <limits>

#include <danikk_space_engine/core/profiler.h>
#include <danikk_framework/glm.h>

#include <danikk_space_engine/systems/raycast/raycast.h>
#include <danikk_space_engine/math/ray.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/build_object/system.h>
#include <danikk_space_engine/systems/build_part/system.h>
#include <danikk_space_engine/geometry/build_part.h>
#include <danikk_framework/log.h>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/camera/camera.h>

namespace danikk_space_engine
{
	void RaycastSystem::init() { danikk_framework::formatLogInfo("Init RaycastSystem"); }
	void RaycastSystem::shutdown() { danikk_framework::formatLogInfo("Shutdown RaycastSystem"); }
	namespace
	{

		bool raySphereInterval(const glm::dvec3& center_from_origin, double radius,
			const glm::dvec3& direction, double max_distance, double& interval_start, double& interval_end)
		{
			const double projection = glm::dot(center_from_origin, direction);
			const double perpendicular_squared = glm::dot(center_from_origin, center_from_origin)
				- projection * projection;
			const double radius_squared = radius * radius;
			if(perpendicular_squared > radius_squared) return false;

			const double half_chord = std::sqrt(glm::max(0.0, radius_squared - perpendicular_squared));
			const double entry = projection - half_chord;
			const double exit = projection + half_chord;
			if(exit < 0.0 || entry > max_distance) return false;
			interval_start = glm::max(0.0, entry);
			interval_end = glm::min(max_distance, exit);
			return interval_start <= interval_end;
		}

	}

	RaycastHit RaycastSystem::cast(const glm::dvec3& origin, const vec3& direction, float max_distance) const
	{
		PROFILER_WATCH();
		return castBodies(0, UINT32_MAX, origin, direction, max_distance, SurfaceCrossing::any);
	}

	RaycastHit RaycastSystem::castBody(WorldBodyId body_id, const glm::dvec3& origin,
		const vec3& direction, float max_distance) const
	{
		PROFILER_WATCH();
		if(!getWorldBodySystem().isWorldBodyActive(body_id)) return RaycastHit{};
		return castBodies(body_id, body_id + 1, origin, direction, max_distance, SurfaceCrossing::any);
	}

	/** @brief Finds a density crossing allowed by the query and estimates its surface normal. */
	bool RaycastSystem::raycastPlanetScalarField(PlanetId planet_id,
		const glm::dvec3& origin, const glm::dvec3& direction, double max_distance,
		PlanetTerrainMode mode, SurfaceCrossing crossing, double& distance, glm::dvec3& normal) const
	{
		PROFILER_WATCH();
		const double direction_length = glm::length(direction);
		if(direction_length <= 1e-12 || max_distance < 0.0) return false;
		const glm::dvec3 ray_direction = direction / direction_length;
		const auto densityAt = [&](double offset)
		{
			return getPlanetSystem().getPlanetDensity(planet_id,
				origin + ray_direction * offset, mode);
		};

		const auto normalAt = [&](const glm::dvec3& position, glm::dvec3& result_normal)
		{
			constexpr double gradient_step = 0.05;
			glm::dvec3 gradient(0.0);
			for(uint8 axis = 0; axis < 3; ++axis)
			{
				glm::dvec3 offset(0.0);
				offset[axis] = gradient_step;
				gradient[axis] = getPlanetSystem().getPlanetDensity(planet_id,
					position + offset, mode) - getPlanetSystem().getPlanetDensity(
						planet_id, position - offset, mode);
			}
			const double gradient_length = glm::length(gradient);
			if(gradient_length <= 1e-12) return false;
			result_normal = -gradient / gradient_length;
			return true;
		};
		constexpr double step = 0.5;
		double previous_distance = 0.0;
		double previous_density = densityAt(0.0);
		if(previous_density > 0.0 && crossing == SurfaceCrossing::any)
		{
			distance = 0.0;
			return normalAt(origin, normal);
		}
		while(previous_distance < max_distance)
		{
			const double next_distance = std::min(previous_distance + step, max_distance);
			const double next_density = densityAt(next_distance);
			if((previous_density <= 0.0 && next_density > 0.0)
				|| (crossing == SurfaceCrossing::any && previous_density > 0.0 && next_density <= 0.0))
			{
				double lower = previous_distance;
				double upper = next_distance;
				for(uint8 iteration = 0; iteration < 16; ++iteration)
				{
					const double midpoint = (lower + upper) * 0.5;
					const double midpoint_density = densityAt(midpoint);
					if((midpoint_density > 0.0) == (previous_density > 0.0)) lower = midpoint;
					else upper = midpoint;
				}
				const double hit_distance = (lower + upper) * 0.5;
				const glm::dvec3 hit_position = origin + ray_direction * hit_distance;
				if(!normalAt(hit_position, normal)) return false;
				distance = hit_distance;
				return true;
			}
			previous_distance = next_distance;
			previous_density = next_density;
		}
		return false;
	}

	/**
	 * @brief Finds the nearest terrain or BuildPart hit among active bodies in an ID range.
	 *
	 * Planet terrain is sampled from the scalar field inside a bounding sphere.
	 * BuildParts are tested against their geometry triangles.
	 * @param first_body_id Lowest body ID to query.
	 * @param end_body_id Exclusive upper bound of body IDs to query.
	 * @param origin Ray origin in world coordinates.
	 * @param direction Ray direction, normalized internally.
	 * @param max_distance Maximum accepted distance in world units.
	 * @param crossing Whether to accept exits as well as entries.
	 * @return Nearest hit or a default miss result.
	 */
	RaycastHit RaycastSystem::castBodies(WorldBodyId first_body_id, WorldBodyId end_body_id,
		const glm::dvec3& origin, const vec3& direction, float max_distance, SurfaceCrossing crossing) const
	{
		const WorldBodySystem& world_body = getWorldBodySystem();
		const PlanetSystem& planets = getPlanetSystem();
		RaycastHit result;
		const float direction_length = glm::length(direction);
		if(direction_length <= 0.000001f || max_distance < 0.0f) return result;

		const vec3 normalized_direction = direction / direction_length;
		float nearest_distance = max_distance;

		for(WorldBodyId body_id = world_body.findActiveWorldBodyId(first_body_id); body_id < end_body_id;
			body_id = world_body.findActiveWorldBodyId(body_id + 1))
		{
			const WorldBody& body = world_body.getWorldBody(body_id);
			const PlanetData* planet = planets.findPlanetByWorldBodyId(body_id);
			const glm::dquat body_rotation = body.rotation;
			const glm::dvec3 body_position = body.position;
			const glm::dquat inverse_rotation = glm::conjugate(body_rotation);
			const glm::dvec3 local_origin = inverse_rotation * (origin - body_position);
			const vec3 local_direction = vec3(inverse_rotation * glm::dvec3(normalized_direction));

			if(planet != nullptr)
			{
				const PlanetSettings& planet_settings = planets.getPlanetSettings(planet->settings_id);
				// Bound the full procedural height range and any additive terrain edits.
				// Terrain queries must not depend on whether a rendered terrain is currently loaded.
				double broadphase_radius = planet_settings.radius + 11000.0;
				for(PlanetTerrainEditId edit_id : planet->terrain_edits.ids)
				{
					if(!planet->terrain_edits.records.isOccupied(edit_id)) continue;
					broadphase_radius = glm::max(broadphase_radius,
						planet->terrain_edits.records[edit_id].getMaximumRadiusFromOrigin(1.0));
				}
				double terrain_interval_start = 0.0;
				double terrain_interval_end = 0.0;
				if(raySphereInterval(body_position - origin, broadphase_radius,
					glm::dvec3(normalized_direction), nearest_distance,
					terrain_interval_start, terrain_interval_end))
				{
					double field_distance = 0.0;
					glm::dvec3 field_normal;
					const glm::dvec3 terrain_ray_origin = origin
						+ glm::dvec3(normalized_direction) * terrain_interval_start;
					if(raycastPlanetScalarField(planet->id,
						inverse_rotation * (terrain_ray_origin - body_position),
						glm::dvec3(local_direction), terrain_interval_end - terrain_interval_start,
						PlanetTerrainMode::cave_field_with_edits, crossing, field_distance, field_normal))
					{
						const double hit_distance = terrain_interval_start + field_distance;
						nearest_distance = static_cast<float>(hit_distance);
						result = RaycastHit{};
						result.hit = true;
						result.hit_terrain = true;
						result.distance = nearest_distance;
						result.position = origin + glm::dvec3(normalized_direction) * hit_distance;
						result.normal = vec3(body_rotation * field_normal);
						result.body_id = body_id;
						result.planet_id = planet->id;
					}
				}
			}
			const BuildObjectId object_id = getBuildObjectSystem().findBuildObjectId(body_id);
			if(object_id == static_cast<BuildObjectId>(-1)) continue;
			const BuildObject& object = getBuildObjectSystem().getBuildObject(object_id);
			for(BuildPartId part_id : object.build_part_ids)
			{
				if(!getBuildPartSystem().isBuildPartActive(part_id)) continue;
				const BuildPart& part = getBuildPartSystem().getBuildPart(part_id);
				const BuildPartGeometry& geometry = getBuildPartGeometry(part.shape);
				const Ray part_local_ray{
					vec3(local_origin - part.body_local_position), local_direction};
				for(const CubeTriangle& triangle : geometry.triangles)
				{
					const vec3 a = vec3(part.rotation
						* vec4(geometry.positions[triangle.points[0]] * part.size, 0.0f));
					const vec3 b = vec3(part.rotation
						* vec4(geometry.positions[triangle.points[1]] * part.size, 0.0f));
					const vec3 c = vec3(part.rotation
						* vec4(geometry.positions[triangle.points[2]] * part.size, 0.0f));
					const RayTriangleIntersection intersection = intersectRayTriangle(part_local_ray, a, b, c);
					if(!intersection.hit || intersection.distance > nearest_distance) continue;
					if(crossing == SurfaceCrossing::entry_only && glm::dot(local_direction, intersection.normal) >= 0.0f)
					{
						continue;
					}
					nearest_distance = intersection.distance;
					result.hit = true;
					result.hit_build_part = true;
					result.hit_terrain = false;
					result.build_part_id = part_id;
					result.distance = intersection.distance;
					result.position = origin + glm::dvec3(normalized_direction)
						* static_cast<double>(intersection.distance);
					result.normal = vec3(body_rotation * glm::dvec3(intersection.normal));
					result.body_id = body_id;
					result.planet_id = planet != nullptr ? planet->id : static_cast<PlanetId>(-1);
				}
			}
		}
		return result;
	}

	/**
	 * @brief Uses the active camera position and forward vector as the ray origin and direction.
	 * @param max_distance Maximum accepted ray length.
	 * @return Nearest entry hit, or a miss if the ray never enters a surface.
	 */
	RaycastHit RaycastSystem::castFromCamera(float max_distance) const
	{
		PROFILER_WATCH();
		const CameraSystem& camera = getCameraSystem();
		return castBodies(0, UINT32_MAX, camera.getWorldPosition(), camera.getFront(), max_distance, SurfaceCrossing::entry_only);
	}

	RaycastSystem& getRaycastSystem() { static RaycastSystem system; return system; }
}

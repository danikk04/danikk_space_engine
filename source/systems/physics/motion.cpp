#include <danikk_space_engine/core/runtime.h>
#include <cmath>
#include <danikk_space_engine/systems/world_body/system.h>

#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/systems/physics/physics.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/physics/internal.h>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/build_object/system.h>
#include <danikk_space_engine/systems/build_part/system.h>
#include <danikk_space_engine/systems/environment/environment.h>

namespace danikk_space_engine
{
	namespace
	{

		/**
		 * @brief Reads the body currently controlled by the active local Drag action.
		 * @return Dragged body ID, or the invalid WorldBodyId sentinel when the
		 *         no ControllerSystem is bound to this world.
		 */
		WorldBodyId getDraggedWorldBodyId()
		{
			if(!getControllerSystem().controls()) return static_cast<WorldBodyId>(-1);
			return getControllerSystem().dragged_world_body_id;
		}
	}

	/**
	 * @brief Applies sampled gravity and integrates position and rotation of eligible bodies.
	 * A non-positive target frame delay ends the stage. Planet bodies, the body
	 * held by Drag, and bodies without BuildParts or a collision radius are skipped. Linear
	 * acceleration and position use semi-implicit Euler integration; rotation is
	 * advanced from angular velocity using an axis-angle delta and normalized.
	 */
	void PhysicsSystem::integrateMotion()
	{
		PROFILER_WATCH();
		const float delta_time = danikk_space_engine::getRuntime().getTargetFrameDelay();
		if(delta_time <= 0.0f) return;

		const WorldBodyId dragged_body_id = getDraggedWorldBodyId();

		WorldBodySystem& bodies = getWorldBodySystem();
		for(WorldBodyId body_id = bodies.findActiveWorldBodyId(); body_id != UINT32_MAX;
			body_id = bodies.findActiveWorldBodyId(body_id + 1))
		{
			if(body_id == dragged_body_id) continue;
			WorldBody& body = bodies.getWorldBody(body_id);
			if(getPlanetSystem().isPlanetWorldBody(body_id)) continue;

			const BuildObjectId object_id = getBuildObjectSystem().findBuildObjectId(body_id);
			const bool has_build_parts = object_id != static_cast<BuildObjectId>(-1)
				&& getBuildObjectSystem().getBuildObject(object_id).build_part_ids.size() > 0;
			if(!has_build_parts && body.collision_radius <= 0.0)
			{
				continue;
			}
			const glm::dvec3 acceleration = getEnvironmentSystem().sampleGravityAt(body.position);
			body.linear_velocity += acceleration * static_cast<double>(delta_time);
			body.position += body.linear_velocity * static_cast<double>(delta_time);

			const double angular_speed = glm::length(body.angular_velocity);
			if(angular_speed > 0.000001)
			{
				const glm::dquat rotation_delta = glm::angleAxis(
					angular_speed * static_cast<double>(delta_time),
					body.angular_velocity / angular_speed);
				body.rotation = glm::normalize(rotation_delta * body.rotation);
			}
		}
	}
}

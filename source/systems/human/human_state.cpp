#include <cmath>
#include <danikk_space_engine/systems/world_body/system.h>

#include <danikk_space_engine/core/runtime.h>
#include <danikk_framework/random.h>
#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/systems/human/human.h>
#include <danikk_space_engine/systems/human/damageable.h>
#include <danikk_space_engine/systems/human/inventory.h>
#include <danikk_space_engine/systems/human/data.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/item/item.h>
#include <danikk_space_engine/world.h>

#include <danikk_space_engine/systems/human/internal.h>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/environment/environment.h>
#include <danikk_space_engine/systems/human/system.h>

namespace danikk_space_engine
{
	namespace
	{
	}

	/** @brief Stores the death timestamp only once, preserving the original death moment. */
	void HumanState::startDeathTimestamp(uint32 timestamp_ms)
	{
		if(death_timestamp_ms != 0) return;
		death_timestamp_ms = timestamp_ms;
	}

	/** @brief Resets death state when health is restored. */
	void HumanState::clearDeathTimestamp()
	{
		death_timestamp_ms = 0;
	}

	/** @brief Computes elapsed death time with modulo-safe subtraction across uint32 wraparound. */
	uint32 HumanState::getDeathElapsedMilliseconds() const
	{
		return death_timestamp_ms != 0 ? danikk_space_engine::getTimeStampMsTick() - death_timestamp_ms : 0;
	}

	using human_internal::moveWithGround;


	void tickHumanData(HumanData& human, World& world)
	{
		PROFILER_WATCH();
		if(!world.getWorldBodySystem().isWorldBodyActive(human.world_body_id))
			formatFatalError("Human % references an invalid WorldBody", human.id);
		WorldBody& body = world.getWorldBodySystem().getWorldBody(human.world_body_id);
		const glm::dvec3 world_position = world.getHumanSystem().getWorldPosition(human);
		const glm::dvec3 gravity_world = world.getEnvironmentSystem().sampleGravityAt(world_position);
		const double gravity_magnitude = glm::length(gravity_world);
		const float gravity = static_cast<float>(gravity_magnitude);
		if(gravity_magnitude > 1e-8)
			human.up = vec3(glm::conjugate(body.rotation) * (-gravity_world / gravity_magnitude));
		if(glm::length(human.up) < 1e-6f) human.up = vec3(0, 0, 1);
		human.up = glm::normalize(human.up);
		const float dt = glm::max(getTargetFrameDelay(), 0.0f);
		tickInventory(human.inventory, dt);
		if(human.damageable.getHealth() <= 0.0f)
		{
			if(human.body_pose == HumanBodyPose::standing)
			{
				human.body_pose = danikk_framework::default_random.number<uint32>(0, 2) == 0
					? HumanBodyPose::lying_on_back : HumanBodyPose::lying_on_stomach;
				for(InventorySlot& item : human.inventory.slots)
					if(!item.isEmpty() && item.is_equipped) item.is_equipped = false;
				const float random_offset = 0.5f;
				human.corpse_arm_spread_angles = vec2(
					glm::radians(60.0f + (danikk_framework::default_random.nextFloat() * random_offset + random_offset) * 30.0f),
					glm::radians(60.0f + (danikk_framework::default_random.nextFloat() * random_offset + random_offset) * 30.0f));
				human.arm_pose = HumanArmPose::corpse_spread;
			}
			human.startDeathTimestamp(danikk_space_engine::getTimeStampMsTick());
			human.desired_velocity = vec3(0.0f);
			human.walk_amplitude = 0.0f;
			using human_internal::moveWithGround;
			moveWithGround(world, human.world_body_id, body, human, human.body_local_position,
				vec3(0.0f), gravity, dt);
			return;
		}
		human.clearDeathTimestamp();
		if(human.body_pose != HumanBodyPose::standing)
		{
			human.arm_pose = HumanArmPose::relaxed;
			human.corpse_arm_spread_angles = vec2(0.0f);
		}
		human.body_pose = HumanBodyPose::standing;
		vec3 velocity = human.desired_velocity;
		human.desired_velocity = vec3(0.0f);
		velocity -= human.up * glm::dot(velocity, human.up);
		const float speed = glm::length(velocity);
		const float max_speed = glm::max(human.getMovementSpeed(), 0.0f);
		if(speed > max_speed && speed > 0.0f) velocity *= max_speed / speed;
		const glm::dvec3 old_position = human.body_local_position;
		using human_internal::moveWithGround;
		moveWithGround(world, human.world_body_id, body, human, human.body_local_position,
			velocity, gravity, dt);
		vec3 displacement = vec3(human.body_local_position - old_position);
		displacement -= human.up * glm::dot(displacement, human.up);
		const float distance = glm::length(displacement);
		human.updateOrientation(displacement, dt);
		human.walk_phase = std::fmod(human.walk_phase + distance * 6.0f, 6.283185307f);
		const float actual_speed = dt > 0.0f ? distance / dt : 0.0f;
		const float target_amplitude = max_speed > 0.0f ? glm::min(actual_speed / max_speed, 1.0f) * 0.6f : 0.0f;
		human.walk_amplitude = glm::mix(human.walk_amplitude, target_amplitude, glm::min(dt * 10.0f, 1.0f));
	}

}

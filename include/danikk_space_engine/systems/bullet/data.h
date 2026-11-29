#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/id.h>

namespace danikk_space_engine
{
	/** @brief State of one active projectile in its owning body's local frame. */
	struct BulletData
	{
		WorldBodyId world_body_id = static_cast<WorldBodyId>(-1);
		glm::dvec3 body_local_position = glm::dvec3(0.0);
		vec3 velocity = vec3(0.0f);
		glm::dvec3 previous_position = glm::dvec3(0.0);
		HumanId owner_human_id = static_cast<HumanId>(-1);
		float damage = 0.0f;
		float age = 0.0f;
		float lifetime = 5.0f;
	};
}

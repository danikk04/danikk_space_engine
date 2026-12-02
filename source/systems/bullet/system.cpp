#include <danikk_space_engine/core/runtime.h>
#include <cmath>

#include <danikk_space_engine/systems/bullet/system.h>
#include <danikk_space_engine/systems/human/damageable.h>
#include <danikk_space_engine/systems/human/system.h>
#include <danikk_space_engine/systems/raycast/raycast.h>
#include <danikk_space_engine/diagnostics/profiler.h>
#include <danikk_space_engine/systems/unit/unit.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/world.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr HumanId no_human = static_cast<HumanId>(-1);

		bool hitsWorldOrHuman(World& world, const BulletData& bullet, const WorldBody& body, double step_distance)
		{
			HumanSystem& humans = world.getHumanSystem();
			const glm::dvec3 start_world_position = body.position + body.rotation * bullet.body_local_position;
			const glm::dvec3 direction = glm::normalize(body.rotation * glm::dvec3(bullet.velocity));
			const RaycastHit hit = world.getRaycastSystem().cast(start_world_position, vec3(direction), step_distance);
			double nearest = hit.hit ? hit.distance : step_distance;
			double nearest_suppression_distance = nearest;
			HumanId victim_id = no_human;
			HumanId suppression_target_id = no_human;
			for(const HumanData& candidate : humans.getHumans())
			{
				if(candidate.id == bullet.owner_human_id || candidate.world_body_id != bullet.world_body_id || candidate.damageable.getHealth() <= 0.0f)
				{
					continue;
				}
				const glm::dvec3 up = glm::normalize(body.rotation * glm::dvec3(candidate.up));
				const glm::dvec3 center = humans.getWorldPosition(candidate);
				const double radius = candidate.getHeight() * 0.14;
				const double suppression_radius = radius + 0.75;
				for(int sphere = -2; sphere <= 2; ++sphere)
				{
					const glm::dvec3 offset = center + up * (sphere * candidate.getHeight() * 0.18) - start_world_position;
					const double along = glm::dot(offset, direction);
					const double perpendicular = glm::dot(offset, offset) - along * along;
					if(along >= 0.0 && along <= nearest && perpendicular <= suppression_radius * suppression_radius && along < nearest_suppression_distance)
					{
						nearest_suppression_distance = along;
						suppression_target_id = candidate.id;
					}
					if(perpendicular > radius * radius)
					{
						continue;
					}
					const double half_chord = std::sqrt(glm::max(0.0, radius * radius - perpendicular));
					if(along + half_chord < 0.0)
					{
						continue;
					}
					const double entry = glm::max(0.0, along - half_chord);
					if(entry < nearest)
					{
						nearest = entry;
						victim_id = candidate.id;
					}
				}
			}
			if(victim_id != no_human)
			{
				HumanData* victim = humans.findHuman(victim_id);
				if(victim != nullptr)
				{
					world.getUnitSystem().reportAttack(bullet.owner_human_id, victim_id);
					applyBallisticDamage(victim->damageable, bullet.damage);
				}
				return true;
			}
			if(suppression_target_id != no_human)
			{
				world.getUnitSystem().reportAttack(bullet.owner_human_id, suppression_target_id);
			}
			return hit.hit;
		}

		bool advanceBullet(World& world, BulletData& bullet, float delta_time)
		{
			const WorldBodySystem& bodies = world.getWorldBodySystem();
			if(!bodies.isWorldBodyActive(bullet.world_body_id))
			{
				return false;
			}
			const glm::dvec3 displacement = glm::dvec3(bullet.velocity) * static_cast<double>(delta_time);
			const double step_distance = glm::length(displacement);
			bullet.previous_position = bullet.body_local_position;
			if(step_distance > 0.000001)
			{
				const WorldBody& body = bodies.getWorldBody(bullet.world_body_id);
				if(hitsWorldOrHuman(world, bullet, body, step_distance))
				{
					return false;
				}
				bullet.body_local_position += displacement;
			}
			bullet.age += delta_time;
			return bullet.age < bullet.lifetime;
		}
	}

	BulletSystem::BulletSystem(World& world) : world(world)
	{
	}

	void BulletSystem::spawnBullet(WorldBodyId body_id, const glm::dvec3& body_local_position, const vec3& velocity, HumanId owner_human_id, float damage, float lifetime)
	{
		if(!world.getWorldBodySystem().isWorldBodyActive(body_id))
		{
			return;
		}
		BulletData bullet;
		bullet.world_body_id = body_id;
		bullet.body_local_position = body_local_position;
		bullet.previous_position = body_local_position;
		bullet.velocity = velocity;
		bullet.owner_human_id = owner_human_id;
		bullet.damage = damage;
		bullet.lifetime = lifetime;
		bullets.push(bullet);
	}

	void BulletSystem::tick()
	{
		PROFILER_WATCH();
		const float delta_time = getTargetFrameDelay();
		if(delta_time <= 0.0f)
		{
			return;
		}
		size_t surviving_count = 0;
		for(size_t index = 0; index < bullets.size(); ++index)
		{
			if(advanceBullet(world, bullets[index], delta_time))
			{
				if(surviving_count != index)
				{
					bullets[surviving_count] = bullets[index];
				}
				++surviving_count;
			}
		}
		bullets.resize(surviving_count);
	}

	void BulletSystem::destroyWorldBodyBullets(WorldBodyId body_id)
	{
		size_t surviving_count = 0;
		for(size_t index = 0; index < bullets.size(); ++index)
		{
			if(bullets[index].world_body_id == body_id)
			{
				continue;
			}
			if(surviving_count != index)
			{
				bullets[surviving_count] = bullets[index];
			}
			++surviving_count;
		}
		bullets.resize(surviving_count);
	}

	void BulletSystem::shutdown()
	{
		bullets = DynamicArray<BulletData>();
	}

	void BulletSystem::clear()
	{
		bullets.clear();
	}

	const DynamicArray<BulletData>& BulletSystem::getBullets() const
	{
		return bullets;
	}
}

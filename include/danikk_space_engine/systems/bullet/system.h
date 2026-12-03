#pragma once

#include <danikk_space_engine/systems/bullet/data.h>

namespace danikk_space_engine
{
	/** @brief Owns and advances all bullets in a world. */
	class BulletSystem
	{
	public:
		BulletSystem() = default;

		void spawnBullet(WorldBodyId body_id, const glm::dvec3& body_local_position, const vec3& velocity, HumanId owner_human_id, float damage, float lifetime);
		void init() {}
		void shutdown();
		void tick();
		void clear();
		void destroyWorldBodyBullets(WorldBodyId body_id);

		const DynamicArray<BulletData>& getBullets() const;

	private:
		DynamicArray<BulletData> bullets;
	};

	BulletSystem& getBulletSystem();
}

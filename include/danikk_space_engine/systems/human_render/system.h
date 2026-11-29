#pragma once

#include <danikk_space_engine/systems/human_render/minecraft.h>

namespace danikk_space_engine
{
	class World;
	struct HumanData;

	/** @brief Selects and renders the visible human entities in a world. */
	class HumanRenderSystem
	{
	public:
		explicit HumanRenderSystem(World& world);
		void init();
		void shutdown();
		void render();

	private:
		World& world;
		MinecraftHumanRenderSystem minecraft_renderer;

		bool isHumanVisible(const glm::dvec3& relative_position, double radius, const glm::dvec4 (&planes)[6]) const;
		mat4 getHumanRenderMatrix(const HumanData& human, const glm::dvec3& relative_position) const;
	};
}

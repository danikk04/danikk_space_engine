#include <danikk_framework/glm.h>
#include <danikk_space_engine/core/runtime.h>
#include <glad/glad.h>

#include <danikk_space_engine/core/profiler.h>
#include <danikk_space_engine/scenario/base.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/bullet/system.h>
#include <danikk_space_engine/systems/bullet_render/system.h>
#include <danikk_space_engine/systems/build_object/system.h>
#include <danikk_space_engine/systems/build_part/system.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/environment/environment.h>
#include <danikk_space_engine/systems/faction/faction.h>
#include <danikk_space_engine/systems/human/system.h>
#include <danikk_space_engine/systems/human_render/system.h>
#include <danikk_space_engine/systems/physics/physics.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/raycast/raycast.h>
#include <danikk_space_engine/systems/save/system.h>
#include <danikk_space_engine/systems/scalar_field_planet_render/system.h>
#include <danikk_space_engine/systems/unit/unit.h>
#include <danikk_space_engine/systems/world_action/system.h>
#include <danikk_space_engine/systems/world_body/system.h>

namespace danikk_space_engine
{
	World::~World() = default;

	/**
	 * @brief Initializes world subsystems, creates the base scenario, and prepares the terrain renderer.
	 */
	void World::init()
	{
		getCameraSystem().init();
		getPlanetSystem().init();
		getBuildObjectSystem().init();
		getBuildPartSystem().init();
		getWorldBodySystem().init();
		getBulletSystem().init();
		getBulletRenderSystem().init();
		getWorldActionSystem().init();
		getUnitSystem().init();
		getHumanSystem().init();
		getHumanRenderSystem().init();
		getFactionSystem().init();
		getEnvironmentSystem().init();
		getPhysicsSystem().init();
		getControllerSystem().init();
		getRaycastSystem().init();
		getSaveSystem().init();
		startBaseScenario();
		getScalarFieldPlanetRenderSystem().init();
	}

	/**
	 * @brief Shuts down world subsystems and releases their render resources and data pools.
	 */
	void World::shutdown()
	{
		getCameraSystem().shutdown();
		getControllerSystem().shutdown();
		getPlanetSystem().shutdown();
		getScalarFieldPlanetRenderSystem().shutdown();
		getEnvironmentSystem().shutdown();
		getPhysicsSystem().shutdown();
		getRaycastSystem().shutdown();
		getSaveSystem().shutdown();
		getWorldBodySystem().shutdown();
		getBulletSystem().shutdown();
		getWorldActionSystem().shutdown();
		getBuildObjectSystem().shutdown();
		getBuildPartSystem().shutdown();
		getFactionSystem().shutdown();
		getUnitSystem().shutdown();
		getHumanSystem().shutdown();
		getHumanRenderSystem().shutdown();
		getBulletRenderSystem().shutdown();
	}

	/**
	 * @brief Advances projectiles, controls, humans, unit orders, and physics.
	 * UnitSystem updates faction intelligence and orders. PhysicsSystem
	 * then advances motion and resolves contacts. The scalar field renderer updates its terrain textures,
	 * and BuildObjectSystem rebuilds one dirty construction.
	 */
	void World::tick()
	{
		getCameraSystem().validateBinding();
		PROFILER_WATCH();
		getBulletSystem().tick();
		getControllerSystem().tick();
		getHumanSystem().tick();
		getUnitSystem().tick();
		getPhysicsSystem().tick();
		getScalarFieldPlanetRenderSystem().tick();
		getBuildObjectSystem().tick();
	}

	/**
	 * @brief Draws world meshes and render-only overlays.
	 */
	void World::render()
	{
		PROFILER_WATCH();
		getCameraSystem().validateBinding();
		getEnvironmentSystem().render();
		getBuildObjectSystem().render();
		getBulletRenderSystem().render();
		getHumanRenderSystem().render();
		getScalarFieldPlanetRenderSystem().render();
		getControllerSystem().render();
		getUnitSystem().render();
		glDepthRange(0.0, 1.0);
	}

}

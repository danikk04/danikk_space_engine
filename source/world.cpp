#include <danikk_framework/glm.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_engine/danikk_engine.h>

#include <danikk_space_engine/assets/collection.h>
#include <danikk_engine/profiler.h>
#include <danikk_space_engine/systems/build_object/system.h>
#include <danikk_space_engine/systems/build_part/system.h>
#include <danikk_space_engine/scenario/base.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/unit/unit.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/world_system_container.h>

namespace danikk_space_engine
{
	WorldSystemContainer::WorldSystemContainer(World& world)
		: point_data(world), world_body(world), build_objects(world), build_parts(world),
		  environment(world),
		  physics(world), controller(world), camera(world), bullet_system(world), bullet_render_system(world), planets(world),
		  scalar_field_planet_render_system(world),
		  raycasts(world), saves(world), factions(), unit_system(world), humans(world), human_render_system(world), world_actions(world)
	{
	}

	World::World()
		: system_container(std::make_unique<WorldSystemContainer>(*this))
	{
	}

	World::~World() = default;

	PointData& World::getPointData() { return system_container->point_data; }
	const PointData& World::getPointData() const { return system_container->point_data; }
	WorldBodySystem& World::getWorldBodySystem() { return system_container->world_body; }
	const WorldBodySystem& World::getWorldBodySystem() const { return system_container->world_body; }
	BuildObjectSystem& World::getBuildObjectSystem() { return system_container->build_objects; }
	const BuildObjectSystem& World::getBuildObjectSystem() const { return system_container->build_objects; }
	BuildPartSystem& World::getBuildPartSystem() { return system_container->build_parts; }
	const BuildPartSystem& World::getBuildPartSystem() const { return system_container->build_parts; }
	EnvironmentSystem& World::getEnvironmentSystem() { return system_container->environment; }
	const EnvironmentSystem& World::getEnvironmentSystem() const { return system_container->environment; }
	PhysicsSystem& World::getPhysicsSystem() { return system_container->physics; }
	const PhysicsSystem& World::getPhysicsSystem() const { return system_container->physics; }
	ControllerSystem& World::getControllerSystem() { return system_container->controller; }
	const ControllerSystem& World::getControllerSystem() const { return system_container->controller; }
	CameraSystem& World::getCameraSystem() { return system_container->camera; }
	const CameraSystem& World::getCameraSystem() const { return system_container->camera; }
	PlanetSystem& World::getPlanetSystem() { return system_container->planets; }
	const PlanetSystem& World::getPlanetSystem() const { return system_container->planets; }
	ScalarFieldPlanetRenderSystem& World::getScalarFieldPlanetRenderSystem() { return system_container->scalar_field_planet_render_system; }
	RaycastSystem& World::getRaycastSystem() { return system_container->raycasts; }
	const RaycastSystem& World::getRaycastSystem() const { return system_container->raycasts; }
	SaveSystem& World::getSaveSystem() { return system_container->saves; }
	const SaveSystem& World::getSaveSystem() const { return system_container->saves; }
	FactionSystem& World::getFactionSystem() { return system_container->factions; }
	const FactionSystem& World::getFactionSystem() const { return system_container->factions; }
	UnitSystem& World::getUnitSystem() { return system_container->unit_system; }
	const UnitSystem& World::getUnitSystem() const { return system_container->unit_system; }
	HumanSystem& World::getHumanSystem() { return system_container->humans; }
	const HumanSystem& World::getHumanSystem() const { return system_container->humans; }
	HumanRenderSystem& World::getHumanRenderSystem() { return system_container->human_render_system; }
	const HumanRenderSystem& World::getHumanRenderSystem() const { return system_container->human_render_system; }
	BulletSystem& World::getBulletSystem() { return system_container->bullet_system; }
	const BulletSystem& World::getBulletSystem() const { return system_container->bullet_system; }
	BulletRenderSystem& World::getBulletRenderSystem() { return system_container->bullet_render_system; }
	const BulletRenderSystem& World::getBulletRenderSystem() const { return system_container->bullet_render_system; }
	WorldActionSystem& World::getWorldActionSystem() { return system_container->world_actions; }
	const WorldActionSystem& World::getWorldActionSystem() const { return system_container->world_actions; }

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
		startBaseScenario(*this);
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
		getPointData().release();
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
		const glm::vec3 atmosphere_color = getPlanetSystem().getAtmosphereBackgroundColor(
			getCameraSystem().getWorldPosition());
		setClearColor(atmosphere_color);
		getScalarFieldPlanetRenderSystem().render();
		getBuildObjectSystem().render();
		getBulletRenderSystem().render();
		getHumanRenderSystem().render();
		getControllerSystem().render();
		getUnitSystem().render();
		setDepthRange(0.0f, 1.0f);
	}

}

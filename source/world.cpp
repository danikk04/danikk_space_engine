#include <danikk_framework/glm.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_engine/danikk_engine.h>

#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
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
		: telemetry(), point_data(world), world_body(world), build_objects(world), build_parts(world),
		  mesh_generation(world), environment(world),
		  physics(world), controller(world), camera(world), bullet_system(world), bullet_render_system(world), planets(world),
		  mesh_octree_planet_render(world), scalar_field_planet_render_system(world),
		  raycasts(world), saves(world), factions(), unit_system(world), humans(world), human_render_system(world), world_actions(world)
	{
	}

	World::World()
		: system_container(std::make_unique<WorldSystemContainer>(*this))
	{
	}

	World::~World() = default;

	TelemetrySystem& World::getTelemetrySystem() { return system_container->telemetry; }
	const TelemetrySystem& World::getTelemetrySystem() const { return system_container->telemetry; }
	PointData& World::getPointData() { return system_container->point_data; }
	const PointData& World::getPointData() const { return system_container->point_data; }
	WorldBodySystem& World::getWorldBodySystem() { return system_container->world_body; }
	const WorldBodySystem& World::getWorldBodySystem() const { return system_container->world_body; }
	BuildObjectSystem& World::getBuildObjectSystem() { return system_container->build_objects; }
	const BuildObjectSystem& World::getBuildObjectSystem() const { return system_container->build_objects; }
	BuildPartSystem& World::getBuildPartSystem() { return system_container->build_parts; }
	const BuildPartSystem& World::getBuildPartSystem() const { return system_container->build_parts; }
	MeshGenerationSystem& World::getMeshGenerationSystem() { return system_container->mesh_generation; }
	const MeshGenerationSystem& World::getMeshGenerationSystem() const { return system_container->mesh_generation; }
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
	MeshOctreePlanetRenderSystem& World::getMeshOctreePlanetRenderSystem() { return system_container->mesh_octree_planet_render; }
	const MeshOctreePlanetRenderSystem& World::getMeshOctreePlanetRenderSystem() const { return system_container->mesh_octree_planet_render; }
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
	BulletSystem& World::getBulletSystem() { return system_container->bullet_system; }
	const BulletSystem& World::getBulletSystem() const { return system_container->bullet_system; }
	WorldActionSystem& World::getWorldActionSystem() { return system_container->world_actions; }
	const WorldActionSystem& World::getWorldActionSystem() const { return system_container->world_actions; }

	/**
	 * @brief Starts the shared mesh generator, invalidates older results, resets queues, and creates the base scenario.
	 * Advances the world token while skipping zero, clears the submitted and local
	 * request arrays, then starts the base scenario.
	 * That scenario clears and repopulates the point and body data pools.
	 */
	void World::init()
	{
		getCameraSystem().init();
		getPlanetSystem().init();
		getBuildObjectSystem().init();
		getBuildPartSystem().init();
		getWorldBodySystem().destroyAllWorldBodies();
		getMeshGenerationSystem().init();
		getUnitSystem().init();
		getHumanSystem().init();
		system_container->human_render_system.init();
		getFactionSystem().init();
		getEnvironmentSystem().init();
		getPhysicsSystem().init();
		getControllerSystem().init();
		getRaycastSystem().init();
		getSaveSystem().init();
		startBaseScenario(*this);
		if(settings.planet_render_mode == PlanetRenderMode::scalar_field)
		{
			getScalarFieldPlanetRenderSystem().init();
		}
	}

	/**
	 * @brief Stops and joins the worker, invalidates outstanding results, and releases all resource pools.
	 * Advances the world token and clears request state before releasing resource pools.
	 */
	void World::shutdown()
	{
		getCameraSystem().shutdown();
		getControllerSystem().shutdown();
		getPlanetSystem().shutdown();
		getMeshOctreePlanetRenderSystem().shutdown();
		getScalarFieldPlanetRenderSystem().shutdown();
		getMeshGenerationSystem().shutdown();
		getEnvironmentSystem().shutdown();
		getPhysicsSystem().shutdown();
		getRaycastSystem().shutdown();
		getSaveSystem().shutdown();
		getWorldBodySystem().destroyAllWorldBodies();
		getPointData().release();
		getWorldBodySystem().release();
		getBuildObjectSystem().release();
		getBuildPartSystem().release();
		getBuildObjectSystem().shutdown();
		getBuildPartSystem().shutdown();
		getFactionSystem().shutdown();
		getUnitSystem().shutdown();
		getHumanSystem().shutdown();
		system_container->human_render_system.deinit();
		system_container->bullet_render_system.deinit();
	}

	/**
	 * @brief Advances projectiles, controls, humans, unit orders, and physics.
	 * UnitSystem updates faction intelligence and orders. PhysicsSystem
	 * then advances motion and resolves contacts. The selected planet renderer updates its terrain cache,
	 * then MeshGenerationSystem accepts completed meshes and schedules available generation work.
	 */
	void World::tick()
	{
		getCameraSystem().validateBinding();
		DSE_WATCH();
		getBulletSystem().tick();
		getControllerSystem().tick();
		getHumanSystem().tick();
		getUnitSystem().tick(glm::max(getTargetFrameDelay(), 0.0f));
		getPhysicsSystem().tick();
		if(settings.planet_render_mode == PlanetRenderMode::scalar_field)
		{
			getScalarFieldPlanetRenderSystem().tick();
		}
		else
		{
			getMeshOctreePlanetRenderSystem().tick();
		}
		getMeshGenerationSystem().tick();
	}

	/**
	 * @brief Draws world meshes and render-only overlays.
	 */
	void World::render()
	{
		DSE_WATCH();
		getCameraSystem().validateBinding();
		const glm::vec3 atmosphere_color = getPlanetSystem().getAtmosphereBackgroundColor(
			getCameraSystem().getWorldPosition());
		setClearColor(atmosphere_color);
		if(settings.planet_render_mode == PlanetRenderMode::scalar_field)
		{
			getScalarFieldPlanetRenderSystem().render();
		}
		else
		{
			getMeshOctreePlanetRenderSystem().renderPlanetTerrainMeshes();
		}
		getBuildObjectSystem().renderMeshes();
		system_container->bullet_render_system.render();
		system_container->human_render_system.render();
		getUnitSystem().renderSelectionIndicators();
		getUnitSystem().renderOrderIndicators();
		getControllerSystem().renderPreview();
		getUnitSystem().renderActivityLabels();
		setDepthRange(0.0f, 1.0f);
	}

}

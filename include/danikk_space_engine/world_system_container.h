#pragma once

#include <danikk_space_engine/point.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/build_object/system.h>
#include <danikk_space_engine/systems/build_part/system.h>
#include <danikk_space_engine/systems/bullet/system.h>
#include <danikk_space_engine/systems/bullet_render/system.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/environment/environment.h>
#include <danikk_space_engine/systems/faction/faction.h>
#include <danikk_space_engine/systems/human/system.h>
#include <danikk_space_engine/systems/human_render/system.h>
#include <danikk_space_engine/systems/mesh_generation/mesh_generation.h>
#include <danikk_space_engine/systems/physics/physics.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/mesh_octree_planet_render/system/system.h>
#include <danikk_space_engine/systems/scalar_field_planet_render/system.h>
#include <danikk_space_engine/systems/raycast/raycast.h>
#include <danikk_space_engine/systems/save/system.h>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/unit/unit.h>
#include <danikk_space_engine/systems/world_action/system.h>

namespace danikk_space_engine
{
	class World;

	/** @brief Owns World data containers and subsystems without exposing their headers through world.h. */
	struct WorldSystemContainer
	{
		TelemetrySystem telemetry;
		PointData point_data;
		WorldBodySystem world_body;
		BuildObjectSystem build_objects;
		BuildPartSystem build_parts;
		MeshGenerationSystem mesh_generation;
		EnvironmentSystem environment;
		PhysicsSystem physics;
		ControllerSystem controller;
		CameraSystem camera;
		BulletSystem bullet_system;
		BulletRenderSystem bullet_render_system;
		PlanetSystem planets;
		MeshOctreePlanetRenderSystem mesh_octree_planet_render;
		ScalarFieldPlanetRenderSystem scalar_field_planet_render_system;
		RaycastSystem raycasts;
		SaveSystem saves;
		FactionSystem factions;
		UnitSystem unit_system;
		HumanSystem humans;
		HumanRenderSystem human_render_system;
		WorldActionSystem world_actions;

		explicit WorldSystemContainer(World& world);
	};
}

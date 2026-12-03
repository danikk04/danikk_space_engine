#include <danikk_space_engine/systems/world_action/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/core/input.h>

#include <cmath>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/camera/camera.h>

#include <danikk_space_engine/systems/raycast/raycast.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr WorldBodyId no_dragged_body = static_cast<WorldBodyId>(-1);

		/**
		 * @brief Checks whether the body is eligible for the drag tool and has loaded geometry.
		 */
		bool canDragWorldBody(const World& world, WorldBodyId body_id)
		{
			if(!world.getWorldBodySystem().isWorldBodyActive(body_id))
			{
				return false;
			}

			if(world.getCameraSystem().getWorldBodyId() == body_id)
			{
				return false;
			}

			if(world.getPlanetSystem().isPlanetWorldBody(body_id))
			{
				return false;
			}
			return true;
		}

		/**
		 * @brief Clears drag.
		 */
		void clearDrag(ControllerSystem& controller)
		{
			controller.dragged_world_body_id = no_dragged_body;
			controller.dragged_body_distance = 0.0;
			controller.dragged_hit_offset = glm::dvec3(0.0);
		}
	}

	/**
	 * @brief Updates capture, distance, and rotation when the unified Drag action targets a WorldBody.
	 * @param world World providing camera transforms and target body resources.
	 * @param controller Local controller storing the captured body and local hit offset.
	 * @param hit Current raycast hit used to begin capture on a mouse press.
	 * @param enabled Whether the unified Drag action should process a WorldBody capture.
	 * @param mouse_down Whether the left mouse button is down.
	 * @param mouse_pressed Whether the left mouse button was pressed this frame.
	 * @param mouse_released Whether the left mouse button was released this frame.
	 * @param scroll_delta Wheel movement supplied while the mouse button is held.
	 * @param alt_pressed Changes wheel input from rotation to grab-distance adjustment.
	 * @param cursor_delta Mouse displacement used to rotate around camera-relative axes.
	 * On capture, stores the hit point relative to the body. The body origin is
	 * recomputed after rotation or distance changes so that the captured local
	 * point remains on the camera ray. Planet bodies and the body owning the camera
	 * are ineligible. Alt-wheel scales grab distance by 1.2 per wheel unit and
	 * clamps it to 0.5–10,000 world units.
	 * Normal wheel input rotates the body; Alt-wheel changes grab distance, and mouse movement
	 * rotates around camera-relative axes.
	 */
	void WorldActionSystem::tickWorldBodyDrag(
		World& world,
		ControllerSystem& controller,
		const RaycastHit& hit,
		bool enabled,
		bool mouse_down,
		bool mouse_pressed,
		bool mouse_released,
		float scroll_delta,
		bool alt_pressed,
		const vec2& cursor_delta)
	{
		if(!enabled || mouse_released || !mouse_down)
		{
			clearDrag(controller);
			return;
		}

		if(mouse_pressed)
		{
			clearDrag(controller);
			if(hit.hit && world.getWorldBodySystem().isWorldBodyActive(hit.body_id))
			{
				if(canDragWorldBody(world, hit.body_id))
				{
					const WorldBody& body = world.getWorldBodySystem().getWorldBody(hit.body_id);
					controller.dragged_world_body_id = hit.body_id;
					controller.dragged_body_distance = hit.distance;
					controller.dragged_hit_offset = glm::conjugate(body.rotation)
						* (hit.position - body.position);
				}
			}
		}

		const WorldBodyId body_id = controller.dragged_world_body_id;
		if(body_id == no_dragged_body)
		{
			return;
		}

		if(!canDragWorldBody(world, body_id))
		{
			clearDrag(controller);
			return;
		}

		WorldBody& body = world.getWorldBodySystem().getWorldBody(body_id);
		if(alt_pressed && scroll_delta != 0.0f)
		{
			controller.dragged_body_distance *= std::pow(1.2, static_cast<double>(scroll_delta));
			controller.dragged_body_distance = glm::clamp(controller.dragged_body_distance, 0.5, 10000.0);
		}
		else if(!alt_pressed && scroll_delta != 0.0f)
		{
			const glm::dvec3 axis = glm::normalize(glm::dvec3(world.getCameraSystem().getUp()));
			constexpr double half_angle_per_scroll = 3.14159265358979323846 / 24.0;
			const double half_angle = static_cast<double>(scroll_delta) * half_angle_per_scroll;
			const double sine = std::sin(half_angle);
			const glm::dquat camera_rotation(std::cos(half_angle), axis.x * sine, axis.y * sine, axis.z * sine);
			body.rotation = glm::normalize(camera_rotation * body.rotation);
		}
		if(alt_pressed && (cursor_delta.x != 0.0f || cursor_delta.y != 0.0f))
		{
			const glm::dvec3 camera_up = glm::normalize(glm::dvec3(world.getCameraSystem().getUp()));
			const glm::dvec3 camera_right = glm::normalize(glm::dvec3(world.getCameraSystem().getRight()));
			const double yaw_half_angle = -static_cast<double>(cursor_delta.x) * 0.5;
			const double pitch_half_angle = -static_cast<double>(cursor_delta.y) * 0.5;
			const glm::dquat yaw_rotation(
				std::cos(yaw_half_angle),
				camera_up.x * std::sin(yaw_half_angle),
				camera_up.y * std::sin(yaw_half_angle),
				camera_up.z * std::sin(yaw_half_angle));
			const glm::dquat pitch_rotation(
				std::cos(pitch_half_angle),
				camera_right.x * std::sin(pitch_half_angle),
				camera_right.y * std::sin(pitch_half_angle),
				camera_right.z * std::sin(pitch_half_angle));
			body.rotation = glm::normalize(pitch_rotation * yaw_rotation * body.rotation);
		}

		const glm::dvec3 target = world.getCameraSystem().getWorldPosition()
			+ glm::dvec3(world.getCameraSystem().getFront()) * controller.dragged_body_distance;
		body.position = target - body.rotation * controller.dragged_hit_offset;
	}

	void WorldActionSystem::tickDragAction(World& world, ControllerSystem& controller,
		const RaycastHit& hit, bool enabled, bool mouse_down, bool mouse_pressed, bool mouse_released,
		float scroll_delta,
		bool alt_pressed, const vec2& cursor_delta)
	{
		tickHumanDrag(world, controller, hit, enabled, mouse_down, mouse_pressed, mouse_released,
			alt_pressed ? scroll_delta : 0.0f, alt_pressed);
		const bool dragging_human = controller.dragged_human_id != static_cast<HumanId>(-1);
		tickWorldBodyDrag(world, controller, hit, enabled && !dragging_human,
			mouse_down, mouse_pressed, mouse_released, scroll_delta, alt_pressed, cursor_delta);
	}

	bool WorldActionSystem::dragActionOwnsCamera(const ControllerSystem&, bool left_mouse_down, bool alt_pressed)
	{
		return left_mouse_down && alt_pressed;
	}
}

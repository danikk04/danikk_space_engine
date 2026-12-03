#include <cmath>
#include <danikk_space_engine/systems/world_body/system.h>

#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/systems/world_action/system.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/systems/human/human.h>
#include <danikk_space_engine/assets/minecraft_skin.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/faction/faction.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/math/ray.h>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/human/system.h>

#include <danikk_space_engine/systems/raycast/raycast.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr HumanId no_human = static_cast<HumanId>(-1);
		constexpr HumanSkinId human_spawn_skin_ids[] = {
			human_skin_ids::usmc_marpat_woodland,
			human_skin_ids::reimu_hakurei,
			human_skin_ids::marisa_kirisame,
			human_skin_ids::tsumi_bukuro};

		/** @brief Keeps Tsumi-bukuro in the pirate faction and other spawn choices in the player faction. */
		FactionId getHumanSpawnFaction(HumanSkinId skin_id)
		{
			return skin_id == human_skin_ids::tsumi_bukuro
				? base_faction_ids::pirates : base_faction_ids::player;
		}

		/**
		 * @brief Restores the captured human's ground-follow setting and clears drag state.
		 * @param world World used to look up the human.
		 * @param controller Controller state whose human capture fields are reset.
		 * If the captured slot is still active and still represents a human, its
		 * saved follow_ground value is restored before the IDs and distance are reset.
		 */
		void clearHumanDrag(World& world, ControllerSystem& controller)
		{
			if(HumanData* human = world.getHumanSystem().findHuman(controller.dragged_human_id))
				human->follow_ground = controller.dragged_human_followed_ground;
			controller.dragged_human_id = no_human;
			controller.dragged_human_distance = 0.0;
			controller.dragged_human_followed_ground = true;
		}

		/**
		 * @brief Creates an NPC slightly above a valid surface hit with a body-relative up axis.
		 * @param world World receiving the NPC.
		 * @param hit Raycast result used to find the owning body and spawn location.
		 * Planet up is radial from the body center; other bodies use the hit normal.
		 * Hits with an invalid normal or a slope facing away from the chosen up axis
		 * are rejected. The hit must satisfy dot(up, local_normal) >= 0.5; the
		 * human's feet are placed 0.02 m above the hit before createNpc() offsets
		 * its center by half the configured height.
		 */
		void spawnHumanAtHit(World& world, const RaycastHit& hit,
			HumanSkinId skin_id, FactionId faction_id)
		{
			if(!world.getWorldBodySystem().isWorldBodyActive(hit.body_id))
			{
				return;
			}
			const WorldBodyId body_id = hit.body_id;
			const WorldBody& body = world.getWorldBodySystem().getWorldBody(body_id);
			const glm::dquat inverse_rotation = glm::conjugate(body.rotation);
			const glm::dvec3 local_position = inverse_rotation * (hit.position - body.position);
			vec3 up = vec3(inverse_rotation * glm::dvec3(hit.normal));
			if(world.getPlanetSystem().isPlanetWorldBody(body_id))
			{
				if(glm::length(local_position) < 1e-6)
				{
					return;
				}
				up = vec3(glm::normalize(local_position));
			}
			if(glm::length(up) < 1e-6f)
			{
				return;
			}
			up = glm::normalize(up);
			const vec3 local_normal = vec3(inverse_rotation * glm::dvec3(hit.normal));
			if(glm::dot(up, local_normal) < 0.5f)
			{
				return;
			}
			const glm::dvec3 forward_local = inverse_rotation
				* (world.getCameraSystem().getWorldPosition() - hit.position);
			const vec3 forward = glm::length(forward_local) > 1e-12
				? vec3(glm::normalize(forward_local)) : vec3(0.0f);
			const HumanId human_id = world.getHumanSystem().createNpc(body_id,
				local_position + glm::dvec3(up) * 0.02, up, forward, faction_id);
			if(HumanData* human = world.getHumanSystem().findHuman(human_id))
			{
				human->appearance.skin_id = skin_id;
			}
		}
	}

	bool WorldActionSystem::handleHumanSpawnInput(ControllerSystem& controller, bool alt_pressed,
		bool control_pressed, bool shift_pressed, float scroll_delta)
	{
		if(control_pressed || scroll_delta == 0.0f)
		{
			return false;
		}
		int32 wheel_steps = static_cast<int32>(std::round(scroll_delta));
		wheel_steps = glm::clamp(wheel_steps, -5, 5);
		if(wheel_steps == 0)
		{
			return false;
		}
		if(alt_pressed)
		{
			size_t selected_index = 0;
			for(size_t index = 0; index < sizeof(human_spawn_skin_ids) / sizeof(human_spawn_skin_ids[0]); ++index)
			{
				if(human_spawn_skin_ids[index] == controller.selected_human_skin_id)
				{
					selected_index = index;
					break;
				}
			}
			const int skin_count = static_cast<int>(sizeof(human_spawn_skin_ids) / sizeof(human_spawn_skin_ids[0]));
			int next_index = (static_cast<int>(selected_index) + wheel_steps) % skin_count;
			if(next_index < 0)
			{
				next_index += skin_count;
			}
			controller.selected_human_skin_id = human_spawn_skin_ids[next_index];
			return true;
		}
		uint8& count = shift_pressed ? controller.human_spawn_rows : controller.human_spawn_columns;
		count = static_cast<uint8>(glm::clamp(static_cast<int32>(count) + wheel_steps, 1, 5));
		return true;
	}

	bool WorldActionSystem::getHumanSpawnHit(World& world, const RaycastHit& center_hit,
		const ControllerSystem& controller, uint8 column, uint8 row, RaycastHit& placement_hit)
	{
		if(!center_hit.hit || !world.getWorldBodySystem().isWorldBodyActive(center_hit.body_id)
			|| glm::length(center_hit.normal) <= 1e-6f)
		{
			return false;
		}
		const vec3 surface_up = glm::normalize(center_hit.normal);
		const vec3 camera_front = world.getCameraSystem().getFront();
		vec3 row_axis = camera_front - surface_up * glm::dot(camera_front, surface_up);
		vec3 right_axis = world.getCameraSystem().getRight()
			- surface_up * glm::dot(world.getCameraSystem().getRight(), surface_up);
		if(glm::length(right_axis) <= 1e-6f)
		{
			if(glm::length(row_axis) <= 1e-6f)
			{
				return false;
			}
			right_axis = glm::cross(glm::normalize(row_axis), surface_up);
		}
		right_axis = glm::normalize(right_axis);
		row_axis -= right_axis * glm::dot(row_axis, right_axis);
		if(glm::length(row_axis) <= 1e-6f)
		{
			row_axis = glm::cross(surface_up, right_axis);
		}
		row_axis = glm::normalize(row_axis);
		constexpr double spacing = 1.5;
		const double column_offset = (static_cast<double>(column)
			- static_cast<double>(controller.human_spawn_columns - 1) * 0.5) * spacing;
		const double row_offset = (static_cast<double>(row)
			- static_cast<double>(controller.human_spawn_rows - 1) * 0.5) * spacing;
		const glm::dvec3 approximate_position = center_hit.position
			+ glm::dvec3(right_axis) * column_offset + glm::dvec3(row_axis) * row_offset;
		constexpr float probe_height = 8.0f;
		placement_hit = world.getRaycastSystem().castBody(center_hit.body_id,
			approximate_position + glm::dvec3(surface_up * probe_height), -surface_up, probe_height * 2.0f);
		return placement_hit.hit && placement_hit.body_id == center_hit.body_id;
	}

	void WorldActionSystem::spawnHumanGroup(World& world, const ControllerSystem& controller,
		const RaycastHit& center_hit, HumanSkinId skin_id, FactionId faction_id)
	{
		for(uint8 row = 0; row < controller.human_spawn_rows; ++row)
		{
			for(uint8 column = 0; column < controller.human_spawn_columns; ++column)
			{
				RaycastHit placement_hit;
				if(getHumanSpawnHit(world, center_hit, controller, column, row, placement_hit))
				{
					spawnHumanAtHit(world, placement_hit, skin_id, faction_id);
				}
			}
		}
	}

	void WorldActionSystem::drawHumanGroupPlacementEffect(World& world, const ControllerSystem& controller,
		const RaycastHit& center_hit, HumanSkinId skin_id)
	{
		for(uint8 row = 0; row < controller.human_spawn_rows; ++row)
		{
			for(uint8 column = 0; column < controller.human_spawn_columns; ++column)
			{
				RaycastHit placement_hit;
				if(getHumanSpawnHit(world, center_hit, controller, column, row, placement_hit))
				{
					drawHumanPlacementEffect(world, placement_hit, skin_id);
				}
			}
		}
	}

	WorldActionResult WorldActionSystem::applyCreateHuman(World& world, const RaycastHit& hit, const vec3&, uint8)
	{
		const ControllerSystem& controller = world.getControllerSystem();
		spawnHumanGroup(world, controller, hit, controller.selected_human_skin_id,
			getHumanSpawnFaction(controller.selected_human_skin_id));
		return WorldActionResult();
	}

	/**
	 * @brief Captures the nearest ray-hit human capsule and moves its point in front of the camera.
	 * @param world World used for ray tests, transforms, and resource access.
	 * @param controller Local controller storing the dragged human IDs and distance.
	 * @param hit Nearest surface raycast hit, used to prevent selecting a human through geometry.
	 * @param enabled Whether the unified Drag action should process a human capture.
	 * @param mouse_down Whether the left mouse button is down.
	 * @param mouse_pressed Whether the left mouse button was pressed this frame.
	 * @param mouse_released Whether the left mouse button was released this frame.
	 * @param scroll_delta Wheel movement changes distance only while Alt is held.
	 * @param alt_pressed Enables wheel distance adjustment.
	 * On press, capsule intersections are considered only when closer than the
	 * surface hit. While captured, ground-follow is disabled and the human point
	 * moves to the camera-relative target.
	 * Alt-wheel multiplies the retained distance by 1.2 per wheel unit and clamps
	 * it to 0.5–10,000 world units. Releasing the button or disabling this action
	 * restores the ground-follow value saved when capture began.
	 */
	void WorldActionSystem::tickHumanDrag(World& world, ControllerSystem& controller,
		const RaycastHit& hit, bool enabled, bool mouse_down, bool mouse_pressed,
		bool mouse_released, float scroll_delta, bool alt_pressed)
	{
		if(!enabled || mouse_released || !mouse_down)
		{
			clearHumanDrag(world, controller);
			return;
		}

		if(mouse_pressed)
		{
			clearHumanDrag(world, controller);
			const glm::dvec3 ray_origin = world.getCameraSystem().getWorldPosition();
			const glm::dvec3 ray_direction = glm::normalize(glm::dvec3(world.getCameraSystem().getFront()));
			double closest_distance = hit.hit ? hit.distance : 10000.0;
			for(const HumanData& human : world.getHumanSystem().getHumans())
			{
				if(!world.getWorldBodySystem().isWorldBodyActive(human.world_body_id))
				{
					continue;
				}
				const WorldBody& body = world.getWorldBodySystem().getWorldBody(human.world_body_id);
				const glm::dvec3 center = world.getHumanSystem().getWorldPosition(human);
				const glm::dvec3 up = glm::normalize(body.rotation * glm::dvec3(human.up));
				double distance = 0.0;
				const double radius = static_cast<double>(human.getHeight()) * 0.14;
				if(intersectRayCapsule(ray_origin, ray_direction, center, up,
					human.getHeight(), radius, distance) && distance < closest_distance)
				{
					closest_distance = distance;
					controller.dragged_human_id = human.id;
					controller.dragged_human_distance = distance;
					controller.dragged_human_followed_ground = human.follow_ground;
				}
			}
			if(HumanData* human = world.getHumanSystem().findHuman(controller.dragged_human_id))
			{
				human->follow_ground = false;
			}
		}

		if(controller.dragged_human_id == no_human)
		{
			return;
		}
		HumanData* human = world.getHumanSystem().findHuman(controller.dragged_human_id);
		if(human == nullptr)
		{
			clearHumanDrag(world, controller);
			return;
		}

		if(alt_pressed && scroll_delta != 0.0f)
		{
			controller.dragged_human_distance *= std::pow(1.2, static_cast<double>(scroll_delta));
			controller.dragged_human_distance = glm::clamp(controller.dragged_human_distance, 0.5, 10000.0);
		}
		if(!world.getWorldBodySystem().isWorldBodyActive(human->world_body_id))
		{
			clearHumanDrag(world, controller);
			return;
		}
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(human->world_body_id);
		const glm::dvec3 target = world.getCameraSystem().getWorldPosition()
			+ glm::dvec3(world.getCameraSystem().getFront()) * controller.dragged_human_distance;
		const glm::dvec3 body_local_target = glm::conjugate(body.rotation) * (target - body.position);
		human->body_local_position = body_local_target;
	}

	void WorldActionSystem::drawHumanPlacementEffect(World& world, const RaycastHit& hit, HumanSkinId skin_id)
	{
		if(!hit.hit || !world.getWorldBodySystem().isWorldBodyActive(hit.body_id))
		{
			return;
		}
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(hit.body_id);
		const glm::dquat inverse_rotation = glm::conjugate(body.rotation);
		const glm::dvec3 local_position = inverse_rotation * (hit.position - body.position);
		vec3 up = vec3(inverse_rotation * glm::dvec3(hit.normal));
		if(world.getPlanetSystem().isPlanetWorldBody(hit.body_id))
		{
			if(glm::length(local_position) <= 1e-6)
			{
				return;
			}
			up = vec3(glm::normalize(local_position));
		}
		if(glm::length(up) <= 1e-6f)
		{
			return;
		}
		up = glm::normalize(up);
		const vec3 local_normal = vec3(inverse_rotation * glm::dvec3(hit.normal));
		if(glm::dot(up, local_normal) < 0.5f)
		{
			return;
		}
		const glm::dvec3 forward_local = inverse_rotation
			* (world.getCameraSystem().getWorldPosition() - hit.position);
		const vec3 forward = glm::length(forward_local) > 1e-12
			? vec3(glm::normalize(forward_local)) : vec3(0.0f);
		HumanState preview_human;
		preview_human.up = up;
		preview_human.setInitialForward(forward);
		preview_human.appearance.skin_id = skin_id;
		const float height = preview_human.getHeight();
		const glm::dvec3 feet_position = local_position + glm::dvec3(up) * 0.02;
		const glm::dvec3 center_world = body.position
			+ body.rotation * (feet_position + glm::dvec3(up) * (static_cast<double>(height) * 0.5));
		const glm::dvec3 world_up = body.rotation * glm::dvec3(up);
		glm::dvec3 world_forward = body.rotation * glm::dvec3(preview_human.getForward());
		world_forward -= world_up * glm::dot(world_forward, world_up);
		if(glm::length(world_forward) <= 1e-6)
		{
			return;
		}
		world_forward = glm::normalize(world_forward);
		const glm::dvec3 world_right = glm::normalize(glm::cross(world_forward, world_up));
		mat4 orientation(1.0f);
		orientation[0] = glm::vec4(world_right, 0.0);
		orientation[1] = glm::vec4(world_forward, 0.0);
		orientation[2] = glm::vec4(world_up, 0.0);
		const mat4 body_matrix = glm::translate(mat4(1.0f),
			vec3(center_world - world.getCameraSystem().getWorldPosition())) * orientation;
		const mat4 feet_matrix = body_matrix
			* glm::translate(mat4(1.0f), vec3(0.0f, 0.0f, -0.5f))
			* glm::scale(mat4(1.0f), vec3(height));
		drawHumanAppearance(preview_human, feet_matrix, vec4(0.08f, 0.35f, 1.0f, 0.55f));
	}

	void WorldActionSystem::drawHumanEffect(World& world, const ControllerSystem& controller, const RaycastHit& hit)
	{
		drawHumanGroupPlacementEffect(world, controller, hit, controller.selected_human_skin_id);
	}
}

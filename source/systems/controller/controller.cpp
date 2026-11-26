#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/world_action/system.h>
#include <danikk_space_engine/systems/planet/system.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/world.h>
#include <danikk_space_engine/config.h>
#include <danikk_space_engine/assets/human_skin.h>
#include <danikk_space_engine/systems/human/human.h>
#include <danikk_space_engine/effects/world_body_preview.h>
#include <danikk_space_engine/assets/collection.h>
#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_engine/texture_methods.h>
#include <danikk_framework/log.h>

#include <danikk_space_engine/systems/world_body/world_body.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/systems/raycast/raycast.h>

namespace danikk_space_engine
{
	void ControllerSystem::init()
	{
		danikk_framework::formatLogInfo("Init ControllerSystem");
		is_bound = false;
	}
	void ControllerSystem::shutdown()
	{
		danikk_framework::formatLogInfo("Shutdown ControllerSystem");
		unbind();
	}
	/** @brief Resets controller state and enables control of the active camera. */
	void ControllerSystem::reset()
	{
		is_bound = true;
		mode = PlayerMode::god;
		active_action_id = no_world_action;
		selected_hotbar_slot = 0;
		for(WorldActionId& entry_id : hotbar_action_ids)
		{
			entry_id = 0;
		}
		world_action_catalog_open = false;
		build_part_size = vec3(1.0f);
		human_spawn_columns = 1;
		human_spawn_rows = 1;
		selected_human_skin_id = human_skin_ids::usmc_marpat_woodland;
		build_part_size_axis = 2;
		build_part_size_scroll_accumulator = 0.0f;
		build_part_rotation_step = 0;
		build_part_rotation_scroll_accumulator = 0.0f;
		selected_unit_refs.clear();
		camera_movement_speed = 1.0f;
		dragged_world_body_id = static_cast<WorldBodyId>(-1);
		dragged_body_distance = 0.0;
		dragged_hit_offset = glm::dvec3(0.0);
		dragged_human_id = static_cast<HumanId>(-1);
		dragged_human_distance = 0.0;
		dragged_human_followed_ground = true;
	}

	/** @brief Returns whether local control is enabled and the camera remains active. */
	bool ControllerSystem::controls() const
	{
		return is_bound && world.getCameraSystem().isActive();
	}

	/** @brief Releases world ownership and transient selections before the world is destroyed. */
	void ControllerSystem::unbind()
	{
		if(!is_bound)
		{
			return;
		}
		is_bound = false;
		selected_unit_refs.clear();
		dragged_world_body_id = static_cast<WorldBodyId>(-1);
		dragged_human_id = static_cast<HumanId>(-1);
	}

	/** @copydoc ControllerSystem::renderPreview */
	void ControllerSystem::renderPreview() const
	{
		DSE_WATCH();
		if(!settings.show_world_body_preview)
		{
			return;
		}
		if(getActiveAction().effect == nullptr)
		{
			return;
		}

		static_asset_collection.base3d_shader.use(true);
		setViewMatrix(glm::lookAt(vec3(0.0f), world.getCameraSystem().getFront(), world.getCameraSystem().getUp()));
		setProjectionMatrix(glm::perspective(glm::radians(world.getCameraSystem().vertical_fov_degrees),
			screen_ratio_gz, world.getCameraSystem().near_clip_distance, world.getCameraSystem().far_clip_distance));
		const RaycastHit hit = world.getRaycastSystem().castFromCamera();
		world.getWorldActionSystem().drawEffect(active_action_id, *this, hit);
	}
}

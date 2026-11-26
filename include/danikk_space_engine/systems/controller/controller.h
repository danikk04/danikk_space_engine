#pragma once

#include <danikk_space_engine/fwd.h>
#include <danikk_space_engine/systems/world_action/system.h>
#include <danikk_framework/dynamic_array.h>

namespace danikk_space_engine
{
	/** @brief Player interaction mode, selected with the slash key. */
	enum class PlayerMode : uint8
	{
		god,
		commander
	};

	/** @brief Identity of a selected human incarnation, protected from slot reuse. */
	struct SelectedUnitRef
	{
		HumanId human_id = static_cast<HumanId>(-1);
		uint64 generation_id = 0;
	};

	/**
	 * @brief Owns local player input, selection, tools, and the point currently under control.
	 *
	 * Controller state is independent from point-component storage. The same command system can later
	 * receive commands from local input or a network session.
	 */
	class ControllerSystem
	{
		/** @brief Input values sampled once and shared by the controller's tick stages. */
		struct InputState
		{
			int left_mouse_state = 0;
			bool alt_pressed = false;
			bool control_pressed = false;
			bool shift_pressed = false;
			bool left_mouse_down = false;
			bool action_consumed_scroll = false;
			float mouse_scroll_delta = 0.0f;
			vec2 cursor_delta = vec2(0.0f);
		};

		/** @brief Owning World whose input and camera this system controls. */
		World& world;
		/** @brief Whether local control has been enabled for the active camera. */
		bool is_bound = false;
		/** @brief Removes stale, dead, or no-longer-player-owned selection references. */
		void validateSelectedUnits();
		/** @brief Selects the nearest visible player-faction human intersected by the camera ray. */
		bool selectOwnHumanUnderCursor(const RaycastHit& surface_hit, bool shift_pressed);
		/** @brief Toggles the player interaction mode when the slash key is pressed. */
		void handleModeInput();
		/** @brief Samples keyboard modifiers and mouse values for the current tick. */
		InputState readInputState() const;
		/** @brief Routes scroll input to the selected action. */
		void handleWorldActionInput(InputState& input);
		/** @brief Selects the hotbar command matching a pressed number key. */
		void handleHotbarInput(const InputState& input);
		/** @brief Applies camera rotation, roll, movement, and speed controls from sampled input. */
		void handleCameraInput(const InputState& input);
		/** @brief Keeps camera radial up and tangent heading aligned with its owning WorldBody. */
		void updateCameraSurfaceFrame();
		/** @brief Performs raycast selection, drag handling, and active world action execution. */
		void handleWorldInteraction(const InputState& input);

	public:
		/** @brief Logs initialization of the controller subsystem. */
		void init();
		/** @brief Clears controller bindings and logs subsystem shutdown. */
		void shutdown();
		/** @brief Current interaction mode. */
		PlayerMode mode = PlayerMode::god;
		/** @brief Index of the active world-action entry; zero is the inert entry. */
		WorldActionId active_action_id = no_world_action;
		/** @brief Selected hotbar slot in row-major order, starting at the bottom-left. */
		uint32 selected_hotbar_slot = 0;
		/** @brief World action assigned to each of the 36 hotbar slots. */
		WorldActionId hotbar_action_ids[36]{};
		/** @brief Whether the modal world-action catalog is open. */
		bool world_action_catalog_open = false;
		/** @brief Current placement dimensions for BuildPart, in metres. */
		vec3 build_part_size = vec3(1.0f);
		/** @brief Number of humans placed across one row by the selected human action. */
		uint8 human_spawn_columns = 1;
		/** @brief Number of rows used by the selected human action. */
		uint8 human_spawn_rows = 1;
		/** @brief Selected human appearance for the unified human-spawn action; Alt-wheel cycles this value. */
		HumanSkinId selected_human_skin_id = static_cast<HumanSkinId>(1);
		/** @brief BuildPart dimension axis adjusted by Shift plus mouse wheel. */
		uint8 build_part_size_axis = 2;
		/** @brief Fractional wheel delta retained for dimension adjustments. */
		float build_part_size_scroll_accumulator = 0.0f;
		/** @brief Quarter-turn angle around the placement normal, in [0, 3]. */
		uint8 build_part_rotation_step = 0;
		/** @brief Fractional wheel delta retained for placement rotation. */
		float build_part_rotation_scroll_accumulator = 0.0f;
		/** @brief Selected player-faction humans in Commander mode. */
		DynamicArray<SelectedUnitRef> selected_unit_refs;
		/** @brief Camera travel speed in world units per second. */
		float camera_movement_speed = 1.0f;
		/** @brief WorldBody currently held by the drag action. */
		WorldBodyId dragged_world_body_id = static_cast<WorldBodyId>(-1);
		/** @brief Camera-to-hit distance retained while dragging a WorldBody. */
		double dragged_body_distance = 0.0;
		/** @brief Hit offset from a dragged body's origin. */
		glm::dvec3 dragged_hit_offset = glm::dvec3(0.0);
		/** @brief HumanSystem identity of the person captured by the drag action. */
		HumanId dragged_human_id = static_cast<HumanId>(-1);
		/** @brief Camera-to-human distance retained while dragging. */
		double dragged_human_distance = 0.0;
		/** @brief Saved follow-ground setting restored after the human drag ends. */
		bool dragged_human_followed_ground = true;

		/** @brief Enables local control for the active camera and resets transient input state. */
		void reset();
		/** @brief Returns the active world-action definition. */
		const WorldActionDefinition& getActiveAction() const;
		/** @brief Returns whether this controller and its camera are bound. */
		bool controls() const;
		/** @brief Releases controller state and transient selections. */
		void unbind();
		/** @brief Processes local input and applies the selected command to the world. */
		void tick();
		/** @brief Draws the placement or unit-spawn preview selected by the active world action. */
		void renderPreview() const;

		/** @brief Binds this controller to its owning World. */
		explicit ControllerSystem(World& world) : world(world) {}
		/** @brief Selects a hotbar slot and activates its assigned command. */
		void selectHotbarSlot(uint32 slot_index);
		/** @brief Assigns a catalog command to the selected hotbar slot and activates it. */
		void selectWorldAction(WorldActionId entry_id);
	};

}

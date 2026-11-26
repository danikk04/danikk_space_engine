#include <cmath>

#include <danikk_space_engine/systems/telemetry/telemetry.h>
#include <danikk_space_engine/systems/controller/controller.h>
#include <danikk_space_engine/systems/world_action/system.h>
#include <danikk_space_engine/systems/camera/camera.h>
#include <danikk_space_engine/world.h>

#include <danikk_engine/input.h>
#include <danikk_framework/log.h>

#include <danikk_space_engine/systems/raycast/raycast.h>
#include <danikk_space_engine/systems/world_body/system.h>
#include <danikk_space_engine/systems/world_body/world_body.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr bool enable_world_action_logs = true;
	}

	void ControllerSystem::handleModeInput()
	{
		DSE_PROFILE_CONTROLLER()
		if(getKeyboardState(keyboard_buttons::slash) == button_states::press)
			mode = mode == PlayerMode::god ? PlayerMode::commander : PlayerMode::god;
	}

	ControllerSystem::InputState ControllerSystem::readInputState() const
	{
		DSE_PROFILE_CONTROLLER()
		InputState input;
		const int left_alt_state = getKeyboardState(keyboard_buttons::left_alt);
		const int right_alt_state = getKeyboardState(keyboard_buttons::right_alt);
		const int left_control_state = getKeyboardState(keyboard_buttons::left_control);
		const int right_control_state = getKeyboardState(keyboard_buttons::right_control);
		const int left_shift_state = getKeyboardState(keyboard_buttons::left_shift);
		const int right_shift_state = getKeyboardState(keyboard_buttons::right_shift);
		input.left_mouse_state = getMouseState(mouse_buttons::left);
		input.left_mouse_down = input.left_mouse_state == button_states::press
			|| input.left_mouse_state == button_states::hold;
		input.mouse_scroll_delta = getMouseScrollDelta();
		input.cursor_delta = getCursorDelta() * getMouseSensivity();
		input.alt_pressed = left_alt_state == button_states::press
			|| left_alt_state == button_states::hold
			|| right_alt_state == button_states::press
			|| right_alt_state == button_states::hold;
		input.control_pressed = left_control_state == button_states::press
			|| left_control_state == button_states::hold
			|| right_control_state == button_states::press
			|| right_control_state == button_states::hold;
		input.shift_pressed = left_shift_state == button_states::press
			|| left_shift_state == button_states::hold
			|| right_shift_state == button_states::press
			|| right_shift_state == button_states::hold;
		return input;
	}

	void ControllerSystem::handleWorldActionInput(InputState& input)
	{
		DSE_PROFILE_CONTROLLER()
		input.action_consumed_scroll = world.getWorldActionSystem().handleInput(active_action_id, *this,
			input.alt_pressed, input.control_pressed, input.shift_pressed, input.mouse_scroll_delta);
	}

	void ControllerSystem::handleHotbarInput(const InputState& input)
	{
		DSE_PROFILE_CONTROLLER()
		if(input.alt_pressed || (input.control_pressed && input.shift_pressed))
		{
			return;
		}
		constexpr int hotbar_key_codes[12] =
		{
			keyboard_buttons::number1, keyboard_buttons::number2, keyboard_buttons::number3,
			keyboard_buttons::number4, keyboard_buttons::number5, keyboard_buttons::number6,
			keyboard_buttons::number7, keyboard_buttons::number8, keyboard_buttons::number9,
			keyboard_buttons::number0, keyboard_buttons::minus, keyboard_buttons::equal
		};
		const uint32 row_offset = input.control_pressed ? 24 : (input.shift_pressed ? 12 : 0);
		for(uint32 index = 0; index < 12; ++index)
			if(getKeyboardState(hotbar_key_codes[index]) == button_states::press)
			{
				selectHotbarSlot(row_offset + index);
				break;
			}
	}

	void ControllerSystem::handleCameraInput(const InputState& input)
	{
		DSE_PROFILE_CONTROLLER()
		CameraSystem& camera = world.getCameraSystem();
		if(!camera.isActive())
		{
			return;
		}
		const bool has_controller = controls();
		if(has_controller && input.control_pressed && input.mouse_scroll_delta != 0.0f)
			camera_movement_speed = glm::clamp(
				camera_movement_speed * std::pow(1.25f, input.mouse_scroll_delta), 0.01f, 1000000.0f);

		updateCameraSurfaceFrame();
		const bool drag_rotation_mode = has_controller
			&& world.getWorldActionSystem().ownsCameraInput(active_action_id, *this,
				input.left_mouse_down, input.alt_pressed);
		if(!drag_rotation_mode)
		{
			const float roll_cos = cos(camera.rotation.z);
			const float roll_sin = sin(camera.rotation.z);
			camera.rotation.x += input.cursor_delta.x * roll_cos + input.cursor_delta.y * roll_sin;
			camera.rotation.y += -input.cursor_delta.x * roll_sin + input.cursor_delta.y * roll_cos;
			camera.rotation.y = glm::clamp(camera.rotation.y,
				-pi_half + 0.0001f, pi_half - 0.0001f);
		}

		const float frame_delay = getTargetFrameDelay();
		const float roll_delta = 1.5f * frame_delay;
		const int q_state = getKeyboardState(keyboard_buttons::q);
		if(q_state == button_states::press || q_state == button_states::hold)
			camera.rotation.z -= roll_delta;
		const int e_state = getKeyboardState(keyboard_buttons::e);
		if(e_state == button_states::press || e_state == button_states::hold)
			camera.rotation.z += roll_delta;

		const float speed = (has_controller ? camera_movement_speed : 1.0f) * frame_delay;
		vec3 direction(0.0f);
		if(getKeyboardState(keyboard_buttons::w))
		{
			direction += camera.getFront();
		}
		if(getKeyboardState(keyboard_buttons::s))
		{
			direction -= camera.getFront();
		}
		if(getKeyboardState(keyboard_buttons::a))
		{
			direction -= camera.getRight();
		}
		if(getKeyboardState(keyboard_buttons::d))
		{
			direction += camera.getRight();
		}
		camera.moveBodyLocal(glm::dvec3(direction * speed));
		updateCameraSurfaceFrame();
	}

	/** @copydoc ControllerSystem::updateCameraSurfaceFrame */
	void ControllerSystem::updateCameraSurfaceFrame()
	{
		CameraSystem& camera = world.getCameraSystem();
		if(!world.getWorldBodySystem().isWorldBodyActive(camera.getWorldBodyId()))
		{
			return;
		}
		const WorldBody& body = world.getWorldBodySystem().getWorldBody(camera.getWorldBodyId());
		const glm::dvec3 radial = camera.getWorldPosition() - body.position;
		const double radial_length = glm::length(radial);
		if(radial_length <= 0.000001)
		{
			return;
		}

		const vec3 new_up = vec3(radial / radial_length);
		const vec3 old_up = glm::normalize(camera.surface_up);
		const vec3 transport_axis = glm::cross(old_up, new_up);
		const float sine = glm::length(transport_axis);
		const float cosine = glm::clamp(glm::dot(old_up, new_up), -1.0f, 1.0f);
		if(sine > 0.000001f)
		{
			const float angle = atan2(sine, cosine);
			const mat4 transport = glm::rotate(mat4(1.0f), angle, transport_axis / sine);
			camera.yaw_reference_forward = vec3(transport * vec4(camera.yaw_reference_forward, 0.0f));
		}
		else if(cosine < 0.0f)
		{
			camera.yaw_reference_forward = -camera.yaw_reference_forward;
		}

		camera.surface_up = new_up;
		camera.yaw_reference_forward -= camera.surface_up
			* glm::dot(camera.yaw_reference_forward, camera.surface_up);
		const float forward_length = glm::length(camera.yaw_reference_forward);
		if(forward_length <= 0.000001f)
		{
			const vec3 reference_axis = glm::abs(camera.surface_up.z) < 0.9f
				? vec3(0.0f, 0.0f, 1.0f) : vec3(1.0f, 0.0f, 0.0f);
			camera.yaw_reference_forward = glm::normalize(
				reference_axis - camera.surface_up * glm::dot(reference_axis, camera.surface_up));
		}
		else camera.yaw_reference_forward /= forward_length;
	}

	void ControllerSystem::handleWorldInteraction(const InputState& input)
	{
		DSE_PROFILE_CONTROLLER()
		const float action_mouse_scroll_delta = input.control_pressed || input.action_consumed_scroll
			? 0.0f : input.mouse_scroll_delta;
		const WorldActionDefinition& active_action = getActiveAction();
		const bool has_continuous_behavior = active_action.tick != nullptr;
		RaycastHit hit;
		if(input.left_mouse_state == button_states::press)
			hit = world.getRaycastSystem().castFromCamera();
		const bool unit_selection_click = input.left_mouse_state == button_states::press
			&& !(mode == PlayerMode::god && has_continuous_behavior)
			&& selectOwnHumanUnderCursor(hit, input.shift_pressed);
		world.getWorldActionSystem().tick(active_action_id, *this, hit,
			mode == PlayerMode::god && input.left_mouse_down, input.left_mouse_state,
			action_mouse_scroll_delta, input.alt_pressed, input.cursor_delta);
		if(mode == PlayerMode::god && !unit_selection_click
			&& active_action.handler != nullptr && input.left_mouse_state == button_states::press)
		{
			if constexpr(enable_world_action_logs)
				danikk_framework::formatLogInfo(
					"World action used: id=% position=(%,%,%) hit=% terrain=%",
					active_action_id, hit.position.x, hit.position.y, hit.position.z,
					hit.hit, hit.hit_terrain);
			world.getWorldActionSystem().apply(active_action_id, hit, build_part_size, build_part_rotation_step);
		}
	}

	/**
	 * @brief Polls local input, updates controller settings, and dispatches world action actions.
	 *
	 * Ctrl-wheel changes camera speed. For BuildPart actions, Shift-wheel selects the dimension
	 * axis and the unmodified wheel rotates placement; for human actions, the wheel changes group
	 * columns, Shift-wheel changes rows, and Alt-wheel changes the selected human. Number keys select hotbar slots, while mouse input
	 * drives selection, world actions, and drag actions.
	 */
	void ControllerSystem::tick()
	{
		DSE_WATCH();
		const bool has_controller = controls();
		if(!world.getCameraSystem().isActive())
		{
			return;
		}
		if(has_controller && world_action_catalog_open)
		{
			return;
		}
		InputState input = readInputState();
		handleCameraInput(input);
		if(!has_controller)
		{
			return;
		}
		validateSelectedUnits();
		handleModeInput();
		handleWorldActionInput(input);
		handleHotbarInput(input);
		handleCameraInput(input);
		handleWorldInteraction(input);
	}
}

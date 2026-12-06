#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/window.h>

namespace danikk_space_engine
{
	constexpr uint32 button_down = 1;
	constexpr uint32 button_press = 2;
	constexpr uint32 button_release = 4;

	InputController::InputController() : cursor_pos(vec2(0.0f)), last_cursor_pos(vec2(0.0f)), cursor_delta(vec2(0.0f)),
		mouse_sensivity(10.0f), mouse_scroll_delta(0.0f), cursor_captured(false), cursor_capture_change_pending(false),
		mouse_button_states{}, keyboard_button_states{}
	{
	}

	InputController& getInputController()
	{
		static InputController controller;
		return controller;
	}

	int InputController::ButtonState::getState() const
	{
		if(change_frame & button_press)
		{
			return 2;
		}
		if(change_frame & button_release)
		{
			return 1;
		}
		return state & button_down ? 3 : 0;
	}

	float InputController::getMouseSensivity() const
	{
		return mouse_sensivity;
	}

	int InputController::getKeyboardState(int button) const
	{
		std::lock_guard lock(input_mutex);
		if(button < 0 || button > 348)
		{
			return 0;
		}
		return keyboard_button_states[button].getState();
	}

	int InputController::getMouseState(int button) const
	{
		std::lock_guard lock(input_mutex);
		if(button < 0 || button > 7)
		{
			return 0;
		}
		return mouse_button_states[button].getState();
	}

	bool InputController::isKeyboardButtonDown(int button) const
	{
		std::lock_guard lock(input_mutex);
		return button >= 0 && button <= 348 && (keyboard_button_states[button].state & button_down);
	}

	bool InputController::wasKeyboardButtonPressed(int button) const
	{
		std::lock_guard lock(input_mutex);
		return button >= 0 && button <= 348 && (keyboard_button_states[button].change_frame & button_press);
	}

	bool InputController::wasKeyboardButtonReleased(int button) const
	{
		std::lock_guard lock(input_mutex);
		return button >= 0 && button <= 348 && (keyboard_button_states[button].change_frame & button_release);
	}

	bool InputController::isMouseButtonDown(int button) const
	{
		std::lock_guard lock(input_mutex);
		return button >= 0 && button <= 7 && (mouse_button_states[button].state & button_down);
	}

	bool InputController::wasMouseButtonPressed(int button) const
	{
		std::lock_guard lock(input_mutex);
		return button >= 0 && button <= 7 && (mouse_button_states[button].change_frame & button_press);
	}

	bool InputController::wasMouseButtonReleased(int button) const
	{
		std::lock_guard lock(input_mutex);
		return button >= 0 && button <= 7 && (mouse_button_states[button].change_frame & button_release);
	}

	vec2 InputController::getCursorPos() const
	{
		std::lock_guard lock(input_mutex);
		return cursor_pos;
	}

	vec2 InputController::getCursorPosPx() const
	{
		const vec2 position = getCursorPos();
		return vec2(position.x, 1.0f - position.y) * vec2(getWindow().getWindowSize());
	}

	vec2 InputController::getCursorDelta()
	{
		std::lock_guard lock(input_mutex);
		const vec2 delta = cursor_delta;
		cursor_delta = vec2(0.0f);
		return delta;
	}

	void InputController::setCursorCaptured(bool captured)
	{
		std::lock_guard lock(input_mutex);
		if(cursor_captured == captured)
		{
			return;
		}
		cursor_captured = captured;
		cursor_capture_change_pending = true;
	}

	void InputController::applyPendingWindowChanges()
	{
		bool captured = false;
		{
			std::lock_guard lock(input_mutex);
			if(!cursor_capture_change_pending)
			{
				return;
			}
			captured = cursor_captured;
			cursor_capture_change_pending = false;
		}
		getWindow().setCursorCaptured(captured);
	}

	void InputController::processFrameInput()
	{
		std::lock_guard lock(input_mutex);
		cursor_delta += cursor_pos - last_cursor_pos;
		last_cursor_pos = cursor_pos;
	}

	void InputController::beginTick()
	{
		std::lock_guard lock(input_mutex);
		for(uint32 index = 0; index < 8; ++index)
		{
			mouse_button_states[index].change_frame = mouse_button_states[index].state & (button_press | button_release);
			mouse_button_states[index].state &= button_down;
		}
		for(uint32 index = 0; index < 349; ++index)
		{
			keyboard_button_states[index].change_frame = keyboard_button_states[index].state & (button_press | button_release);
			keyboard_button_states[index].state &= button_down;
		}
	}

	float InputController::consumeMouseScrollDelta()
	{
		std::lock_guard lock(input_mutex);
		const float delta = mouse_scroll_delta;
		mouse_scroll_delta = 0.0f;
		return delta;
	}

	void InputController::handleKeyEvent(int key, int action)
	{
		if(key < 0 || key > 348 || action == 2)
		{
			return;
		}
		std::lock_guard lock(input_mutex);
		updateButtonState(keyboard_button_states[key], action);
	}

	void InputController::handleMouseButtonEvent(int button, int action)
	{
		if(button < 0 || button > 7 || action == 2)
		{
			return;
		}
		std::lock_guard lock(input_mutex);
		updateButtonState(mouse_button_states[button], action);
	}

	void InputController::handleMouseScrollEvent(float delta)
	{
		std::lock_guard lock(input_mutex);
		mouse_scroll_delta += delta;
	}

	void InputController::handleCursorPositionEvent(float x, float y, float width, float height)
	{
		if(width <= 0.0f || height <= 0.0f)
		{
			return;
		}
		std::lock_guard lock(input_mutex);
		cursor_pos = vec2(x / width, 1.0f - y / height);
	}

	void InputController::handleWindowSizeEvent(float x, float y, float width, float height)
	{
		if(width <= 0.0f || height <= 0.0f)
		{
			return;
		}
		std::lock_guard lock(input_mutex);
		cursor_pos = vec2(x / width, 1.0f - y / height);
		last_cursor_pos = cursor_pos;
		cursor_delta = vec2(0.0f);
	}

	void InputController::updateButtonState(ButtonState& button, int action)
	{
		if(action == 0 && (button.state & button_down))
		{
			button.state = (button.state & ~button_down) | button_release;
		}
		else if(action == 1 && !(button.state & button_down))
		{
			button.state |= button_down | button_press;
		}
	}
}

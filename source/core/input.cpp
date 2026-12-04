#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/window.h>

namespace danikk_space_engine
{
	namespace
	{
		constexpr int button_state_free = 0;
		constexpr int button_state_release = 1;
		constexpr int button_state_press = 2;
		constexpr int button_state_hold = 3;
	}

	InputController::InputController() : cursor_pos(vec2(0.0f)), last_cursor_pos(vec2(0.0f)), cursor_delta(vec2(0.0f)),
		mouse_sensivity(10.0f), mouse_scroll_delta(0.0f), cursor_captured(false),
		mouse_button_states{ button_state_free }, keyboard_button_states{ button_state_free }
	{
	}

	InputController& getInputController()
	{
		static InputController controller;
		return controller;
	}

	int InputController::ButtonState::getState() const
	{
		if(state)
		{
			if(change_frame == getRuntime().frameCount())
			{
				return button_state_press;
			}
			return button_state_hold;
		}
		if(change_frame == getRuntime().frameCount())
		{
			return button_state_release;
		}
		return button_state_free;
	}

	float InputController::getMouseSensivity() const
	{
		return mouse_sensivity;
	}

	int InputController::getKeyboardState(int button) const
	{
		if(button < 0 || button > 348)
		{
			return button_state_free;
		}
		return keyboard_button_states[button].getState();
	}

	int InputController::getMouseState(int button) const
	{
		if(button < 0 || button > 7)
		{
			return button_state_free;
		}
		return mouse_button_states[button].getState();
	}

	bool InputController::isKeyboardButtonDown(int button) const
	{
		const int state = getKeyboardState(button);
		return state == button_state_press || state == button_state_hold;
	}

	bool InputController::wasKeyboardButtonPressed(int button) const
	{
		return getKeyboardState(button) == button_state_press;
	}

	bool InputController::wasKeyboardButtonReleased(int button) const
	{
		return getKeyboardState(button) == button_state_release;
	}

	bool InputController::isMouseButtonDown(int button) const
	{
		const int state = getMouseState(button);
		return state == button_state_press || state == button_state_hold;
	}

	bool InputController::wasMouseButtonPressed(int button) const
	{
		return getMouseState(button) == button_state_press;
	}

	bool InputController::wasMouseButtonReleased(int button) const
	{
		return getMouseState(button) == button_state_release;
	}

	vec2 InputController::getCursorPos() const
	{
		return cursor_pos;
	}

	vec2 InputController::getCursorPosPx() const
	{
		return vec2(cursor_pos.x, 1.0f - cursor_pos.y) * vec2(getWindow().getWindowSize());
	}

	vec2 InputController::getCursorDelta() const
	{
		return cursor_delta;
	}

	void InputController::setCursorCaptured(bool captured)
	{
		if(cursor_captured == captured)
		{
			return;
		}
		cursor_captured = captured;
		getWindow().setCursorCaptured(captured);
	}

	void InputController::endFrame()
	{
		cursor_delta = cursor_pos - last_cursor_pos;
		last_cursor_pos = cursor_pos;
	}

	float InputController::consumeMouseScrollDelta()
	{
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
		updateButtonState(keyboard_button_states[key], action);
	}

	void InputController::handleMouseButtonEvent(int button, int action)
	{
		if(button < 0 || button > 7 || action == 2)
		{
			return;
		}
		updateButtonState(mouse_button_states[button], action);
	}

	void InputController::handleMouseScrollEvent(float delta)
	{
		mouse_scroll_delta += delta;
	}

	void InputController::handleCursorPositionEvent(float x, float y, float width, float height)
	{
		if(width <= 0.0f || height <= 0.0f)
		{
			return;
		}
		cursor_pos = vec2(x / width, 1.0f - y / height);
	}

	void InputController::handleWindowSizeEvent(float x, float y, float width, float height)
	{
		handleCursorPositionEvent(x, y, width, height);
		last_cursor_pos = cursor_pos;
		cursor_delta = vec2(0.0f);
	}

	void InputController::updateButtonState(ButtonState& button, int action)
	{
		if(action == 0)
		{
			button.state = false;
		}
		else if(action == 1)
		{
			button.state = true;
		}
		button.change_frame = static_cast<uint32>(getRuntime().frameCount());
	}
}

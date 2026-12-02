#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/window.h>

namespace danikk_space_engine
{
	vec2 cursor_pos;
	vec2 last_cursor_pos;
	vec2 cursor_delta;
	float mouse_sensivity = 10.0f;

	namespace
	{
		constexpr int key_last = 348;
		constexpr int mouse_button_last = 7;
		bool cursor_captured = true;
		float mouse_scroll_delta = 0.0f;

		struct button_state
		{
			uint32 change_frame;
			uint32 state;

			int getState()
			{
				if(state)
				{
					if(change_frame == frameCount())
					{
						return button_states::press;
					}
					return button_states::hold;
				}
				if(change_frame == frameCount())
				{
					return button_states::release;
				}
				return button_states::free;
			}
		};

		button_state mouse_button_states[mouse_button_last + 1]{ button_states::free };
		button_state keyboard_button_states[key_last + 1]{ button_states::free };

		void updateButtonState(button_state& button, int action)
		{
			if(action == 0)
			{
				button.state = false;
			}
			else if(action == 1)
			{
				button.state = true;
			}
			button.change_frame = static_cast<uint32>(frameCount());
		}
	}

	float getMouseSensivity()
	{
		return mouse_sensivity;
	}

	int getKeyboardState(int button)
	{
		if(button < 0 || button > key_last)
		{
			return button_states::free;
		}
		return keyboard_button_states[button].getState();
	}

	int getMouseState(int button)
	{
		if(button < 0 || button > mouse_button_last)
		{
			return button_states::free;
		}
		return mouse_button_states[button].getState();
	}

	float getMouseScrollDelta()
	{
		return mouse_scroll_delta;
	}

	vec2 getCursorPos()
	{
		return cursor_pos;
	}

	vec2 getCursorDelta()
	{
		return cursor_delta;
	}

	void setCursorCaptured(bool captured)
	{
		if(cursor_captured == captured)
		{
			return;
		}
		cursor_captured = captured;
		Window::getWindow().setCursorCaptured(captured);
	}

	namespace internal
	{
		void handleKeyEvent(int key, int action)
		{
			if(key < 0 || key > key_last || action == 2)
			{
				return;
			}
			updateButtonState(keyboard_button_states[key], action);
		}

		void handleMouseButtonEvent(int button, int action)
		{
			if(button < 0 || button > mouse_button_last || action == 2)
			{
				return;
			}
			updateButtonState(mouse_button_states[button], action);
		}

		void handleMouseScrollEvent(float delta)
		{
			mouse_scroll_delta += delta;
		}

		void handleCursorPositionEvent(float x, float y, float width, float height)
		{
			if(width <= 0.0f || height <= 0.0f)
			{
				return;
			}
			cursor_pos = vec2(x / width, 1.0f - y / height);
		}

		void handleWindowSizeEvent(float x, float y, float width, float height)
		{
			handleCursorPositionEvent(x, y, width, height);
			last_cursor_pos = cursor_pos;
			cursor_delta = vec2(0.0f);
		}

		void beginInputFrame()
		{
			mouse_scroll_delta = 0.0f;
		}

		void endInputFrame()
		{
			cursor_delta = cursor_pos - last_cursor_pos;
			last_cursor_pos = cursor_pos;
		}
	}
}

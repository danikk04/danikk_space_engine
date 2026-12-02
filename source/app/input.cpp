#include <danikk_space_engine/app/input.h>
#include <danikk_space_engine/app/runtime.h>
#include "input_internal.h"

namespace danikk_space_engine
{
	vec2 cursor_pos;
	vec2 last_cursor_pos;
	vec2 cursor_delta;
	float mouse_sensivity = 10.0f;

	static GLFWwindow* input_window = nullptr;
	static bool cursor_captured = true;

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
				else
				{
					return button_states::hold;
				}
			}
			else
			{
				if(change_frame == frameCount())
				{
					return button_states::release;
				}
				else
				{
					return button_states::free;
				}
			}
		}
	};

	button_state mouse_button_states[GLFW_MOUSE_BUTTON_LAST + 1]{ button_states::free };
	button_state keyboard_button_states[GLFW_KEY_LAST + 1]{ button_states::free };
	float mouse_scroll_delta = 0.0f;

	float getMouseSensivity()
	{
		return mouse_sensivity;
	}

	int getKeyboardState(int button)
	{
		if(button < 0 || button > GLFW_KEY_LAST)
		{
			return button_states::free;
		}
		return keyboard_button_states[button].getState();
	}

	int getMouseState(int button)
	{
		if(button < 0 || button > GLFW_MOUSE_BUTTON_LAST)
		{
			return button_states::free;
		}
		return mouse_button_states[button].getState();
	}

	float getMouseScrollDelta()
	{
		return mouse_scroll_delta;
	}

	static void updateCursorPosition(GLFWwindow* window, double x, double y)
	{
		int32 width = 0;
		int32 height = 0;
		glfwGetWindowSize(window, &width, &height);
		if(width <= 0 || height <= 0)
		{
			return;
		}
		cursor_pos = vec2(static_cast<float>(x / width), 1.0f - static_cast<float>(y / height));
	}

	static void cursorPositionCallback(GLFWwindow* window, double x, double y)
	{
		updateCursorPosition(window, x, y);
	}

	static void windowSizeCallback(GLFWwindow* window, int width, int height)
	{
		if(width <= 0 || height <= 0)
		{
			return;
		}
		double cursor_x = 0.0;
		double cursor_y = 0.0;
		glfwGetCursorPos(window, &cursor_x, &cursor_y);
		updateCursorPosition(window, cursor_x, cursor_y);
		last_cursor_pos = cursor_pos;
		cursor_delta = vec2(0.0f);
	}

	static void mouseButtonCallback(GLFWwindow* window, int button, int action, int)
	{
		double cursor_x = 0.0;
		double cursor_y = 0.0;
		glfwGetCursorPos(window, &cursor_x, &cursor_y);
		updateCursorPosition(window, cursor_x, cursor_y);
		if(button < 0 || button > GLFW_MOUSE_BUTTON_LAST || action == GLFW_REPEAT)
		{
			return;
		}
		button_state* current_button = &mouse_button_states[button];
		current_button->change_frame = frameCount();
		if(action == GLFW_RELEASE)
		{
			current_button->state = false;
		}
		else if (action == GLFW_PRESS)
		{
			current_button->state = true;
		}
	}

	static void scrollCallback(GLFWwindow* window, double x_offset, double y_offset)
	{
		(void)window;
		(void)x_offset;
		mouse_scroll_delta += static_cast<float>(y_offset);
	}

	static void keyCallback(GLFWwindow* window, int key, int, int action, int)
	{
		if(key < 0 || key > GLFW_KEY_LAST || action == GLFW_REPEAT)
		{
			return;
		}
		button_state* current_button = &keyboard_button_states[key];
		current_button->change_frame = frameCount();
		if(action == GLFW_RELEASE)
		{
			current_button->state = false;
		}
		else if (action == GLFW_PRESS)
		{
			current_button->state = true;
		}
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

		if(input_window)
		{
			glfwSetInputMode(input_window, GLFW_CURSOR,
				captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);

			double cursor_x = 0.0;
			double cursor_y = 0.0;
			glfwGetCursorPos(input_window, &cursor_x, &cursor_y);
			updateCursorPosition(input_window, cursor_x, cursor_y);
			last_cursor_pos = cursor_pos;
			cursor_delta = vec2(0.0f);
		}
	}

	void internal::initInput(GLFWwindow* window)
	{
		input_window = window;
		glfwSetWindowSizeCallback(window, windowSizeCallback);
		glfwSetKeyCallback(window, keyCallback);
		glfwSetCursorPosCallback(window, cursorPositionCallback);
		glfwSetMouseButtonCallback(window, mouseButtonCallback);
		glfwSetScrollCallback(window, scrollCallback);
		glfwSetInputMode(window, GLFW_CURSOR, cursor_captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
	}

	void internal::beginInputFrame()
	{
		mouse_scroll_delta = 0.0f;
	}

	void internal::endInputFrame()
	{
		cursor_delta = cursor_pos - last_cursor_pos;
		last_cursor_pos = cursor_pos;
	}
}

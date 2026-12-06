#pragma once

#include <danikk_space_engine/default.h>
#include <mutex>

namespace danikk_space_engine
{
	namespace mouse_buttons
	{
		constexpr int left = 0;
		constexpr int right = 1;
		constexpr int middle = 2;
	}

	enum keyboard_buttons
	{
		unknown = -1,
		space = 32,
		apostrophe = 39,
		comma = 44,
		minus = 45,
		period = 46,
		slash = 47,
		number0 = 48,
		number1 = 49,
		number2 = 50,
		number3 = 51,
		number4 = 52,
		number5 = 53,
		number6 = 54,
		number7 = 55,
		number8 = 56,
		number9 = 57,
		semicolon = 59,
		equal = 61,
		a = 65,
		b = 66,
		c = 67,
		d = 68,
		e = 69,
		f = 70,
		g = 71,
		h = 72,
		i = 73,
		j = 74,
		k = 75,
		l = 76,
		m = 77,
		n = 78,
		o = 79,
		p = 80,
		q = 81,
		r = 82,
		s = 83,
		t = 84,
		u = 85,
		v = 86,
		w = 87,
		x = 88,
		y = 89,
		z = 90,
		left_bracket = 91,
		backslash = 92,
		right_bracket = 93,
		grave_accent = 96,
		world_1 = 161,
		world_2 = 162,
		escape = 256,
		enter = 257,
		tab = 258,
		backspace = 259,
		insert = 260,
		delete_ = 261,
		right = 262,
		left = 263,
		down = 264,
		up = 265,
		page_up = 266,
		page_down = 267,
		home = 268,
		end = 269,
		caps_lock = 280,
		scroll_lock = 281,
		num_lock = 282,
		print_screen = 283,
		pause = 284,
		f1 = 290,
		f2 = 291,
		f3 = 292,
		f4 = 293,
		f5 = 294,
		f6 = 295,
		f7 = 296,
		f8 = 297,
		f9 = 298,
		f10 = 299,
		f11 = 300,
		f12 = 301,
		f13 = 302,
		f14 = 303,
		f15 = 304,
		f16 = 305,
		f17 = 306,
		f18 = 307,
		f19 = 308,
		f20 = 309,
		f21 = 310,
		f22 = 311,
		f23 = 312,
		f24 = 313,
		f25 = 314,
		kp_0 = 320,
		kp_1 = 321,
		kp_2 = 322,
		kp_3 = 323,
		kp_4 = 324,
		kp_5 = 325,
		kp_6 = 326,
		kp_7 = 327,
		kp_8 = 328,
		kp_9 = 329,
		decimal = 330,
		divide = 331,
		multiply = 332,
		substract = 333,
		add = 334,
		kp_enter = 335,
		kp_eequal = 336,
		left_shift = 340,
		left_control = 341,
		left_alt = 342,
		left_super = 343,
		right_shift = 344,
		right_control = 345,
		right_alt = 346,
		right_super = 347,
		menu = 348
	};

	class InputController;
	InputController& getInputController();

	class InputController
	{
	public:
		bool isKeyboardButtonDown(int button) const;
		bool wasKeyboardButtonPressed(int button) const;
		bool wasKeyboardButtonReleased(int button) const;
		bool isMouseButtonDown(int button) const;
		bool wasMouseButtonPressed(int button) const;
		bool wasMouseButtonReleased(int button) const;
		float getMouseSensivity() const;
		void setCursorCaptured(bool captured);
		vec2 getCursorPos() const;
		vec2 getCursorPosPx() const;
		vec2 getCursorDelta();
		void processFrameInput();
		void applyPendingWindowChanges();
		float consumeMouseScrollDelta();

	private:
		friend InputController& getInputController();
		friend class Window;
		friend class Runtime;

		struct ButtonState
		{
			uint32 change_frame;
			uint32 state;

			int getState() const;
		};

		InputController();
		InputController(const InputController&) = delete;
		InputController& operator=(const InputController&) = delete;

		void handleKeyEvent(int key, int action);
		void handleMouseButtonEvent(int button, int action);
		void handleMouseScrollEvent(float delta);
		void handleCursorPositionEvent(float x, float y, float width, float height);
		void handleWindowSizeEvent(float x, float y, float width, float height);
		void beginTick();
		void updateButtonState(ButtonState& button, int action);
		int getKeyboardState(int button) const;
		int getMouseState(int button) const;

		vec2 cursor_pos;
		vec2 last_cursor_pos;
		vec2 cursor_delta;
		float mouse_sensivity;
		float mouse_scroll_delta;
		bool cursor_captured;
		bool cursor_capture_change_pending;
		mutable std::mutex input_mutex;
		ButtonState mouse_button_states[8];
		ButtonState keyboard_button_states[349];
	};
}

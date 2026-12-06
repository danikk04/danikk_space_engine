#include <vulkan/vulkan.h>
#define GLFW_INCLUDE_NONE
#include <GLFW/glfw3.h>

#include <danikk_framework/log.h>

#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/core/error.h>
#include <danikk_space_engine/core/window.h>

using namespace danikk_framework;

namespace danikk_space_engine
{
	static void errorCallback(int error, const char* description)
	{
		(void)error;
		log("GLFW  ", description);
	}

	Window::Window() : handle(nullptr), window_size(ivec2(1440, 900)), framebuffer_size(ivec2(1440, 900)), ratio(0.0f)
	{
	}

	Window& getWindow()
	{
		static Window window;
		return window;
	}

	void Window::init()
	{
		glfwSetErrorCallback(errorCallback);
		if(!glfwInit())
		{
			fatalError("Cannot initialize GLFW");
		}

		glfwWindowHint(GLFW_CLIENT_API, GLFW_NO_API);
		glfwWindowHint(GLFW_DECORATED, true);
		glfwWindowHint(GLFW_MAXIMIZED, GLFW_TRUE);

		GLFWmonitor* monitor = glfwGetPrimaryMonitor();
		const GLFWvidmode* mode = glfwGetVideoMode(monitor);
		window_size = ivec2(mode->width, mode->height);
		handle = glfwCreateWindow(window_size.x, window_size.y, "danikk engine game", nullptr, nullptr);
		if(handle == nullptr)
		{
			fatalError("Cant create window");
		}

		glfwSetWindowUserPointer(handle, this);
		glfwGetWindowSize(handle, &window_size.x, &window_size.y);
		glfwGetFramebufferSize(handle, &framebuffer_size.x, &framebuffer_size.y);
		ratio = static_cast<float>(framebuffer_size.x) / static_cast<float>(framebuffer_size.y);
		glfwSetFramebufferSizeCallback(handle, framebufferSizeCallback);
		glfwSetWindowSizeCallback(handle, windowSizeCallback);
		glfwSetKeyCallback(handle, keyCallback);
		glfwSetCursorPosCallback(handle, cursorPositionCallback);
		glfwSetMouseButtonCallback(handle, mouseButtonCallback);
		glfwSetScrollCallback(handle, scrollCallback);
		getInputController().setCursorCaptured(true);
		getInputController().applyPendingWindowChanges();
	}

	void Window::shutdown()
	{
		if(handle != nullptr)
		{
			glfwDestroyWindow(handle);
			handle = nullptr;
		}
		glfwTerminate();
	}

	bool Window::shouldClose() const
	{
		return glfwWindowShouldClose(handle);
	}

	void Window::requestClose()
	{
		glfwSetWindowShouldClose(handle, true);
	}

	void Window::waitEventsTimeout(float timeout_seconds)
	{
		glfwWaitEventsTimeout(timeout_seconds);
	}

	VkSurfaceKHR Window::createVulkanSurface(VkInstance instance) const
	{
		VkSurfaceKHR surface = VK_NULL_HANDLE;
		const VkResult result = glfwCreateWindowSurface(instance, handle, nullptr, &surface);
		if(result != VK_SUCCESS)
		{
			formatFatalError("Cannot create Vulkan window surface: %", static_cast<int32>(result));
		}
		return surface;
	}

	void Window::setTitle(const String& title)
	{
		glfwSetWindowTitle(handle, title.c_string());
	}

	void Window::setCursorCaptured(bool captured)
	{
		glfwSetInputMode(handle, GLFW_CURSOR, captured ? GLFW_CURSOR_DISABLED : GLFW_CURSOR_NORMAL);
		double cursor_x = 0.0;
		double cursor_y = 0.0;
		glfwGetCursorPos(handle, &cursor_x, &cursor_y);
		ivec2 current_window_size;
		{
			std::lock_guard lock(state_mutex);
			current_window_size = window_size;
		}
		getInputController().handleWindowSizeEvent(static_cast<float>(cursor_x), static_cast<float>(cursor_y),
			static_cast<float>(current_window_size.x), static_cast<float>(current_window_size.y));
	}

	ivec2 Window::getWindowSize() const
	{
		std::lock_guard lock(state_mutex);
		return window_size;
	}

	ivec2 Window::getFramebufferSize() const
	{
		std::lock_guard lock(state_mutex);
		return framebuffer_size;
	}

	vec2 Window::getPixelSize() const
	{
		std::lock_guard lock(state_mutex);
		return vec2(1.0f / framebuffer_size.x, 1.0f / framebuffer_size.y);
	}

	float Window::getRatio() const
	{
		std::lock_guard lock(state_mutex);
		return ratio;
	}

	void Window::framebufferSizeCallback(GLFWwindow* callback_handle, int width, int height)
	{
		(void)callback_handle;
		if(width < 0 || height < 0)
		{
			return;
		}
		Window& window = getWindow();
		{
			std::lock_guard lock(window.state_mutex);
			window.framebuffer_size = ivec2(width, height);
			if(width > 0 && height > 0)
			{
				window.ratio = static_cast<float>(width) / static_cast<float>(height);
			}
		}
	}

	void Window::windowSizeCallback(GLFWwindow* callback_handle, int width, int height)
	{
		if(width <= 0 || height <= 0)
		{
			return;
		}
		Window& window = getWindow();
		{
			std::lock_guard lock(window.state_mutex);
			window.window_size = ivec2(width, height);
		}
		double cursor_x = 0.0;
		double cursor_y = 0.0;
		glfwGetCursorPos(callback_handle, &cursor_x, &cursor_y);
		getInputController().handleWindowSizeEvent(static_cast<float>(cursor_x), static_cast<float>(cursor_y),
			static_cast<float>(width), static_cast<float>(height));
	}

	void Window::cursorPositionCallback(GLFWwindow* callback_handle, double x, double y)
	{
		(void)callback_handle;
		const ivec2 size = getWindow().getWindowSize();
		getInputController().handleCursorPositionEvent(static_cast<float>(x), static_cast<float>(y),
			static_cast<float>(size.x), static_cast<float>(size.y));
	}

	void Window::mouseButtonCallback(GLFWwindow* callback_handle, int button, int action, int modifiers)
	{
		(void)modifiers;
		double cursor_x = 0.0;
		double cursor_y = 0.0;
		glfwGetCursorPos(callback_handle, &cursor_x, &cursor_y);
		const ivec2 size = getWindow().getWindowSize();
		getInputController().handleCursorPositionEvent(static_cast<float>(cursor_x), static_cast<float>(cursor_y),
			static_cast<float>(size.x), static_cast<float>(size.y));
		getInputController().handleMouseButtonEvent(button, action);
	}

	void Window::scrollCallback(GLFWwindow* callback_handle, double x_offset, double y_offset)
	{
		(void)callback_handle;
		(void)x_offset;
		getInputController().handleMouseScrollEvent(static_cast<float>(y_offset));
	}

	void Window::keyCallback(GLFWwindow* callback_handle, int key, int scan_code, int action, int modifiers)
	{
		(void)callback_handle;
		(void)scan_code;
		(void)modifiers;
		getInputController().handleKeyEvent(key, action);
	}

}

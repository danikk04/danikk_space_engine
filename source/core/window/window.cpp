#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <GL/gl.h>

#include <danikk_framework/log.h>

#include <danikk_space_engine/core/input.h>
#include <danikk_space_engine/core/runtime.h>
#include <danikk_space_engine/diagnostics/error.h>
#include <danikk_space_engine/core/window.h>

using namespace danikk_framework;

namespace danikk_space_engine
{
	float screen_ratio_gz = 0.0f;
	float screen_ratio_lz = 0.0f;

	static void errorCallback(int error, const char* description)
	{
		(void)error;
		log("GLFW  ", description);
	}

	static void glDebugMessageCallbackFunc(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length,
		const GLchar* message, const void* userParam);

	Window::Window() : handle(nullptr), window_size(ivec2(1440, 900)), framebuffer_size(ivec2(1440, 900))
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

		glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, gl_version_major);
		glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, gl_version_minor);
		glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
		glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GL_TRUE);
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
		screen_ratio_gz = static_cast<float>(framebuffer_size.x) / static_cast<float>(framebuffer_size.y);
		screen_ratio_lz = static_cast<float>(framebuffer_size.y) / static_cast<float>(framebuffer_size.x);
		glfwMakeContextCurrent(handle);
		glfwSetFramebufferSizeCallback(handle, framebufferSizeCallback);
		glfwSetWindowSizeCallback(handle, windowSizeCallback);
		glfwSetKeyCallback(handle, keyCallback);
		glfwSetCursorPosCallback(handle, cursorPositionCallback);
		glfwSetMouseButtonCallback(handle, mouseButtonCallback);
		glfwSetScrollCallback(handle, scrollCallback);
		setCursorCaptured(true);
	}

	void Window::initGraphicsApi()
	{
		if(!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
		{
			fatalError("Cant initialize glad");
		}

		#define display_gl_thing(name) formatLogInfo("% : %", #name, (char*)glGetString(name));
		display_gl_thing(GL_VENDOR)
		display_gl_thing(GL_VERSION)
		display_gl_thing(GL_RENDERER)
		#undef display_gl_thing

		glDebugMessageCallback(glDebugMessageCallbackFunc, nullptr);
		glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
		glEnable(GL_BLEND);
		glEnable(GL_DEPTH_TEST);
		glEnable(GL_CULL_FACE);
		glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
		glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
		glfwSwapBuffers(handle);
		glfwSetWindowSize(handle, window_size.x + 1, window_size.y);
		glViewport(0, 0, framebuffer_size.x, framebuffer_size.y);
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

	void Window::pollEvents()
	{
		glfwPollEvents();
	}

	void Window::swapBuffers()
	{
		glfwSwapBuffers(handle);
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
		getInputController().handleWindowSizeEvent(static_cast<float>(cursor_x), static_cast<float>(cursor_y),
			static_cast<float>(window_size.x), static_cast<float>(window_size.y));
	}

	void Window::makeContextCurrent()
	{
		glfwMakeContextCurrent(handle);
	}

	void Window::releaseContext()
	{
		glfwMakeContextCurrent(nullptr);
	}

	ivec2 Window::getWindowSize() const
	{
		return window_size;
	}

	ivec2 Window::getFramebufferSize() const
	{
		return framebuffer_size;
	}

	vec2 Window::getPixelSize() const
	{
		return vec2(1.0f / framebuffer_size.x, 1.0f / framebuffer_size.y);
	}

	void Window::framebufferSizeCallback(GLFWwindow* callback_handle, int width, int height)
	{
		(void)callback_handle;
		if(width <= 0 || height <= 0)
		{
			return;
		}
		Window& window = getWindow();
		window.framebuffer_size = ivec2(width, height);
		screen_ratio_gz = static_cast<float>(width) / static_cast<float>(height);
		screen_ratio_lz = static_cast<float>(height) / static_cast<float>(width);
		glViewport(0, 0, width, height);
	}

	void Window::windowSizeCallback(GLFWwindow* callback_handle, int width, int height)
	{
		if(width <= 0 || height <= 0)
		{
			return;
		}
		Window& window = getWindow();
		window.window_size = ivec2(width, height);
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

	static void glDebugMessageCallbackFunc(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length,
		const GLchar* message, const void* userParam)
	{
		(void)source;
		(void)type;
		(void)id;
		(void)severity;
		(void)length;
		(void)userParam;
		log("GL", message);
	}
}

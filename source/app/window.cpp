#include <glad/glad.h>
#include <GLFW/glfw3.h>
#include <GL/gl.h>

#include <danikk_framework/log.h>

#include <danikk_space_engine/app/input.h>
#include <danikk_space_engine/app/runtime.h>
#include <danikk_space_engine/diagnostics/error.h>
#include "internal.h"

using namespace danikk_framework;

namespace danikk_space_engine
{
	namespace
	{
		GLFWwindow* window = nullptr;
		ivec2 window_size = ivec2(1440, 900);
		ivec2 framebuffer_size = ivec2(1440, 900);
	}

	float screen_ratio_gz = 0.0f;
	float screen_ratio_lz = 0.0f;

	static void errorCallback(int error, const char* description)
	{
		(void)error;
		log("GLFW  ", description);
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

	static void framebufferSizeCallback(GLFWwindow* callback_window, int width, int height)
	{
		(void)callback_window;
		if(width <= 0 || height <= 0)
		{
			return;
		}
		framebuffer_size = ivec2(width, height);
		screen_ratio_gz = static_cast<float>(width) / static_cast<float>(height);
		screen_ratio_lz = static_cast<float>(height) / static_cast<float>(width);
		glViewport(0, 0, width, height);
	}

	static void windowRefreshCallback(GLFWwindow* callback_window)
	{
		(void)callback_window;
		glfwPollEvents();
	}

	void initGLFW()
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
		window = glfwCreateWindow(window_size.x, window_size.y, "danikk engine game", nullptr, nullptr);
		if(!window)
		{
			fatalError("Cant create window");
		}

		glfwGetWindowSize(window, &window_size.x, &window_size.y);
		glfwGetFramebufferSize(window, &framebuffer_size.x, &framebuffer_size.y);
		screen_ratio_gz = static_cast<float>(framebuffer_size.x) / static_cast<float>(framebuffer_size.y);
		screen_ratio_lz = static_cast<float>(framebuffer_size.y) / static_cast<float>(framebuffer_size.x);
		glfwMakeContextCurrent(window);
		glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
		glfwSetWindowRefreshCallback(window, windowRefreshCallback);
		internal::initInput(window);
	}

	void initGLAD()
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
		glfwSwapBuffers(window);
		glfwSetWindowSize(window, window_size.x + 1, window_size.y);
		glViewport(0, 0, framebuffer_size.x, framebuffer_size.y);
	}

	void exit()
	{
		glfwSetWindowShouldClose(window, true);
	}

	void setWindowTitle(const String& title)
	{
		glfwSetWindowTitle(window, title.c_string());
	}

	vec2 getPixelSize()
	{
		return vec2(1.0f / framebuffer_size.x, 1.0f / framebuffer_size.y);
	}

	void makeGraphicsContextCurrent()
	{
		glfwMakeContextCurrent(window);
	}

	void releaseGraphicsContext()
	{
		glfwMakeContextCurrent(nullptr);
	}

	void destroyGraphicsWindow()
	{
		glfwDestroyWindow(window);
		glfwTerminate();
	}

	namespace internal
	{
		GLFWwindow* getGraphicsWindow()
		{
			return window;
		}
	}
}

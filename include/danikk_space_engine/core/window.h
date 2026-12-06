#pragma once

#include <danikk_space_engine/default.h>
#include <vulkan/vulkan.h>
#include <mutex>

struct GLFWwindow;

namespace danikk_space_engine
{
	class Window;
	Window& getWindow();

	class Window
	{
	public:
		void init();
		void shutdown();
		VkSurfaceKHR createVulkanSurface(VkInstance instance) const;

		bool shouldClose() const;
		void requestClose();
		void waitEventsTimeout(float timeout_seconds);
		void setTitle(const String& title);
		void setCursorCaptured(bool captured);

		ivec2 getWindowSize() const;
		ivec2 getFramebufferSize() const;
		vec2 getPixelSize() const;
		float getRatio() const;

	private:
		friend Window& getWindow();

		Window();
		Window(const Window&) = delete;
		Window& operator=(const Window&) = delete;

		static void framebufferSizeCallback(GLFWwindow* handle, int width, int height);
		static void windowSizeCallback(GLFWwindow* handle, int width, int height);
		static void cursorPositionCallback(GLFWwindow* handle, double x, double y);
		static void mouseButtonCallback(GLFWwindow* handle, int button, int action, int modifiers);
		static void scrollCallback(GLFWwindow* handle, double x_offset, double y_offset);
		static void keyCallback(GLFWwindow* handle, int key, int scan_code, int action, int modifiers);

		GLFWwindow* handle;
		mutable std::mutex state_mutex;
		ivec2 window_size;
		ivec2 framebuffer_size;
		float ratio;
	};
}

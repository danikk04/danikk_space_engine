#include <cstdlib>
#include <unistd.h>
#include <chrono>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#include <danikk_framework/danikk_framework.h>
#include <danikk_framework/path_buffer.h>
#include <danikk_framework/trace.h>
#include <danikk_framework/argv.h>
#include <danikk_framework/filesystem.h>
#include <danikk_framework/log.h>
#include <danikk_framework/datetime.h>
#include <danikk_framework/array.h>
#include <danikk_framework/thread.h>
#include <danikk_framework/memory.h>
#include <danikk_framework/glm.h>

#include <danikk_framework/misc/main.h>

#include <danikk_space_engine/app/runtime.h>
#include <danikk_space_engine/diagnostics/profiler.h>
#include "input_internal.h"
#include <danikk_space_engine/render/internal/glexec.h>
#include <danikk_space_engine/diagnostics/error.h>

#include <GL/gl.h>

using namespace danikk_framework;

namespace danikk_space_engine_app
{
	void begin();
	void frame();
	void pre_begin();
	void end();
}

namespace danikk_space_engine
{
	using namespace internal;

	GLFWwindow* window;

	float target_fps = 60.0f;
	float target_fd = 1.0f / target_fps;

    static uint32 measured_fps = 0;
    static float game_time = 0;
    static double ms_timestamp_seconds = 0.0;
    static uint32 ms_timestamp = 1;
    static uint32 frame_count = 0;
    ivec2 window_size = uvec2(1440, 900);
	ivec2 framebuffer_size = ivec2(1440, 900);

	float screen_ratio_gz;
	float screen_ratio_lz;

    static void errorCallback(int error, const char* description)
    {
        (void)error;
        log("GLFW  ", description);
    }

    static void glDebugMessageCallbackFunc(GLenum source, GLenum type, GLuint id, GLenum severity, GLsizei length, const GLchar* message, const void* userParam)
    {
    	(void)source;
    	(void)type;
    	(void)id;
    	(void)severity;
    	(void)length;
    	(void)userParam;
    	log("GL", message);
    }

    static void framebufferSizeCallback(GLFWwindow* window, int width, int height)
    {
        (void)window;
        if(width <= 0 || height <= 0) return;
        framebuffer_size = ivec2(width, height);
        screen_ratio_gz = static_cast<float>(width) / static_cast<float>(height);
        screen_ratio_lz = static_cast<float>(height) / static_cast<float>(width);
        glViewport(0, 0, width, height);
    }

    static void windowRefreshCallback(GLFWwindow* window)
    {
        (void)window;
        glfwPollEvents();
    }

    static void initGraphics()
    {
	checkRSSBegin("Init GLFW and create window");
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

        window = glfwCreateWindow(window_size.x, window_size.y, "danikk engine game", NULL, NULL);

        if (!window)
        {
        	fatalError("Cant create window");
        }

        //const GLFWvidmode* mode;
        //mode = glfwGetVideoMode(NULL);
        //window_size = uvec2(mode->width, mode->height);

        glfwGetWindowSize(window, &window_size.x, &window_size.y);
        glfwGetFramebufferSize(window, &framebuffer_size.x, &framebuffer_size.y);

        screen_ratio_gz = static_cast<float>(framebuffer_size.x) / static_cast<float>(framebuffer_size.y);
        screen_ratio_lz = static_cast<float>(framebuffer_size.y) / static_cast<float>(framebuffer_size.x);

        glfwMakeContextCurrent((GLFWwindow*)window);
        glfwSetFramebufferSizeCallback(window, framebufferSizeCallback);
        glfwSetWindowRefreshCallback(window, windowRefreshCallback);
        initInput(window);

	checkRSSEnd();
	checkRSSBegin("Init GLAD and load OpenGL");
	if (!gladLoadGLLoader((GLADloadproc)glfwGetProcAddress))
        {
        	fatalError("Cant inir glad");
        }
	checkRSSEnd();
	checkRSSBegin("Minor engine graphics init");

		#define display_gl_thing(name) formatLogInfo("% : %", #name , (char*)glGetString(name));
			display_gl_thing(GL_VENDOR)
			display_gl_thing(GL_VERSION)
			display_gl_thing(GL_RENDERER)
		#undef display_gl_thing

	    glDebugMessageCallback(glDebugMessageCallbackFunc, 0);
		glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
		//glEnable(GL_TEXTURE_2D);
		//glEnable(GL_TEXTURE0);
		glEnable(GL_BLEND);
		glEnable(GL_DEPTH_TEST);
		glEnable(GL_CULL_FACE);
		glBlendFunc(GL_SRC_ALPHA,GL_ONE_MINUS_SRC_ALPHA);
        //glClearColor(1.0f, 1.0f, 1.0f, 1.0f);
		glClearColor(0.1f, 0.1f, 0.1f, 1.0f);
		glfwSwapBuffers(window);


		glfwSetWindowSize(window, window_size.x+1, window_size.y);
        glViewport(0, 0, framebuffer_size.x, framebuffer_size.y);
	checkRSSEnd();
    }

    void exit()
    {
        glfwSetWindowShouldClose(window, true);
    }

    void setWindowTitle(const String& title)
    {
    	glfwSetWindowTitle(window, title.c_string());
    }

    float gameTime()
    {
    	return game_time;
    }

    uint32 getMsTimestamp()
    {
        return ms_timestamp;
    }

    float getTimeFactor()
    {
    	return glm::cos(game_time * 2.0f * pi);
    }

    uint32 getFPS()
    {
        return measured_fps;
    }

    float getTargetFPS()
    {
    	return target_fps;
    }

    float getTargetFrameDelay()
    {
    	return target_fd;
    }

    uint64 frameCount()
    {
    	return frame_count;
    }

    vec2 getPixelSize()
    {
        return vec2(1.0f / framebuffer_size.x, 1.0f / framebuffer_size.y);
    }

    static void baseInit()
    {
    	traceSegfault();

    	log_config.log_to_dir = false;
    	log_config.log_to_file = true;
        configureLog();
        argv::log();
        formatLogInfo("BIT : %", sizeof(size_t) * 8);

	    danikk_framework::default_random.init();


    	cwdToExd();
        formatLogInfo("CWD : %", getExecutableDirectory().c_string());
    }

	template<typename Function>
	static void profileFramePhase(const char* name, const Function& action)
	{
		const auto scope = Watcher::create(name);
		action();
	}

	static void clearFrameBuffers()
	{
		glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
	}

	static void presentFrame()
	{
		glfwSwapBuffers(window);
	}

	static void mainLoop()
	{
		using Clock = std::chrono::steady_clock;
		auto sample_start = Clock::now();
		uint32 completed_frames = 0;
		while(!glfwWindowShouldClose(window))
		{
			profiler::beginFrame();
			beginInputFrame();
			profileFramePhase("glfwPollEvents", glfwPollEvents);
			profileFramePhase("glClear", clearFrameBuffers);
			danikk_space_engine_app::frame();

			endInputFrame();

			profileFramePhase("glfwSwapBuffers", presentFrame);
			++completed_frames;
			const auto now = Clock::now();
			const auto elapsed = now - sample_start;
			if(elapsed >= std::chrono::seconds(1))
			{
				const double seconds = std::chrono::duration<double>(elapsed).count();
				measured_fps = static_cast<uint32>(completed_frames / seconds + 0.5);
				completed_frames = 0;
				sample_start = now;
			}
			serviceGraphicsWork();
			game_time += target_fd;
			ms_timestamp_seconds += static_cast<double>(getTargetFrameDelay());
			ms_timestamp = static_cast<uint32>(static_cast<uint64>(ms_timestamp_seconds * 1000.0));
			frame_count++;
			profiler::endFrame();
		}
	}
}

using namespace danikk_space_engine;
using namespace danikk_space_engine::internal;
using namespace danikk_space_engine_app;

DECLARE_MAIN
{
	baseInit();
	pre_begin();
	initGraphics();
	initGraphicsWork();
	begin();
	mainLoop();
	glfwMakeContextCurrent(window);
	danikk_space_engine_app::end();
	shutdownGraphicsWork();
	glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

#pragma once

struct GLFWwindow;

namespace danikk_space_engine::internal
{
	void initInput(GLFWwindow* window);
	void beginInputFrame();
	void endInputFrame();
}

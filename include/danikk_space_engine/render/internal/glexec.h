#pragma once

#include <functional>

namespace danikk_space_engine::internal
{
	void initGraphicsWork();
	void serviceGraphicsWork();
	void shutdownGraphicsWork();
	void executeGraphicsWork(std::function<void()> function);
}

#define glexec(code) danikk_space_engine::internal::executeGraphicsWork([&](){code});

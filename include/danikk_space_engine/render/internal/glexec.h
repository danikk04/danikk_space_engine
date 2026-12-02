#pragma once

#include <functional>

namespace danikk_space_engine
{
	void initGraphicsWork();
	void shutdownGraphicsWork();

	namespace internal
	{
		void serviceGraphicsWork();
		void executeGraphicsWork(std::function<void()> function);
	}
}

#define glexec(code) danikk_space_engine::internal::executeGraphicsWork([&](){code});

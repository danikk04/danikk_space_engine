#pragma once

namespace danikk_space_engine
{
	void frameMainLoop();
	void tickMainLoop();

	namespace internal
	{
		void requestTick();
		void stopTickMainLoop();
	}
}

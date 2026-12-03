#include <danikk_framework/misc/main.h>

#include <danikk_space_engine/core/runtime.h>

using namespace danikk_space_engine;

DECLARE_MAIN
{
	getRuntime().start();
	return 0;
}

#include <cstdlib>

#include <danikk_space_engine/core/error.h>

namespace danikk_space_engine
{
	[[noreturn]] void fatalError()
	{
		std::abort();
	}
}

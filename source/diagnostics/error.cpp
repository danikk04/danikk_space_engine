#include <cstdlib>

#include <danikk_space_engine/diagnostics/error.h>

namespace danikk_space_engine
{
	[[noreturn]] void fatalError()
	{
		std::abort();
	}
}

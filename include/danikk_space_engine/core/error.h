#pragma once

#include <danikk_framework/format.h>
#include <danikk_framework/log.h>
#include <danikk_framework/string.h>

namespace danikk_space_engine
{
	[[noreturn]] void fatalError();

    template<class ...args_t> inline static void formatFatalError(const char* format, const args_t&... args)
    {
    	danikk_framework::String fatalErrorBuffer;
    	danikk_framework::format(fatalErrorBuffer, format, args...);
    	danikk_framework::logFatal(fatalErrorBuffer);
    	fatalError();
    }


    template<class ...args_t> inline static void fatalError(const char* message)
    {
    	danikk_framework::logFatal(message);
    	fatalError();
    }
}

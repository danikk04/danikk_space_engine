#pragma once

#include <danikk_space_engine/default.h>
#include <danikk_space_engine/diagnostics/error.h>

namespace danikk_space_engine
{
	extern float screen_ratio_gz;
	extern float screen_ratio_lz;

	static constexpr size_t gl_version_major = 4;
	static constexpr size_t gl_version_minor = 3;

    void exit();

    void setWindowTitle(const String& title);

    float gameTime();

    /** @brief Returns monotonic elapsed time in milliseconds as a wrapping uint32 timestamp. */
    uint32 getMsTimestamp();

    float getTimeFactor();

    /** @brief Returns the last measured frame rate, or zero before the first measurement. */
    uint32 getFPS();

    float getTargetFPS();

    float getTargetFrameDelay();

    uint64 frameCount();

    vec2 getPixelSize();

}

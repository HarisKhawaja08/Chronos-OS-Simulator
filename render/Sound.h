// render/Sound.h — tiny terminal "sound effects" built on the ASCII BEL.
//
// A BEL is the only sound a plain terminal can make portably; we use it
// sparingly (on meaningful events, never every tick) and only when stdout is
// an interactive terminal. Disabled automatically for pipes or NO_SOUND.
#pragma once

#include <chrono>
#include <cstdio>
#include <cstdlib>
#include <thread>

#include "AnsiColors.h"

namespace Sound
{

inline bool& enabled()
{
    static bool on = CHRONOS_ISATTY(1) && !std::getenv("NO_SOUND");
    return on;
}

inline void blip()
{
    if (!enabled()) return;
    std::fputc('\a', stdout);
    std::fflush(stdout);
}

inline void chime()
{
    if (!enabled()) return;
    for (int i = 0; i < 3; ++i)
    {
        std::fputc('\a', stdout);
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(110));
    }
}

inline void fanfare()
{
    if (!enabled()) return;
    const int gaps[] = {90, 90, 90, 220};
    for (int i = 0; i < 4; ++i)
    {
        std::fputc('\a', stdout);
        std::fflush(stdout);
        std::this_thread::sleep_for(std::chrono::milliseconds(gaps[i]));
    }
}

}  // namespace Sound

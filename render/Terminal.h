// render/Terminal.h — raw, single-keypress input (POSIX termios).
//
// Lets the live dashboard react to a key the instant it is pressed, without
// waiting for Enter. When stdin/stdout are not a real terminal (pipes, CI,
// redirection) the helpers cleanly report "not interactive" and callers fall
// back to ordinary line-based input.
#pragma once

#include <cstdio>

#if !defined(_WIN32)
#include <sys/types.h>
#include <termios.h>
#include <unistd.h>
#endif

namespace Term
{

inline bool interactive()
{
#if defined(_WIN32)
    return false;
#else
    return isatty(0) && isatty(1);
#endif
}

#if !defined(_WIN32)

// RAII: put the terminal into non-canonical, no-echo mode while alive.
class RawMode
{
public:
    RawMode()
    {
        if (!isatty(0)) return;
        if (tcgetattr(0, &old_) != 0) return;
        termios raw = old_;
        raw.c_lflag &= ~static_cast<tcflag_t>(ICANON | ECHO);
        raw.c_cc[VMIN] = 1;
        raw.c_cc[VTIME] = 0;
        ok_ = tcsetattr(0, TCSANOW, &raw) == 0;
    }
    ~RawMode()
    {
        if (ok_) tcsetattr(0, TCSANOW, &old_);
    }
    RawMode(const RawMode&) = delete;
    RawMode& operator=(const RawMode&) = delete;

private:
    termios old_{};
    bool ok_ = false;
};

// Blocking read of one byte. Returns -1 on EOF/error, or the byte value.
inline int readKey()
{
    unsigned char c = 0;
    const ssize_t n = ::read(0, &c, 1);
    if (n <= 0) return -1;
    return static_cast<int>(c);
}

#else  // _WIN32: no raw mode support, callers use line input instead

inline int readKey() { return -1; }

#endif

}  // namespace Term

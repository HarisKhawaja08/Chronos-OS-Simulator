// render/AnsiColors.h — colour helpers that silently degrade to plain text
// when stdout isn't a terminal or NO_COLOR is set.
#pragma once

#include <cstdlib>
#include <string>
#include <vector>

#if defined(_WIN32)
#include <io.h>
#define CHRONOS_ISATTY(fd) _isatty(fd)
#else
#include <unistd.h>
#define CHRONOS_ISATTY(fd) isatty(fd)
#endif

namespace Ansi
{

inline bool& enabled()
{
    static bool on = CHRONOS_ISATTY(1) && !std::getenv("NO_COLOR");
    return on;
}

inline std::string sgr(const std::string& code, const std::string& s)
{
    return enabled() ? "\033[" + code + "m" + s + "\033[0m" : s;
}

// ── basic styles ─────────────────────────────────────────────────────────────
inline std::string bold(const std::string& s) { return sgr("1", s); }
inline std::string dim(const std::string& s) { return sgr("2", s); }
inline std::string italic(const std::string& s) { return sgr("3", s); }
inline std::string underline(const std::string& s) { return sgr("4", s); }
inline std::string reverse(const std::string& s) { return sgr("7", s); }
inline std::string blink(const std::string& s) { return sgr("5", s); }

// ── named colours (16-colour ANSI) ───────────────────────────────────────────
inline std::string red(const std::string& s) { return sgr("31", s); }
inline std::string green(const std::string& s) { return sgr("32", s); }
inline std::string yellow(const std::string& s) { return sgr("33", s); }
inline std::string blue(const std::string& s) { return sgr("34", s); }
inline std::string magenta(const std::string& s) { return sgr("35", s); }
inline std::string cyan(const std::string& s) { return sgr("36", s); }
inline std::string white(const std::string& s) { return sgr("37", s); }
inline std::string grey(const std::string& s) { return sgr("90", s); }

// ── 256-colour and truecolour ────────────────────────────────────────────────
inline std::string fg256(int c, const std::string& s) { return sgr("38;5;" + std::to_string(c), s); }
inline std::string bg256(int c, const std::string& s) { return sgr("48;5;" + std::to_string(c), s); }
inline std::string fg(int r, int g, int b, const std::string& s)
{
    return sgr("38;2;" + std::to_string(r) + ";" + std::to_string(g) + ";" + std::to_string(b), s);
}
inline std::string bg(int r, int g, int b, const std::string& s)
{
    return sgr("48;2;" + std::to_string(r) + ";" + std::to_string(g) + ";" + std::to_string(b), s);
}

// ── per-character colour gradient (horizontal, RGB truecolour) ───────────────
// UTF-8 aware: each code point keeps its colour escape intact, so multi-byte
// glyphs (·, —, ╮ …) are never split.
inline std::string gradient(const std::string& s, int r1, int g1, int b1, int r2, int g2, int b2)
{
    if (!enabled()) return s;
    std::vector<std::string> glyphs;
    for (std::size_t i = 0; i < s.size();)
    {
        const unsigned char c = static_cast<unsigned char>(s[i]);
        std::size_t len = 1;
        if ((c & 0xE0) == 0xC0) len = 2;
        else if ((c & 0xF0) == 0xE0) len = 3;
        else if ((c & 0xF8) == 0xF0) len = 4;
        if (i + len > s.size()) len = 1;
        glyphs.push_back(s.substr(i, len));
        i += len;
    }
    const int n = static_cast<int>(glyphs.size());
    std::string out;
    for (int i = 0; i < n; ++i)
    {
        if (glyphs[static_cast<std::size_t>(i)] == " ")
        {
            out += ' ';
            continue;
        }
        const double t = n > 1 ? static_cast<double>(i) / (n - 1) : 0.0;
        const int r = static_cast<int>(r1 + (r2 - r1) * t);
        const int g = static_cast<int>(g1 + (g2 - g1) * t);
        const int b = static_cast<int>(b1 + (b2 - b1) * t);
        out += "\033[1;38;2;" + std::to_string(r) + ";" + std::to_string(g) + ";" + std::to_string(b) + "m";
        out += glyphs[static_cast<std::size_t>(i)];
    }
    out += "\033[0m";
    return out;
}

// Multi-stop vertical gradient, used for the block logo (one colour per line).
inline std::string lineGradient(int line, int lines)
{
    static const int stops[][3] = {{0, 224, 255}, {80, 170, 255}, {150, 110, 255}, {220, 90, 220}, {255, 90, 160}};
    if (!enabled()) return "";
    const int seg = (lines > 1) ? static_cast<int>((static_cast<double>(line) / (lines - 1)) * 4.0) : 0;
    const int a = seg < 4 ? seg : 3;
    const int b = a + 1;
    const double t = static_cast<double>(line) / (lines > 1 ? lines - 1 : 1) * 4.0 - a;
    const int r = static_cast<int>(stops[a][0] + (stops[b][0] - stops[a][0]) * t);
    const int g = static_cast<int>(stops[a][1] + (stops[b][1] - stops[a][1]) * t);
    const int bl = static_cast<int>(stops[a][2] + (stops[b][2] - stops[a][2]) * t);
    return "\033[1;38;2;" + std::to_string(r) + ";" + std::to_string(g) + ";" + std::to_string(bl) + "m";
}

// ── per-process palette ──────────────────────────────────────────────────────
inline int paletteColor(int pid)
{
    static const int palette[] = {39, 208, 41, 171, 220, 203, 45, 141, 149, 215, 81, 177};
    return palette[((pid > 0 ? pid : 1) - 1) % 12];
}

inline std::string pidFg(int pid, const std::string& s) { return sgr("1;38;5;" + std::to_string(paletteColor(pid)), s); }
inline std::string pidBg(int pid, const std::string& s) { return sgr("30;48;5;" + std::to_string(paletteColor(pid)), s); }

// ── cursor / screen control ──────────────────────────────────────────────────
inline std::string clearScreenSeq() { return enabled() ? "\033[2J\033[H" : ""; }
inline std::string hideCursor() { return enabled() ? "\033[?25l" : ""; }
inline std::string showCursor() { return enabled() ? "\033[?25h" : ""; }
inline std::string setTitle(const std::string& t) { return enabled() ? "\033]0;" + t + "\a" : ""; }

// ── animated spinner frames ──────────────────────────────────────────────────
inline const char* spinner(int i)
{
    static const char* frames[] = {"⠋", "⠙", "⠹", "⠸", "⠼", "⠴", "⠦", "⠧", "⠇", "⠏"};
    return frames[((i % 10) + 10) % 10];
}

inline const char* pulse(int i)
{
    static const char* frames[] = {"●", "◉", "⊙", "○", "◌", "○", "⊙", "◉"};
    return frames[((i % 8) + 8) % 8];
}

}  // namespace Ansi

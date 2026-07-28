#include <core/log.h>
#include <windows.h>

#include <cstdarg>
#include <cstdio>
#include <mutex>

namespace Core::Log {

    enum class Level : uint8_t { Info, Warn, Error };

    static bool g_inited = false;
    static std::mutex g_mtx;

    static HANDLE g_console = nullptr;
    static WORD   g_defaultAttrs = WORD(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);

    static WORD ColorFor(Level lvl) {
        switch(lvl) {
            case Level::Info:
                return WORD(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_BLUE);
            case Level::Warn:
                return WORD(FOREGROUND_RED | FOREGROUND_GREEN | FOREGROUND_INTENSITY);
            case Level::Error:
                return WORD(FOREGROUND_RED | FOREGROUND_INTENSITY);
            default:
                return g_defaultAttrs;
        }
    }

    static const char* PrefixFor(Level lvl) {
        switch(lvl) {
            case Level::Info:  return "[INFO] ";
            case Level::Warn:  return "[WARN] ";
            case Level::Error: return "[ERROR] ";
            default:           return "[LOG] ";
        }
    }

    void Init() {
        std::scoped_lock lock(g_mtx);
        if(g_inited) return;
        g_inited = true;

        g_console = GetStdHandle(STD_OUTPUT_HANDLE);
        
        if(g_console && g_console != INVALID_HANDLE_VALUE) {
            CONSOLE_SCREEN_BUFFER_INFO info{};
            if(GetConsoleScreenBufferInfo(g_console, &info))
                g_defaultAttrs = info.wAttributes;
        }
        else {
            g_console = nullptr;
        }

        OutputDebugStringA("[ENGINE] Log initialized\n");
    }

    void Shutdown() {
        std::scoped_lock lock(g_mtx);
        if(!g_inited) return;
        OutputDebugStringA("[ENGINE] Log shutdown\n");
        g_inited = false;
    }

    static void vPrint(Level lvl, const char* fmt, va_list args) {
        char msg[2048];
        int n = _vsnprintf_s(msg, sizeof(msg), _TRUNCATE, fmt, args);
        if(n < 0) 
            msg[sizeof(msg) - 1] = '\0';

        char out[2300];
        _snprintf_s(out, sizeof(out), _TRUNCATE, "%s%s\n", PrefixFor(lvl), msg);

        // One lock around sinks to prevent interleaving and color races
        std::scoped_lock lock(g_mtx);

        // Console output (only meaningful if a console is attached and stdout is redirected)
        if(g_console) SetConsoleTextAttribute(g_console, ColorFor(lvl));
        std::fputs(out, stdout);
        std::fflush(stdout);
        if(g_console) SetConsoleTextAttribute(g_console, g_defaultAttrs);

        // VS Output window
        OutputDebugStringA(out);
    }

    void Info(const char* fmt, ...) {
        va_list args; va_start(args, fmt);
        vPrint(Level::Info, fmt, args);
        va_end(args);
    }

    void Warn(const char* fmt, ...) {
        va_list args; va_start(args, fmt);
        vPrint(Level::Warn, fmt, args);
        va_end(args);
    }

    void Error(const char* fmt, ...) {
        va_list args; va_start(args, fmt);
        vPrint(Level::Error, fmt, args);
        va_end(args);
    }

}

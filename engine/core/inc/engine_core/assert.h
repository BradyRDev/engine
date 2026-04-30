#ifndef ENGINE_ASSERT_H_
#define ENGINE_ASSERT_H_

#include <cstdlib>
#include <cstdio>

#if defined(_WIN32)
#include <windows.h>
#endif

// If log is available, we can use it; but asserts must also work without it.
// Keep include optional: include log.h only if you want assert to route through logger.
#include <engine_core/log.h>

#if defined(_MSC_VER)
#define ENGINE_DEBUGBREAK() __debugbreak()
#else
#define ENGINE_DEBUGBREAK() ((void)0)
#endif

#if defined(_MSC_VER)
#define ENGINE_FUNC_NAME __FUNCSIG__
#elif defined(__GNUC__) || defined(__clang__)
#define ENGINE_FUNC_NAME __PRETTY_FUNCTION__
#else
#define ENGINE_FUNC_NAME __func__
#endif

namespace ENGINE::ASSERT_ {

    inline bool DebuggerAttached() {
#if defined(_WIN32)
        return IsDebuggerPresent() != 0;
#else
        return true; // best-effort fallback
#endif
    }

    // Fallback output path (works even if logging isn't ready)
    inline void FallbackPrint(const char* text) {
#if defined(_WIN32)
        OutputDebugStringA(text);
#endif
        std::fputs(text, stderr);
        std::fflush(stderr);
    }

    inline void Fail(const char* expr, const char* file, int line, const char* func, const char* msg) {
        // Prefer logger if available
        if(msg) {
            ENGINE_LOG_ERROR("ASSERT FAILED: %s | %s (%s:%d) :: %s", expr, msg, file, line, func);
        }
        else {
            ENGINE_LOG_ERROR("ASSERT FAILED: %s (%s:%d) :: %s", expr, file, line, func);
        }

        // Also emit a fallback line (covers "logger not inited" or console not present cases)
        // Keep it short-ish.
        char buf[2048];
#if defined(_MSC_VER)
        if(msg) {
            _snprintf_s(buf, sizeof(buf), _TRUNCATE,
                "ASSERT FAILED: %s | %s (%s:%d)\n", expr, msg, file, line);
        }
        else {
            _snprintf_s(buf, sizeof(buf), _TRUNCATE,
                "ASSERT FAILED: %s (%s:%d)\n", expr, file, line);
        }
#else
        // non-MSVC fallback
        if(msg) {
            std::snprintf(buf, sizeof(buf),
                "ASSERT FAILED: %s | %s (%s:%d)\n", expr, msg, file, line);
        }
        else {
            std::snprintf(buf, sizeof(buf),
                "ASSERT FAILED: %s (%s:%d)\n", expr, file, line);
        }
#endif
        FallbackPrint(buf);

        if(DebuggerAttached()) ENGINE_DEBUGBREAK();
        std::abort();
    }

} // namespace ENGINE::ASSERT_

// Debug-only asserts (stripped in Release)
#if !defined(NDEBUG)

#define ENGINE_ASSERT(x) \
    do { \
        if(!(x)) { \
            ::ENGINE::ASSERT_::Fail(#x, __FILE__, __LINE__, ENGINE_FUNC_NAME, nullptr); \
        } \
    } while(0)

#define ENGINE_ASSERT_MSG(x, msg) \
    do { \
        if(!(x)) { \
            ::ENGINE::ASSERT_::Fail(#x, __FILE__, __LINE__, ENGINE_FUNC_NAME, (msg)); \
        } \
    } while(0)

#else

#define ENGINE_ASSERT(x) ((void)0)
#define ENGINE_ASSERT_MSG(x, msg) ((void)0)

#endif

// Optional: always-on checks (useful for validating external input in Release too)
#define ENGINE_CHECK(x) \
  do { \
      if(!(x)) { \
          ::ENGINE::ASSERT_::Fail(#x, __FILE__, __LINE__, ENGINE_FUNC_NAME, "CHECK failed"); \
      } \
  } while(0)

#endif
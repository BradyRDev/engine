#ifndef ENGINE_LOG_H_
#define ENGINE_LOG_H_


namespace ENGINE::LOG {
    void Init();
    void Shutdown();
    void Info(const char* fmt, ...);
    void Warn(const char* fmt, ...);
    void Error(const char* fmt, ...);
}

// Compile-time logging controls
// In Release (NDEBUG defined): strip INFO by default, keep WARN/ERROR.

#if defined(NDEBUG)

#define ENGINE_LOG_INFO(...)  ((void)0)
#define ENGINE_LOG_WARN(...)  ((void)0)

#else

#define ENGINE_LOG_INFO(...)  \
        do { ::ENGINE::LOG::Info(__VA_ARGS__); } while(0)

#define ENGINE_LOG_WARN(...)  \
        do { ::ENGINE::LOG::Warn(__VA_ARGS__); } while(0)

#endif

#define ENGINE_LOG_ERROR(...)  \
    do { ::ENGINE::LOG::Error(__VA_ARGS__); } while(0)

#endif
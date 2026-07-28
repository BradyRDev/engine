#ifndef CORE_LOG_H_
#define CORE_LOG_H_


namespace Core::Log {
    void Init();
    void Shutdown();
    void Info(const char* fmt, ...);
    void Warn(const char* fmt, ...);
    void Error(const char* fmt, ...);
}

// Compile-time logging controls
// In Release (NDEBUG defined): strip INFO by default, keep WARN/ERROR.

#if defined(NDEBUG)

#define CORE_LOG_INFO(...)  ((void)0)
#define CORE_LOG_WARN(...)  ((void)0)

#else

#define CORE_LOG_INFO(...)  \
        do { ::Core::Log::Info(__VA_ARGS__); } while(0)

#define CORE_LOG_WARN(...)  \
        do { ::Core::Log::Warn(__VA_ARGS__); } while(0)

#endif

#define CORE_LOG_ERROR(...)  \
    do { ::Core::Log::Error(__VA_ARGS__); } while(0)

#endif
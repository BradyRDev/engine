#ifndef ENGINE_DEBUG_CONSOLE_H_
#define ENGINE_DEBUG_CONSOLE_H_

namespace ENGINE::PLATFORM::DEBUG_CON {

    struct DebugConsoleDesc {
        bool attachToParentIfPossible = true;
        bool createNewIfNone = true;
        bool redirectStdout = true;
        bool redirectStderr = true;
        const wchar_t* title = L"Engine Console";
    };

    bool EnableDebugConsole(const DebugConsoleDesc& desc = {});
    void DisableDebugConsole();
}


#endif
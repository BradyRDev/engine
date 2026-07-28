#include <engine_platform/debug_console.h>

#include <windows.h>
#include <cstdio>

namespace ENGINE::PLATFORM::DEBUG_CON {

	static bool g_enabled = false;

    bool EnableDebugConsole(const DebugConsoleDesc& desc) {
#if defined(NDEBUG)
        (void)desc;
        return false; // dont allocate/attach console in Release
#else
        if(g_enabled) return true;

        bool haveConsole = false;

        if(desc.attachToParentIfPossible) {
            if(AttachConsole(ATTACH_PARENT_PROCESS)) {
                haveConsole = true;
            }
        }

        if(!haveConsole && desc.createNewIfNone) {
            if(AllocConsole()) {
                haveConsole = true;
            }
        }

        if(!haveConsole) {
            return false;
        }

        if(desc.title) {
            SetConsoleTitleW(desc.title);
        }

        if(desc.redirectStdout) {
            FILE* f = nullptr;
            freopen_s(&f, "CONOUT$", "w", stdout);
        }
        if(desc.redirectStderr) {
            FILE* f = nullptr;
            freopen_s(&f, "CONOUT$", "w", stderr);
        }

        g_enabled = true;
        return true;
#endif
    }

    void DisableDebugConsole() {
#if defined(NDEBUG)
        return;
#else
        if(!g_enabled) return;
        // FreeConsole() is optional; some people prefer leaving it alone.
        // FreeConsole()
        g_enabled = false;
#endif
    }

}
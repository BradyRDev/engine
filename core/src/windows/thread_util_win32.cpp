#include <core/thread_util.h>

#include <windows.h>

#if defined(_MSC_VER)
#include <processthreadsapi.h> // SetThreadDescription (sometimes lives here)
#endif

namespace Thread {

    u32 ThreadId() {
        return (u32)::GetCurrentThreadId();
    }

    void ThreadSetName(const wchar_t* name) {
        if(!name) return;

        // Best option on modern Windows: shows up in VS debugger + Windows tools.
        // Available on Win10+ (and some Win8.1 updates). If missing, just no-op.
        using SetThreadDescriptionFn = HRESULT(WINAPI*)(HANDLE, PCWSTR);

        HMODULE h = ::GetModuleHandleW(L"Kernel32.dll");
        if(!h) return;

        auto pSetThreadDescription =
            (SetThreadDescriptionFn)::GetProcAddress(h, "SetThreadDescription");

        if(pSetThreadDescription) {
            (void)pSetThreadDescription(::GetCurrentThread(), name);
        }

        // Optional: you can keep your existing Win32_SetThreadName(...) mechanism
        // in jobs_win32.cpp if you want legacy debugger support. This core helper
        // is intentionally minimal.
    }

}
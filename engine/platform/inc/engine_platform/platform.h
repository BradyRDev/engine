#ifndef ENGINE_PLATFORM_H_
#define ENGINE_PLATFORM_H_

#include <engine_core/types.h>
#include <engine_core/error.h>

namespace ENGINE::PLATFORM {

    struct WindowDesc {
        const wchar_t* title = L"Engine";
        i32 width = 1280;
        i32 height = 720;
        bool resizable = true;
    };

    // Opaque window handle (definition is OS-specific and lives in .cpp)
    struct Window;

    void Init(void* nativeInstance); // Win32: HINSTANCE
    void Shutdown();

    ENGINE::Error CreatePlatformWindow(Window** outWindow, const WindowDesc& desc);
    ENGINE::Error DestroyPlatformWindow(Window* w);

    // Returns false when app should quit
    bool PumpPlatformMessages(Window* w);

    i32 Width(const Window* w);
    i32 Height(const Window* w);

    bool WasResized(const Window* w);
    void ClearResizedFlag(Window* w);
    void SleepMs(u32 milliseconds);

    enum class MouseMode : u8 {
        Normal = 0,   // cursor free, visible
        Locked = 1    // cursor confined to window, hidden; use raw delta for look
    };

    void SetMouseMode(Window* w, MouseMode mode);
    MouseMode GetMouseMode(Window* w);

    // Escape hatch for renderer integration (Win32: HWND)
    void* NativeHandle(Window* w);

}
#endif
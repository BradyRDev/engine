#ifndef ENGINE_PLATFORM_H_
#define ENGINE_PLATFORM_H_

#include <core/types.h>
#include <core/error.h>

namespace ENGINE::PLATFORM {

    struct WindowDesc {
        const wchar_t* title = L"Engine";
        Core::i32 width = 1280;
        Core::i32 height = 720;
        bool resizable = true;
    };

    // Opaque window handle (definition is OS-specific and lives in .cpp)
    struct Window;

    void Init(void* nativeInstance); // Win32: HINSTANCE
    void Shutdown();

    Core::Error CreatePlatformWindow(Window** outWindow, const WindowDesc& desc);
    Core::Error DestroyPlatformWindow(Window* w);

    // Returns false when app should quit
    bool PumpPlatformMessages(Window* w);

    Core::i32 Width(const Window* w);
    Core::i32 Height(const Window* w);

    bool WasResized(const Window* w);
    void ClearResizedFlag(Window* w);
    void SleepMs(Core::u32 milliseconds);

    enum class MouseMode : Core::u8 {
        Normal = 0,   // cursor free, visible
        Locked = 1    // cursor confined to window, hidden; use raw delta for look
    };

    void SetMouseMode(Window* w, MouseMode mode);
    MouseMode GetMouseMode(Window* w);

    // Escape hatch for renderer integration (Win32: HWND)
    void* NativeHandle(Window* w);

}
#endif
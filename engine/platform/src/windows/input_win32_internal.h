#ifndef WIN32_INPUT_BRIDGE_H_
#define WIN32_INPUT_BRIDGE_H_

#include <engine_platform/input.h>
#include <windows.h>

namespace ENGINE::PLATFORM {
    struct Window; // your opaque window struct in platform_win32.cpp

    // Declare the Win32 message bridge implemented in input_win32.cpp
    LRESULT InputWin32_HandleMessage(ENGINE::PLATFORM::Window* w, HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam);

    InputState& InputGetStateMutable();
}

#endif
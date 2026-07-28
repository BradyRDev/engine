#include <engine_platform/input.h>
#include <core/types.h>
#include <core/error.h>
#include "input_win32_internal.h"

#include <windows.h>

namespace ENGINE::PLATFORM {

	static InputState g_state;

    InputState& InputGetStateMutable() { return g_state; }

    // Small ring buffer for WM_CHAR codepoints
    static constexpr u32 kCharCap = 256;
    static u32 g_charBuf[kCharCap]{};
    static u32 g_charHead = 0;
    static u32 g_charTail = 0;

    static void CharPush(u32 cp) {
        const u32 next = (g_charHead + 1) % kCharCap;
        if(next == g_charTail) {
            // buffer full: drop oldest
            g_charTail = (g_charTail + 1) % kCharCap;
        }
        g_charBuf[g_charHead] = cp;
        g_charHead = next;
    }

    static void ClearTransient() {
        for(int i = 0; i < 256; ++i) {
            g_state.keyPressed[i] = false;
            g_state.keyReleased[i] = false;
        }
        for(int i = 0; i < 5; ++i) {
            g_state.mousePressed[i] = false;
            g_state.mouseReleased[i] = false;
        }
        g_state.mouseDeltaX = 0;
        g_state.mouseDeltaY = 0;
        g_state.wheelDelta = 0;
    }

    Core::Error InputInit() {
        ClearTransient();

        for(int i = 0; i < 256; ++i) g_state.keyDown[i] = false;
        for(int i = 0; i < 5; ++i)   g_state.mouseDown[i] = false;
        g_state.hasFocus = true;

        g_charHead = g_charTail = 0;

        return Core::OK;
    }

    Core::Error InputShutdown() {
        return Core::OK;
    }

    void InputBeginFrame() {
        ClearTransient();

        // clear per-frame controller edges
        for(int i = 0; i < 4; ++i) {
            g_state.pads[i].buttonsPressed = 0;
            g_state.pads[i].buttonsReleased = 0;
        }

        // update modifiers from keyDown snapshot
        g_state.shift = g_state.keyDown[VK_LSHIFT] || g_state.keyDown[VK_RSHIFT] || g_state.keyDown[VK_SHIFT];
        g_state.ctrl = g_state.keyDown[VK_LCONTROL] || g_state.keyDown[VK_RCONTROL] || g_state.keyDown[VK_CONTROL];
        g_state.alt = g_state.keyDown[VK_LMENU] || g_state.keyDown[VK_RMENU] || g_state.keyDown[VK_MENU];
    }

    const InputState& InputGetState() { return g_state; }

    const GamepadState& InputGetGamepad(u32 index) {
        static GamepadState dummy{};
        if(index >= 4)
            return dummy;
        return g_state.pads[index];
    }

    bool InputPopChar(u32& outCodepoint) {
        if(g_charTail == g_charHead) return false;
        outCodepoint = g_charBuf[g_charTail];
        g_charTail = (g_charTail + 1) % kCharCap;
        return true;
    }

    // --- Win32 message hook ---
    // We keep this function in this .cpp and expose it via a forward declaration in platform_win32.cpp.
    LRESULT InputWin32_HandleMessage(Window* w, HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        (void)w;

        switch(msg) {
            case WM_SETFOCUS:
                g_state.hasFocus = true;
                return 1;

            case WM_KILLFOCUS:
                g_state.hasFocus = false;
                // Clear “down” states so keys don’t get stuck
                for(int i = 0; i < 256; ++i) g_state.keyDown[i] = false;
                for(int i = 0; i < 5; ++i) g_state.mouseDown[i] = false;
                return 1;

                // Keyboard (game input)
            case WM_KEYDOWN:
            case WM_SYSKEYDOWN:
            {
                const u32 vk = static_cast<u32>(wParam) & 0xFFu;
                if(vk < 256) {
                    if(!g_state.keyDown[vk]) g_state.keyPressed[vk] = true;
                    g_state.keyDown[vk] = true;
                }
                return 1;
            }

            case WM_KEYUP:
            case WM_SYSKEYUP:
            {
                const u32 vk = static_cast<u32>(wParam) & 0xFFu;
                if(vk < 256) {
                    if(g_state.keyDown[vk]) g_state.keyReleased[vk] = true;
                    g_state.keyDown[vk] = false;
                }
                return 1;
            }

            // Text input (UI/console/chat)
            case WM_CHAR:
            {
                // WM_CHAR gives UTF-16 code units. For now: store as codepoint if BMP.
                // (IME/surrogates can be handled later; this is fine for a first pass.)
                const u32 ch = static_cast<u32>(wParam);
                CharPush(ch);
                return 0;
            }

            // Mouse buttons
            case WM_LBUTTONDOWN: if(!g_state.mouseDown[0]) g_state.mousePressed[0] = true; g_state.mouseDown[0] = true; return 0;
            case WM_LBUTTONUP:   if(g_state.mouseDown[0]) g_state.mouseReleased[0] = true; g_state.mouseDown[0] = false; return 0;

            case WM_RBUTTONDOWN: if(!g_state.mouseDown[1]) g_state.mousePressed[1] = true; g_state.mouseDown[1] = true; return 0;
            case WM_RBUTTONUP:   if(g_state.mouseDown[1]) g_state.mouseReleased[1] = true; g_state.mouseDown[1] = false; return 0;

            case WM_MBUTTONDOWN: if(!g_state.mouseDown[2]) g_state.mousePressed[2] = true; g_state.mouseDown[2] = true; return 0;
            case WM_MBUTTONUP:   if(g_state.mouseDown[2]) g_state.mouseReleased[2] = true; g_state.mouseDown[2] = false; return 0;

            case WM_XBUTTONDOWN:
            {
                const u16 x = HIWORD(wParam);
                const int idx = (x == XBUTTON1) ? 3 : 4;
                if(!g_state.mouseDown[idx]) g_state.mousePressed[idx] = true;
                g_state.mouseDown[idx] = true;
                return 0;
            }
            case WM_XBUTTONUP:
            {
                const u16 x = HIWORD(wParam);
                const int idx = (x == XBUTTON1) ? 3 : 4;
                if(g_state.mouseDown[idx]) g_state.mouseReleased[idx] = true;
                g_state.mouseDown[idx] = false;
                return 0;
            }

            case WM_MOUSEMOVE:
            {
                g_state.mouseX = static_cast<i32>(static_cast<short>(LOWORD(lParam)));
                g_state.mouseY = static_cast<i32>(static_cast<short>(HIWORD(lParam)));
                return 0;
            }

            case WM_MOUSEWHEEL:
            {
                const short delta = GET_WHEEL_DELTA_WPARAM(wParam);
                g_state.wheelDelta += static_cast<i32>(delta / WHEEL_DELTA);
                return 0;
            }

            // Raw mouse delta
            case WM_INPUT:
            {
                RAWINPUT raw{};
                UINT size = sizeof(raw);

                if(GetRawInputData(
                    reinterpret_cast<HRAWINPUT>(lParam),
                    RID_INPUT,
                    &raw,
                    &size,
                    sizeof(RAWINPUTHEADER)) == size) {
                    if(raw.header.dwType == RIM_TYPEMOUSE) {
                        g_state.mouseDeltaX += static_cast<i32>(raw.data.mouse.lLastX);
                        g_state.mouseDeltaY += static_cast<i32>(raw.data.mouse.lLastY);
                    }
                }

                // Per MS docs: call DefWindowProc so the system can perform cleanup (foreground raw input).
                DefWindowProcW(hwnd, msg, wParam, lParam);
                return 0;
            }
        }

        return 1; // not handled
    }

}
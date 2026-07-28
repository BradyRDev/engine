#include <engine_platform/platform.h>
#include <engine_platform/input.h>
#include <core/log.h>
#include <core/assert.h>
#include <core/error.h>

#include "input_win32_internal.h"

#include <windows.h>
#include <new>

namespace ENGINE::PLATFORM {

    static const wchar_t* kWindowClassName = L"EngineWindowClass";

	static HINSTANCE g_hinst = nullptr;

    struct Window {
        HWND hwnd = nullptr;
        i32 width = 0;
        i32 height = 0;
        bool running = false;
        bool resized = false;
        MouseMode mouseMode = MouseMode::Normal;
        bool cursorHidden = false;
        bool inSizeMove = false;
    };

    static void Win32_ShowCursor(bool show) {
        // ShowCursor uses an internal display count. We want a deterministic end state.
        if(show) {
            while(ShowCursor(TRUE) < 0) {}
        }
        else {
            while(ShowCursor(FALSE) >= 0) {}
        }
    }

    static void Win32_ClipCursorToClient(HWND hwnd, bool clip) {
        if(!clip) {
            ClipCursor(nullptr);
            return;
        }

        RECT rc{};
        GetClientRect(hwnd, &rc);

        POINT tl{ rc.left, rc.top };
        POINT br{ rc.right, rc.bottom };
        ClientToScreen(hwnd, &tl);
        ClientToScreen(hwnd, &br);

        RECT clipRect{ tl.x, tl.y, br.x, br.y };
        ClipCursor(&clipRect);
    }

    static void Win32_ApplyMouseMode(Window* w) {
        if(!w || !w->hwnd) return;

        const bool wantLocked = (w->mouseMode == MouseMode::Locked) && !w->inSizeMove;
        const bool hasFocus = (GetForegroundWindow() == w->hwnd);

        if(!wantLocked || !hasFocus) {
            ReleaseCapture();
            Win32_ClipCursorToClient(w->hwnd, false);
            if(w->cursorHidden) {
                Win32_ShowCursor(true);
                w->cursorHidden = false;
            }
            return;
        }

        SetCapture(w->hwnd);
        Win32_ClipCursorToClient(w->hwnd, true);
        if(!w->cursorHidden) {
            Win32_ShowCursor(false);
            w->cursorHidden = true;
        }
    }

	void Init(void* nativeInstance) {
		g_hinst = static_cast<HINSTANCE>(nativeInstance);
		CORE_ASSERT(g_hinst != nullptr);
	}

	void Shutdown() {
		g_hinst = nullptr;
	}

    static LRESULT CALLBACK WndProc(HWND hwnd, UINT msg, WPARAM wParam, LPARAM lParam) {
        // 1) First handle WM_NCCREATE so we can store the Window* for all later messages
        if(msg == WM_NCCREATE) {
            auto* cs = reinterpret_cast<CREATESTRUCTW*>(lParam);
            auto* win = static_cast<Window*>(cs->lpCreateParams);
            SetWindowLongPtrW(hwnd, GWLP_USERDATA, reinterpret_cast<LONG_PTR>(win));
            return DefWindowProcW(hwnd, msg, wParam, lParam);
        }

        // 2) Retrieve Window* for all other messages
        Window* w = reinterpret_cast<Window*>(GetWindowLongPtrW(hwnd, GWLP_USERDATA));

        // 3) Give input first crack at messages (only if we have a valid window pointer)
        if(w) {
            if(msg == WM_SETFOCUS || msg == WM_KILLFOCUS) {
                Win32_ApplyMouseMode(w);
            }

            LRESULT r = InputWin32_HandleMessage(w, hwnd, msg, wParam, lParam);
            if(r == 0)
                return 0; // handled by input
        }

        // 4) Platform/window messages
        switch(msg) {
            case WM_CLOSE:
                DestroyWindow(hwnd);
                return 0;

            case WM_DESTROY:
                PostQuitMessage(0);
                return 0;

            case WM_ENTERSIZEMOVE:
                if(w) {
                    w->inSizeMove = true;
                    Win32_ApplyMouseMode(w); // releases clip/capture, shows cursor if needed
                }
                return 0;

            case WM_EXITSIZEMOVE:
                if(w) {
                    w->inSizeMove = false;
                    Win32_ApplyMouseMode(w); // reapplies lock if mouseMode==Locked
                }
                return 0;

            case WM_SIZE:
                if(w) {
                    w->width = LOWORD(lParam);
                    w->height = HIWORD(lParam);
                    w->resized = true;

                    if(w->mouseMode == MouseMode::Locked) {
                        Win32_ApplyMouseMode(w); // update clip rect while locked
                    }
                }
                return 0;
        }

        return DefWindowProcW(hwnd, msg, wParam, lParam);
    }

    static Core::Error RegisterRawMouse(HWND hwnd) {
        CORE_ASSERT(hwnd != nullptr);

        RAWINPUTDEVICE rid{};
        rid.usUsagePage = 0x01; // Generic Desktop Controls
        rid.usUsage = 0x02;     // Mouse
        rid.dwFlags = 0;        // or RIDEV_INPUTSINK if you want background input
        rid.hwndTarget = hwnd;

        if(!RegisterRawInputDevices(&rid, 1, sizeof(rid))) {
            return Core::GetSystemLastError();
        }
        return Core::OK;
    }

    static Core::Error RegisterWindowClass() {
        WNDCLASSEXW wc{};
        wc.cbSize = sizeof(wc);
        wc.style = CS_HREDRAW | CS_VREDRAW;
        wc.lpfnWndProc = &WndProc;
        wc.hInstance = g_hinst;
        wc.hCursor = LoadCursorW(nullptr, IDC_ARROW);
        wc.hbrBackground = (HBRUSH)GetStockObject(GRAY_BRUSH);
        wc.lpszClassName = kWindowClassName;

        if(!RegisterClassExW(&wc)) {
            DWORD err = GetLastError();
            if(err != ERROR_CLASS_ALREADY_EXISTS) {
                // Convert the last error to our engine Error
                return Core::MakeError(Core::Facility::Win32, (u32)err);
                // or: return ENGINE::System_LastError();  (but beware: GetLastError already read)
            }
        }
        return Core::OK;
    }

    Core::Error CreatePlatformWindow(Window** outWindow, const WindowDesc& desc) {
        if(!outWindow) 
            return Core::ERROR_CODE::InvalidArgument;
        *outWindow = nullptr;

        CORE_ASSERT(g_hinst != nullptr);

        Core::Error err = RegisterWindowClass();
        if(CORE_FAILED(err)) 
            return err;

        Window* w = new(std::nothrow) Window{};
        if(!w) 
            return Core::ERROR_CODE::OutOfMemory;

        w->width = desc.width;
        w->height = desc.height;

        DWORD style = WS_OVERLAPPED | WS_CAPTION | WS_SYSMENU | WS_MINIMIZEBOX;
        if(desc.resizable) style |= WS_THICKFRAME | WS_MAXIMIZEBOX;

        RECT r{ 0, 0, desc.width, desc.height };
        if(!AdjustWindowRect(&r, style, FALSE)) {
            err = Core::GetSystemLastError();
            delete w;
            return err;
        }

        const int winW = r.right - r.left;
        const int winH = r.bottom - r.top;

        w->hwnd = CreateWindowExW(
            0, kWindowClassName, desc.title, style,
            CW_USEDEFAULT, CW_USEDEFAULT, winW, winH,
            nullptr, nullptr, g_hinst, w
        );

        if(!w->hwnd) {
            err = Core::GetSystemLastError();
            delete w;
            return err;
        }

        ShowWindow(w->hwnd, SW_SHOW);
        UpdateWindow(w->hwnd);

        err = RegisterRawMouse(w->hwnd);
        if(CORE_FAILED(err)) {
            DestroyWindow(w->hwnd);
            delete w;
            return err;
        }

        CORE_RETURN_IF_FAILED(InputInit());

        w->running = true;
        *outWindow = w;
        return Core::OK;
    }

    Core::Error DestroyPlatformWindow(Window* w) {
        if(!w) return Core::OK;

        InputShutdown();

        if(w->hwnd) DestroyWindow(w->hwnd);
        delete w;

        return Core::OK;
    }

    bool PumpPlatformMessages(Window* w) {
        if(!w || !w->running) return false;

        MSG msg{};
        while(PeekMessageW(&msg, nullptr, 0, 0, PM_REMOVE)) {
            if(msg.message == WM_QUIT) {
                w->running = false;
                return false;
            }
            TranslateMessage(&msg);
            DispatchMessageW(&msg);
        }
        return true;
    }

    i32 Width(const Window* w) { return w ? w->width : 0; }

    i32 Height(const Window* w) { return w ? w->height : 0; }

    bool WasResized(const Window* w) { return w ? w->resized : false; }

    void ClearResizedFlag(Window* w) { if(w) w->resized = false; }

    void SleepMs(u32 milliseconds) {
        ::Sleep(static_cast<DWORD>(milliseconds));
    }

    void SetMouseMode(Window* w, MouseMode mode) {
        if(!w) return;
        w->mouseMode = mode;
        Win32_ApplyMouseMode(w);
    }

    MouseMode GetMouseMode(Window* w) {
        return w ? w->mouseMode : MouseMode::Normal;
    }

    void* NativeHandle(Window* w) { return w ? w->hwnd : nullptr; }

}
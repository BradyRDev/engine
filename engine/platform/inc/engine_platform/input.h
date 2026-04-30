#ifndef ENGINE_INPUT_H_
#define ENGINE_INPUT_H_

#include <engine_core/types.h>
#include <engine_core/error.h>

namespace ENGINE::PLATFORM {

    struct GamepadState {
        bool connected = false;

        // button bitmasks (XINPUT_GAMEPAD_* bits)
        u16 buttonsDown = 0;
        u16 buttonsPressed = 0;
        u16 buttonsReleased = 0;

        // triggers [0..1]
        f32 lt = 0.0f;
        f32 rt = 0.0f;

        // sticks [-1..1] after deadzone
        f32 lx = 0.0f, ly = 0.0f;
        f32 rx = 0.0f, ry = 0.0f;
    };

    enum class Key : u16 {
        // We’ll use Win32 VK codes directly for now (0..255), stored in u16.
        // This keeps it simple and fast. Later you can map to your own enum.
    };

    enum class MouseButton : u8 { Left = 0, Right = 1, Middle = 2, X1 = 3, X2 = 4 };

    struct InputState {
        // Keyboard (VK 0..255)
        bool keyDown[256]{};
        bool keyPressed[256]{};   // went down this frame
        bool keyReleased[256]{};  // went up this frame

        // Mouse buttons
        bool mouseDown[5]{};
        bool mousePressed[5]{};
        bool mouseReleased[5]{};

        // Mouse position (client coords) + raw delta (accumulated per-frame)
        i32 mouseX = 0;
        i32 mouseY = 0;
        i32 mouseDeltaX = 0;
        i32 mouseDeltaY = 0;

        // Wheel (accumulated per-frame, in “detents”; 1 = WHEEL_DELTA)
        i32 wheelDelta = 0;

        // Focus state
        bool hasFocus = true;

        // Modifiers convenience
        bool shift = false;
        bool ctrl = false;
        bool alt = false;

        GamepadState pads[4]{};
    };

    ENGINE::Error InputInit();
    ENGINE::Error InputShutdown();

    void InputBeginFrame();
    void InputPollControllers();
    void InputSetGamepadVibration(u32 index, f32 leftMotor, f32 rightMotor);

    const InputState& InputGetState();
    const GamepadState& InputGetGamepad(u32 index);

    bool InputPopChar(u32& outCodepoint);
}


#endif
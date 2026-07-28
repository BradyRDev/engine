#ifndef ENGINE_INPUT_H_
#define ENGINE_INPUT_H_

#include <core/types.h>
#include <core/error.h>

namespace ENGINE::PLATFORM {

    struct GamepadState {
        bool connected = false;

        // button bitmasks (XINPUT_GAMEPAD_* bits)
        Core::u16 buttonsDown = 0;
        Core::u16 buttonsPressed = 0;
        Core::u16 buttonsReleased = 0;

        // triggers [0..1]
        Core::f32 lt = 0.0f;
        Core::f32 rt = 0.0f;

        // sticks [-1..1] after deadzone
        Core::f32 lx = 0.0f, ly = 0.0f;
        Core::f32 rx = 0.0f, ry = 0.0f;
    };

    enum class Key : Core::u16 {
        // We’ll use Win32 VK codes directly for now (0..255), stored in u16.
        // This keeps it simple and fast. Later you can map to your own enum.
    };

    enum class MouseButton : Core::u8 { Left = 0, Right = 1, Middle = 2, X1 = 3, X2 = 4 };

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
        Core::i32 mouseX = 0;
        Core::i32 mouseY = 0;
        Core::i32 mouseDeltaX = 0;
        Core::i32 mouseDeltaY = 0;

        // Wheel (accumulated per-frame, in “detents”; 1 = WHEEL_DELTA)
        Core::i32 wheelDelta = 0;

        // Focus state
        bool hasFocus = true;

        // Modifiers convenience
        bool shift = false;
        bool ctrl = false;
        bool alt = false;

        GamepadState pads[4]{};
    };

    Core::Error InputInit();
    Core::Error InputShutdown();

    void InputBeginFrame();
    void InputPollControllers();
    void InputSetGamepadVibration(Core::u32 index, Core::f32 leftMotor, Core::f32 rightMotor);

    const InputState& InputGetState();
    const GamepadState& InputGetGamepad(Core::u32 index);

    bool InputPopChar(Core::u32& outCodepoint);
}


#endif
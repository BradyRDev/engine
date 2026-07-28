#include <engine_platform/input.h>
#include <core/types.h>
#include "input_win32_internal.h"

#include <windows.h>
#include <Xinput.h>


namespace ENGINE::PLATFORM {

    static inline f32 Clamp01(f32 v) { return v < 0.f ? 0.f : (v > 1.f ? 1.f : v); }

    static inline f32 NormalizeStick(SHORT v, SHORT deadzone) {
        const int iv = static_cast<int>(v);
        const int adz = static_cast<int>(deadzone);
        const int av = iv >= 0 ? iv : -iv;

        if(av <= adz) return 0.0f;

        // scale remaining range to [0..1]
        const f32 sign = (iv >= 0) ? 1.0f : -1.0f;
        const f32 norm = (static_cast<f32>(av - adz) / static_cast<f32>(32767 - adz));
        return sign * (norm > 1.0f ? 1.0f : norm);
    }

    // How often to probe for disconnected controllers (in frames)
    constexpr int kDisconnectedPollIntervalFrames = 30;

    void InputPollControllers() {

        static DWORD s_lastPacket[4] = { 0,0,0,0 };
        static int   s_disconnectedCountdown[4] = { 0,0,0,0 };

        InputState& st = InputGetStateMutable();

        for(DWORD i = 0; i < 4; ++i) {

            GamepadState& pad = st.pads[i];

            // If we think it's disconnected, only probe occasionally
            if(!pad.connected) {
                if(s_disconnectedCountdown[i] > 0) {
                    --s_disconnectedCountdown[i];
                    continue;
                }
            }

            XINPUT_STATE xi{};
            const DWORD res = XInputGetState(i, &xi);

            if(res != ERROR_SUCCESS) {
                // Mark disconnected and throttle future probes
                if(pad.connected) {
                    XINPUT_VIBRATION vib{};
                    XInputSetState(i, &vib);
                    // just transitioned to disconnected
                    pad.connected = false;
                    pad.buttonsDown = 0;
                    pad.lt = pad.rt = 0.0f;
                    pad.lx = pad.ly = pad.rx = pad.ry = 0.0f;
                    s_lastPacket[i] = 0;
                }

                s_disconnectedCountdown[i] = kDisconnectedPollIntervalFrames;
                continue;
            }

            // Connected
            if(!pad.connected) {
                // Reconnected: clear historical state so "Pressed" doesn't glitch
                pad.connected = true;
                pad.buttonsDown = 0;
                s_lastPacket[i] = 0;
            }
            else {
                pad.connected = true;
            }

            // Packet number optimization: if nothing changed since last poll, skip processing
            if(xi.dwPacketNumber == s_lastPacket[i]) {
                continue;
            }
            s_lastPacket[i] = xi.dwPacketNumber;

            const u16 newButtons = static_cast<u16>(xi.Gamepad.wButtons);
            const u16 oldButtons = pad.buttonsDown;

            pad.buttonsDown = newButtons;
            pad.buttonsPressed = static_cast<u16>(newButtons & ~oldButtons);
            pad.buttonsReleased = static_cast<u16>(~newButtons & oldButtons);

            pad.lt = Clamp01(static_cast<f32>(xi.Gamepad.bLeftTrigger) / 255.0f);
            pad.rt = Clamp01(static_cast<f32>(xi.Gamepad.bRightTrigger) / 255.0f);

            // deadzones per MS defaults
            pad.lx = NormalizeStick(xi.Gamepad.sThumbLX, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
            pad.ly = NormalizeStick(xi.Gamepad.sThumbLY, XINPUT_GAMEPAD_LEFT_THUMB_DEADZONE);
            pad.rx = NormalizeStick(xi.Gamepad.sThumbRX, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
            pad.ry = NormalizeStick(xi.Gamepad.sThumbRY, XINPUT_GAMEPAD_RIGHT_THUMB_DEADZONE);
        }
    }

    static inline WORD ClampMotor(f32 v) {
        if(v < 0.0f) v = 0.0f;
        if(v > 1.0f) v = 1.0f;
        return static_cast<WORD>(v * 65535.0f);
    }

    void InputSetGamepadVibration(u32 index, f32 leftMotor, f32 rightMotor) {
        if(index >= 4)
            return;

        XINPUT_VIBRATION vib{};
        vib.wLeftMotorSpeed = ClampMotor(leftMotor);
        vib.wRightMotorSpeed = ClampMotor(rightMotor);

        XInputSetState(static_cast<DWORD>(index), &vib);
    }

}
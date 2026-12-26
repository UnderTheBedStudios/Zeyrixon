#pragma once

#include <Zeyrixon/Core/Input.h>

namespace Zeyrixon
{
    class WindowsInput : public Input
    {
    protected:

        // ------- Keyboard and Mouse Zone -------
        virtual bool IsKeyPressedImpl(int keycode) override;

        virtual bool IsMouseButtonPressedImpl(int button) override;
        virtual std::pair<float, float> GetMousePosImpl() override;
        virtual float GetMouseXImpl() override;
        virtual float GetMouseYImpl() override;
        virtual void SetCursorModeImpl(CursorMode mode) override;
        virtual CursorMode GetCursorModeImpl() override;

        // ------- Gamepad Zone -------

        virtual bool IsGamepadConnectedImpl(int gamepad) override;
        virtual bool IsGamepadButtonPressedImpl(int gamepad, int gamepadcode) override;

        virtual float GetGamepadAxisImpl(int gamepad, int gamepadaxis) override;
    };
}

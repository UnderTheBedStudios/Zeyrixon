#pragma once

#include <Zeyrixon/Core/Core.h>

namespace Zeyrixon
{
    enum class CursorMode { Normal, Hidden, Locked };
    class Z_API Input
    {
    public:

        // ------- Keyboard and Mouse Zone -------

        inline static bool IsKeyPressed(int keycode) { return s_Instance->IsKeyPressedImpl(keycode); }

        inline static bool IsMouseButtonPressed(int button) { return s_Instance->IsMouseButtonPressedImpl(button); }
        inline static std::pair<float, float> GetMousePos() { return s_Instance->GetMousePosImpl(); }
        inline static float GetMouseX() { return s_Instance->GetMouseXImpl(); }
        inline static float GetMouseY() { return s_Instance->GetMouseYImpl(); }

        inline static void SetCursorMode(CursorMode mode)   { s_Instance->SetCursorModeImpl(mode); }
        inline static CursorMode GetCursorMode()            { return s_Instance->GetCursorModeImpl(); }

        // ------- Gamepad Zone -------

        inline static bool IsGamepadButtonPressed(int gamepad, int gamepadcode) { return s_Instance->IsGamepadButtonPressedImpl(gamepad, gamepadcode); }

        inline static float GetGamepadAxis(int gamepad, int gamepadaxis) { return s_Instance->GetGamepadAxisImpl(gamepad, gamepadaxis); }

    protected:

        // ------- Keyboard and Mouse Zone -------

        virtual bool IsKeyPressedImpl(int keycode) = 0;

        virtual bool IsMouseButtonPressedImpl(int button) = 0;
        virtual std::pair<float, float> GetMousePosImpl() = 0;
        virtual float GetMouseXImpl() = 0;
        virtual float GetMouseYImpl() = 0;

        virtual void SetCursorModeImpl(CursorMode mode) = 0;
        virtual CursorMode GetCursorModeImpl() = 0;

        // ------- Gamepad Zone -------

        virtual bool IsGamepadButtonPressedImpl(int gamepad, int gamepadcode) = 0;

        virtual float GetGamepadAxisImpl(int gamepad, int gamepadaxis) = 0;

    private:
        static Input* s_Instance;
    };
}

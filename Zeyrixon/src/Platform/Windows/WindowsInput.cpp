#include <pch.h>

#include <Platform/Windows/WindowsInput.h>
#include <Zeyrixon/Core/Application.h>
#include <Zeyrixon/Core/Log.h>

#include <GLFW/glfw3.h>
#include <algorithm>
#include <cmath>

namespace Zeyrixon
{
    namespace
    {
        constexpr float kGamepadStickDeadzone = 0.15f;

        float ApplyGamepadStickDeadzone(float value)
        {
            const float magnitude = std::abs(value);
            if (magnitude <= kGamepadStickDeadzone)
                return 0.0f;

            const float remappedMagnitude = (magnitude - kGamepadStickDeadzone) / (1.0f - kGamepadStickDeadzone);
            return std::copysign(remappedMagnitude, value);
        }
    }

    Input* Input::s_Instance = new WindowsInput();

    bool WindowsInput::IsKeyPressedImpl(int keycode)
    {
        auto window = static_cast<GLFWwindow*>(Application::Get().GetWindow()->GetNativeWindow());
        auto state = glfwGetKey(window, keycode);

        return state == GLFW_PRESS || state == GLFW_REPEAT;
    }

    bool WindowsInput::IsMouseButtonPressedImpl(int button)
    {
        auto window = static_cast<GLFWwindow*>(Application::Get().GetWindow()->GetNativeWindow());
        auto state = glfwGetMouseButton(window, button);

        return state == GLFW_PRESS;
    }

    std::pair<float, float> WindowsInput::GetMousePosImpl()
    {
        auto window = static_cast<GLFWwindow*>(Application::Get().GetWindow()->GetNativeWindow());
        double xpos, ypos;
        glfwGetCursorPos(window, &xpos, &ypos);

        return { (float)xpos, (float)ypos };
    }

    float WindowsInput::GetMouseXImpl()
    {
        auto[x,y] = GetMousePosImpl();
        return x;
    }

    float WindowsInput::GetMouseYImpl()
    {
        auto[x,y] = GetMousePosImpl();
        return y;
    }

    void WindowsInput::SetCursorModeImpl(CursorMode mode)
    {
        auto window = static_cast<GLFWwindow*>(Application::Get().GetWindow()->GetNativeWindow());

        int glfwMode = GLFW_CURSOR_NORMAL;
        if (mode == CursorMode::Hidden) glfwMode = GLFW_CURSOR_HIDDEN;
        if (mode == CursorMode::Locked) glfwMode = GLFW_CURSOR_DISABLED;

        glfwSetInputMode(window, GLFW_CURSOR, glfwMode);

        /* Raw motion skips the OS pointer acceleration, which feels better for a camera.
           It only has an effect while the cursor is locked. */
        if (glfwRawMouseMotionSupported())
            glfwSetInputMode(window, GLFW_RAW_MOUSE_MOTION, mode == CursorMode::Locked ? GLFW_TRUE : GLFW_FALSE);
    }

    CursorMode WindowsInput::GetCursorModeImpl()
    {
        auto window = static_cast<GLFWwindow*>(Application::Get().GetWindow()->GetNativeWindow());

        int glfwMode = glfwGetInputMode(window, GLFW_CURSOR);

        if (glfwMode == GLFW_CURSOR_NORMAL) return CursorMode::Normal;
        if (glfwMode == GLFW_CURSOR_HIDDEN) return CursorMode::Hidden;
        if (glfwMode == GLFW_CURSOR_DISABLED) return CursorMode::Locked;

        Z_CORE_WARN("Couldn't find the Cursor Mode!");

        return CursorMode::Normal;
    }



    bool WindowsInput::IsGamepadButtonPressedImpl(int gamepad, int gamepadcode)
    {
        if (gamepad < GLFW_JOYSTICK_1 || gamepad > GLFW_JOYSTICK_LAST
            || gamepadcode < GLFW_GAMEPAD_BUTTON_A || gamepadcode > GLFW_GAMEPAD_BUTTON_LAST
            || !IsGamepadConnectedImpl(gamepad))
            return false;

        GLFWgamepadstate state{};
        if (!glfwGetGamepadState(gamepad, &state))
            return false;

        return state.buttons[gamepadcode] == GLFW_PRESS;
    }

    bool WindowsInput::IsGamepadConnectedImpl(int gamepad)
    {
        return gamepad >= GLFW_JOYSTICK_1 && gamepad <= GLFW_JOYSTICK_LAST
            && glfwJoystickIsGamepad(gamepad) == GLFW_TRUE;
    }

    float WindowsInput::GetGamepadAxisImpl(int gamepad, int gamepadaxis)
    {
        if (gamepad < GLFW_JOYSTICK_1 || gamepad > GLFW_JOYSTICK_LAST
            || gamepadaxis < GLFW_GAMEPAD_AXIS_LEFT_X || gamepadaxis > GLFW_GAMEPAD_AXIS_LAST
            || !IsGamepadConnectedImpl(gamepad))
            return 0.0f;

        GLFWgamepadstate state{};
        if (!glfwGetGamepadState(gamepad, &state))
            return 0.0f;

        const float rawValue = state.axes[gamepadaxis];
        if (!std::isfinite(rawValue))
            return 0.0f;

        const float value = std::clamp(rawValue, -1.0f, 1.0f);
        if (gamepadaxis == GLFW_GAMEPAD_AXIS_LEFT_TRIGGER || gamepadaxis == GLFW_GAMEPAD_AXIS_RIGHT_TRIGGER)
            return std::clamp((value + 1.0f) * 0.5f, 0.0f, 1.0f);

        return ApplyGamepadStickDeadzone(value);
    }
}

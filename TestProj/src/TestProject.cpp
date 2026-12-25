#include "Zeyrixon/Core/Application.h"
#include <Zeyrixon.h>

#include <Platform/OpenGL/OpenGLRender.h>
#include <Platform/OpenGL/OpenGLVertexArray.h>
#include <Platform/OpenGL/OpenGLBuffer.h>
#include <Platform/OpenGL/OpenGLShader.h>
#include <Platform/OpenGL/OpenGLUniformBuffer.h>

#include <glm/gtc/matrix_transform.hpp>

#include <cmath>

class TestLayer : public Zeyrixon::Layer
{
public:
    TestLayer()
        : Layer("Test")
    {
    }

    void OnAttach() override
    {
        float vertices[3 * 3] = {
            -0.5f, -0.5f, 0.0f,
             0.5f, -0.5f, 0.0f,
             0.0f,  0.5f, 0.0f
        };
        uint32_t indices[3] = { 0, 1, 2 };

        m_VertexArray = std::make_shared<Zeyrixon::OpenGLVertexArray>();

        auto vertexBuffer = std::make_shared<Zeyrixon::OpenGLVertexBuffer>(vertices, sizeof(vertices));
        vertexBuffer->SetLayout({
            { Zeyrixon::ShaderDataType::Float3, "a_Position" }
        });
        m_VertexArray->AddVertexBuffer(vertexBuffer);

        auto indexBuffer = std::make_shared<Zeyrixon::OpenGLIndexBuffer>(indices, 3);
        m_VertexArray->SetIndexBuffer(indexBuffer);

        std::string vertexSrc = R"(
            #version 450 core
            layout(location = 0) in vec3 a_Position;

            layout(std140, binding = 0) uniform CameraData
            {
                mat4 u_ViewProjection;
            };

            void main()
            {
                gl_Position = u_ViewProjection * vec4(a_Position, 1.0);
            }
        )";

        std::string fragmentSrc = R"(
            #version 450 core
            out vec4 color;
            void main()
            {
                color = vec4(0.8, 0.3, 0.2, 1.0);
            }
        )";

        m_Shader = std::make_shared<Zeyrixon::OpenGLShader>("Test", vertexSrc, fragmentSrc);

        m_CameraUniformBuffer = std::make_shared<Zeyrixon::OpenGLUniformBuffer>(sizeof(glm::mat4), 0);
    }

    void OnUpdate(Zeyrixon::DeltaTime dt) override
    {
        static int previousJoystickState[16]{};
        static bool hasPreviousJoystickState = false;

        for (int i = 0; i < 16; i++)
        {
            const int present = Zeyrixon::Application::Get().JoystickPresent(i);

            if (!hasPreviousJoystickState || present != previousJoystickState[i])
            {
                Z_INFO("Joystick {0}: {1}", i, present);
                if (present)
                    Z_INFO("Joystick {0} Axes Count: {1}", i, Zeyrixon::Application::Get().GetAxesCount(i));
            }

            previousJoystickState[i] = present;
        }

        hasPreviousJoystickState = true;

        auto& app = Zeyrixon::Application::Get();
        float leftStickX = 0.0f;
        float leftStickY = 0.0f;
        float rightStickX = 0.0f;
        float rightStickY = 0.0f;
        float leftTrigger = 0.f;
        float rightTrigger = 0.f;
        const int axesCount = app.GetAxesCount(0);
        if (app.JoystickPresent(0))
        {
            if (axesCount > Z_GAMEPAD_AXIS_LEFT_Y)
            {
                leftStickX = Zeyrixon::Input::GetGamepadAxis(0, Z_GAMEPAD_AXIS_LEFT_X);
                leftStickY = Zeyrixon::Input::GetGamepadAxis(0, Z_GAMEPAD_AXIS_LEFT_Y);
            }
            if (axesCount > Z_GAMEPAD_AXIS_RIGHT_Y)
            {
                rightStickX = Zeyrixon::Input::GetGamepadAxis(0, Z_GAMEPAD_AXIS_RIGHT_X);
                rightStickY = Zeyrixon::Input::GetGamepadAxis(0, Z_GAMEPAD_AXIS_RIGHT_Y);
            }
            if (axesCount > Z_GAMEPAD_AXIS_LEFT_TRIGGER)
                leftTrigger = Zeyrixon::Input::GetGamepadAxis(0, Z_GAMEPAD_AXIS_LEFT_TRIGGER);
            if (axesCount > Z_GAMEPAD_AXIS_RIGHT_TRIGGER)
                rightTrigger = Zeyrixon::Input::GetGamepadAxis(0, Z_GAMEPAD_AXIS_RIGHT_TRIGGER);
        }

        static float lastLoggedValues[6]{};
        static bool hasLoggedGamepadState = false;
        const float currentValues[6] = {
            leftStickX, leftStickY, rightStickX, rightStickY, leftTrigger, rightTrigger
        };
        bool gamepadStateChanged = !hasLoggedGamepadState;
        for (int i = 0; i < 6 && !gamepadStateChanged; i++)
            gamepadStateChanged = std::abs(currentValues[i] - lastLoggedValues[i]) >= 0.05f;

        if (gamepadStateChanged)
        {
            Z_INFO("Gamepad 0 axes: left=({0}, {1}), right=({2}, {3}), triggers=({4}, {5})",
                leftStickX, leftStickY, rightStickX, rightStickY, leftTrigger, rightTrigger);
            for (int i = 0; i < 6; i++)
                lastLoggedValues[i] = currentValues[i];
            hasLoggedGamepadState = true;
        }

        if (Zeyrixon::Input::IsGamepadButtonPressed(0, Z_GAMEPAD_BUTTON_A))
            Z_INFO("Gamepad 0 has Button A clicked!");

        auto window = Zeyrixon::Application::Get().GetWindow();
        float aspect = (float)window->GetWidth() / (float)window->GetHeight();
        glm::mat4 viewProjection = glm::ortho(-aspect, aspect, -1.0f, 1.0f, -1.0f, 1.0f);
        m_CameraUniformBuffer->SetData(&viewProjection, sizeof(glm::mat4));

        m_Shader->Bind();
        Zeyrixon::OpenGLRender::DrawIndexed(m_VertexArray);
    }

private:
    std::shared_ptr<Zeyrixon::OpenGLVertexArray> m_VertexArray;
    std::shared_ptr<Zeyrixon::OpenGLShader> m_Shader;
    std::shared_ptr<Zeyrixon::OpenGLUniformBuffer> m_CameraUniformBuffer;
};

namespace
{
    /* It inherits from the Application so that it can have the same functions and yah */
    class TestProject : public Zeyrixon::Application
    {
    public:
        TestProject()
        {
            PushLayer(new TestLayer());
        }

        ~TestProject()
        {

        }
    };
}

/* This just makes it so that your app exists :) */
Zeyrixon::Application* Zeyrixon::CreateApplication(Zeyrixon::ApplicationCommandLineArgs args)
{
    TestProject* project = new TestProject();
    project->UseDefaultWindowImage();
    project->ChangeWindowTitle("Test Project");
    return project;
}

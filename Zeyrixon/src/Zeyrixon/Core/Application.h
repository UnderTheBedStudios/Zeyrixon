#pragma once

#include <Zeyrixon/Core/Core.h>
#include <Zeyrixon/Events/Event.h>
#include <Zeyrixon/Core/LayerStack.h>
#include <Zeyrixon/Events/ApplicationEvent.h>
#include <Zeyrixon/Core/Window.h>

#include <Zeyrixon/Core/DeltaTime.h>
#include <atomic>
#include <vector>
#include <memory>
#include <mutex>
#include <string>

namespace Zeyrixon
{
    class ImGuiLayer;
    class ApplicationTaskThread;

    struct ApplicationCommandLineArgs
    {
        int Count = 0;
        char** Args = nullptr;

        const char* operator[](int index) const
        {
            return Args[index];
        }
    };

    class Z_API Application
    {
    public:
        Application(const ApplicationCommandLineArgs& args = ApplicationCommandLineArgs());
        virtual ~Application();

        const ApplicationCommandLineArgs& GetCommandLineArgs() const { return m_CommandLineArgs; }

        void Run();
        void OnEvent(Event& e);

        std::shared_ptr<Window> GetWindow() { return m_Window; }
        void ChangeWindowImage(const char* path);
        /* Sets the engine's built-in icon (compiled into the binary, no files needed). */
        void UseDefaultWindowImage();
        void ChangeWindowTitle(const char* name);

        std::vector<int> JoysticksPresent() { return m_JoysticksPresent; }
        /* The index goes from 0 -> 15 because there can be 16 Joysticks total */
        int JoystickPresent(int index) const { return index >= 0 && index < 16 ? m_JoysticksPresent[index] : 0; }

        std::vector<int> GetAxesesCount() { return m_AxesCount; }
        void SetAxesesCount(int index, int count) { m_AxesCount[index] = count; }
        int GetAxesCount(int index) const { return index >= 0 && index < 16 ? m_AxesCount[index] : 0; }

        std::vector<int> GetButtonsCount() { return m_ButtonCount; }
        void SetButtonCount(int index, int count) { m_ButtonCount[index] = count; }
        int GetButtonCount(int index) const { return index >= 0 && index < 16 ? m_ButtonCount[index] : 0; }

        std::vector<int> m_AxesCount = std::vector<int>(16, 0);
        std::vector<int> m_ButtonCount = std::vector<int>(16, 0);

        // --------- Layer Stuff ---------

        void PushLayer(Layer* layer);
        void PushOverlay(Layer* overlay);

        ImGuiLayer* GetImGuiLayer() { return m_ImGuiLayer; }
        static Application& Get() { return *s_Instance; }

    private:
        bool OnWindowClose(WindowCloseEvent& e);
        bool OnWindowResize(WindowResizeEvent& e);

        std::shared_ptr<Window> m_Window;
        bool m_Running = true;
        LayerStack m_LayerStack;
        ImGuiLayer* m_ImGuiLayer;
        std::unique_ptr<ApplicationTaskThread> m_RenderThread;
        std::unique_ptr<ApplicationTaskThread> m_EditorThread;
        ApplicationCommandLineArgs m_CommandLineArgs;

        std::vector<int> m_JoysticksPresent = std::vector<int>(16, 0);

        DeltaTime m_DT;
        float m_LastTime = 0.f;
        bool m_HasPendingResize = false;
        uint32_t m_PendingResizeWidth = 0;
        uint32_t m_PendingResizeHeight = 0;
        std::mutex m_WindowTitleMutex;
        std::string m_PendingWindowTitle;
        bool m_HasPendingWindowTitle = false;

        static Application* s_Instance;
    };

    // Implemented per-application (e.g. in ZeyrixonEditor/src/main.cpp)
    Application* CreateApplication(ApplicationCommandLineArgs args);
}

#pragma once

#include <pch.h>

#include <Zeyrixon/Core/Core.h>
#include <Zeyrixon/Events/Event.h>

#include <atomic>
#include <GLFW/glfw3.h>

namespace Zeyrixon
{
    /* This struct will only be used for when you make a window or you're currently modifying a window */
    struct WindowProps
    {
        std::string Title;
        unsigned int Width;
        unsigned int Height;

        WindowProps(const std::string& title = "Zeyrixon Engine",
                    unsigned int width = 1280,
                    unsigned int height = 720)
            : Title(title), Width(width), Height(height)
        {}
    };

    // Interface representing a desktop system based window
    class Z_API Window
    {
    public:
        using EventCallbackFn = std::function<void(Event&)>;

        virtual ~Window() {}

        virtual void PollEvents() = 0;
        virtual void SwapBuffers() = 0;
        virtual void MakeContextCurrent() = 0;
        virtual void ReleaseContext() = 0;
        virtual void OnUpdate() { PollEvents(); SwapBuffers(); }

        virtual unsigned int GetWidth() const = 0;
        virtual unsigned int GetHeight() const = 0;

        // Window attributes
        virtual void SetEventCallback(const EventCallbackFn& callback) = 0;
        virtual void SetVSync(bool enabled) = 0;
        virtual bool IsVSync() const = 0;

        virtual void* GetNativeWindow() const = 0;

        static Window* Create(const WindowProps& props = WindowProps());

        bool DoesHaveFPSLimit()                 { return m_ShouldHaveFPSLimit.load(); }
        void SetShouldhaveFPSLimit(bool value)  { m_ShouldHaveFPSLimit.store(value); }

        int32_t GetFPSLimit()           { return m_FPSLimit.load(); }
        void SetFPSLimit(int64_t value) { m_FPSLimit.store(static_cast<int32_t>(value)); }

    protected:
        double m_LastFrameTime = 0;

    private:
        std::atomic<bool> m_ShouldHaveFPSLimit{ true };
        std::atomic<int32_t> m_FPSLimit{ 120 };

    };
}

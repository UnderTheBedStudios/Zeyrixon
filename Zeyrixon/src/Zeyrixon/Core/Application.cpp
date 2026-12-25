#include <pch.h>
#include <Zeyrixon/Embedded/EmbeddedResources.h>
#include <Zeyrixon/Core/Application.h>
#include <Zeyrixon/Core/Log.h>
#include <Zeyrixon/ImGui/ImGuiLayer.h>
#include <Zeyrixon/Core/Input.h>
#include <Zeyrixon/Scripting/ScriptEngine.h>
#include <Platform/OpenGL/OpenGLRender.h>

#include <string>
#include <chrono>
#include <thread>
#include <functional>
#include <condition_variable>
#include <mutex>
#include <exception>

#include <glad/glad.h>
#include <GLFW/glfw3.h>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

namespace Zeyrixon
{
#define BIND_EVENT_FN(x) std::bind(&x, this, std::placeholders::_1)

    class ApplicationTaskThread
    {
    public:
        ApplicationTaskThread()
            : m_Thread(&ApplicationTaskThread::RunLoop, this)
        {
        }

        ~ApplicationTaskThread()
        {
            {
                std::lock_guard<std::mutex> lock(m_Mutex);
                m_Stopping = true;
            }
            m_Changed.notify_all();
            if (m_Thread.joinable())
                m_Thread.join();
        }

        ApplicationTaskThread(const ApplicationTaskThread&) = delete;
        ApplicationTaskThread& operator=(const ApplicationTaskThread&) = delete;

        void Run(std::function<void()> task)
        {
            std::unique_lock<std::mutex> lock(m_Mutex);
            m_Changed.wait(lock, [this] { return !m_Running; });
            m_Task = std::move(task);
            m_Running = true;
            m_Changed.notify_all();
            m_Changed.wait(lock, [this] { return !m_Running; });

            std::exception_ptr error = m_Error;
            m_Error = nullptr;
            lock.unlock();
            if (error)
                std::rethrow_exception(error);
        }

    private:
        void RunLoop()
        {
            std::unique_lock<std::mutex> lock(m_Mutex);
            for (;;)
            {
                m_Changed.wait(lock, [this] { return m_Stopping || m_Running; });
                if (m_Stopping)
                    return;

                std::function<void()> task = std::move(m_Task);
                lock.unlock();
                try
                {
                    task();
                }
                catch (...)
                {
                    lock.lock();
                    m_Error = std::current_exception();
                    m_Running = false;
                    m_Changed.notify_all();
                    continue;
                }
                lock.lock();
                m_Running = false;
                m_Changed.notify_all();
            }
        }

        std::mutex m_Mutex;
        std::condition_variable m_Changed;
        std::thread m_Thread;
        std::function<void()> m_Task;
        std::exception_ptr m_Error;
        bool m_Running = false;
        bool m_Stopping = false;
    };

    Application* Application::s_Instance = nullptr;

    Application::Application(const ApplicationCommandLineArgs& args)
        : m_CommandLineArgs(args)
    {
        s_Instance = this;

        m_Window = std::shared_ptr<Window>(Window::Create());
        m_Window->SetEventCallback(BIND_EVENT_FN(Application::OnEvent));

        OpenGLRender::Init();

        ScriptEngine::Init();

        m_ImGuiLayer = new ImGuiLayer();
        PushOverlay(m_ImGuiLayer);
    }

    Application::~Application()
    {
        ScriptEngine::Shutdown();
    }

    void Application::PushLayer(Layer* layer)
    {
        m_LayerStack.PushLayer(layer);
        layer->OnAttach();
    }

    void Application::PushOverlay(Layer* overlay)
    {
        m_LayerStack.PushOverlay(overlay);
        overlay->OnAttach();
    }

    void Application::Run()
    {
        // GLFW events stay on the main thread. The two worker threads take turns owning the
        // window's single OpenGL context: render work first, then editor/ImGui work.
        m_Window->ReleaseContext();
        m_RenderThread = std::make_unique<ApplicationTaskThread>();
        m_EditorThread = std::make_unique<ApplicationTaskThread>();

        using Clock = std::chrono::steady_clock;
        auto nextFrame = Clock::now();

        while (m_Running)
        {
            m_Window->PollEvents();

            /* The reason why this works is because the macros of GLFW_JOYSTIC_# go from 0 -> 15
                in numeric order, which allows for me to just make a simple loop that can fill
                a vector up like how you'd expect. */
            for (int i = 0; i < 16; i++)
            {
                m_JoysticksPresent[i] = glfwJoystickPresent(i);

                if (m_JoysticksPresent[i] == 1)
                    glfwGetJoystickAxes(i, &m_AxesCount[i]);
                else
                    m_AxesCount[i] = 0;
            }

            if (!m_Running)
                break;

            std::string pendingTitle;
            bool hasPendingTitle = false;
            {
                std::lock_guard<std::mutex> lock(m_WindowTitleMutex);
                if (m_HasPendingWindowTitle)
                {
                    pendingTitle = std::move(m_PendingWindowTitle);
                    m_HasPendingWindowTitle = false;
                    hasPendingTitle = true;
                }
            }
            if (hasPendingTitle)
                glfwSetWindowTitle(static_cast<GLFWwindow*>(m_Window->GetNativeWindow()), pendingTitle.c_str());

            const int32_t fpsLimit = m_Window->GetFPSLimit();
            if (m_Window->DoesHaveFPSLimit() && fpsLimit > 0)
            {
                const auto frameDuration = std::chrono::duration_cast<Clock::duration>(
                    std::chrono::duration<double>(1.0 / fpsLimit));
                std::this_thread::sleep_until(nextFrame);
                nextFrame += frameDuration;

                // Don't try to catch up with a burst of frames after a slow frame.
                const auto now = Clock::now();
                if (now > nextFrame)
                    nextFrame = now;
            }

            float time = (float)glfwGetTime();
            DeltaTime dt = time - m_LastTime;
            m_LastTime = time;

            m_ImGuiLayer->PlatformBegin();

            m_RenderThread->Run([this, dt]
            {
                m_Window->MakeContextCurrent();
                try
                {
                    if (m_HasPendingResize)
                    {
                        OpenGLRender::OnWindowResize(m_PendingResizeWidth, m_PendingResizeHeight);
                        m_HasPendingResize = false;
                    }

                    OpenGLRender::SetClearColor(glm::vec4(0.19, 0.19, 0.19, 1));
                    OpenGLRender::Clear();
                    m_ImGuiLayer->Begin();
                    for (Layer* layer : m_LayerStack)
                        if (layer->GetThreadRole() == LayerThreadRole::Render)
                            layer->OnUpdate(dt);
                }
                catch (...)
                {
                    m_Window->ReleaseContext();
                    throw;
                }
                m_Window->ReleaseContext();
            });

            m_EditorThread->Run([this, dt]
            {
                m_Window->MakeContextCurrent();
                try
                {
                    for (Layer* layer : m_LayerStack)
                        if (layer->GetThreadRole() == LayerThreadRole::Editor)
                            layer->OnUpdate(dt);

                    for (Layer* layer : m_LayerStack)
                        layer->OnImGuiRender();
                    m_ImGuiLayer->End();
                }
                catch (...)
                {
                    m_Window->ReleaseContext();
                    throw;
                }
                m_Window->ReleaseContext();
            });

            // GLFW platform windows are created, resized and destroyed on the main thread.
            m_ImGuiLayer->UpdatePlatformWindows();

            m_RenderThread->Run([this]
            {
                m_Window->MakeContextCurrent();
                m_ImGuiLayer->RenderPlatformWindows();
                m_Window->SwapBuffers();
                m_Window->ReleaseContext();
            });
        }

        m_EditorThread.reset();
        m_RenderThread.reset();
        m_Window->MakeContextCurrent();
    }

    void Application::OnEvent(Event& e)
    {
        EventDispatcher dispatcher(e);
        dispatcher.Dispatch<WindowCloseEvent>(BIND_EVENT_FN(Application::OnWindowClose));
        dispatcher.Dispatch<WindowResizeEvent>(BIND_EVENT_FN(Application::OnWindowResize));

        for (auto it = m_LayerStack.end(); it != m_LayerStack.begin(); )
        {
            (*--it)->OnEvent(e);
            if (e.Handled)
                break;
        }
    }

    bool Application::OnWindowClose(WindowCloseEvent& e)
    {
        m_Running = false;
        return true;
    }

    bool Application::OnWindowResize(WindowResizeEvent& e)
    {
        m_PendingResizeWidth = e.GetWidth();
        m_PendingResizeHeight = e.GetHeight();
        m_HasPendingResize = true;
        return false;
    }

    void Application::ChangeWindowImage(const char* path)
    {
        GLFWimage images[1];
        std::string full_path = Z_ROOT_PATH;
        full_path += path;

        images[0].pixels = stbi_load(full_path.c_str(), &images[0].width, &images[0].height, 0, 4);

        if (images[0].pixels)
            glfwSetWindowIcon(static_cast<GLFWwindow*>(GetWindow()->GetNativeWindow()), 1, images);
        else
            Z_CORE_CRITICAL("Failed to load image for window Image at: {0}", full_path.c_str());

        stbi_image_free(images[0].pixels);
    }

    void Application::UseDefaultWindowImage()
    {
        GLFWimage images[1];
        stbi_set_flip_vertically_on_load(0);   // the texture loader turns this on globally; icons must not be flipped

        images[0].pixels = stbi_load_from_memory(Embedded::WindowIconPng,
            static_cast<int>(Embedded::WindowIconPngSize), &images[0].width, &images[0].height, 0, 4);

        if (images[0].pixels)
            glfwSetWindowIcon(static_cast<GLFWwindow*>(GetWindow()->GetNativeWindow()), 1, images);
        else
            Z_CORE_CRITICAL("Failed to decode the embedded window icon");

        stbi_image_free(images[0].pixels);
    }

    void Application::ChangeWindowTitle(const char* name)
    {
        std::lock_guard<std::mutex> lock(m_WindowTitleMutex);
        m_PendingWindowTitle = name ? name : "";
        m_HasPendingWindowTitle = true;
    }
}

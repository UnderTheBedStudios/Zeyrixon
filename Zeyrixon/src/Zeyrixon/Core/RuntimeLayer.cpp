#include <pch.h>
#include <Zeyrixon/Core/RuntimeLayer.h>
#include <Zeyrixon/Core/Application.h>
#include <Zeyrixon/Core/Log.h>
#include <Zeyrixon/Scripting/ScriptEngine.h>
#include <Zeyrixon/Renderer/WorldRenderer.h>
#include <Zeyrixon/World/Entity.h>
#include <Zeyrixon/World/Components.h>

#include <glad/glad.h>

namespace Zeyrixon
{
    WorldUpdateThreads::WorldUpdateThreads()
        : m_RuntimeThread(&WorldUpdateThreads::RuntimeLoop, this),
          m_PhysicsThread(&WorldUpdateThreads::PhysicsLoop, this)
    {
    }

    WorldUpdateThreads::~WorldUpdateThreads()
    {
        {
            std::lock_guard<std::mutex> lock(m_Mutex);
            m_Phase = Phase::Stopping;
        }
        m_Changed.notify_all();

        if (m_RuntimeThread.joinable())
            m_RuntimeThread.join();
        if (m_PhysicsThread.joinable())
            m_PhysicsThread.join();
    }

    void WorldUpdateThreads::Update(World& world, DeltaTime dt)
    {
        std::unique_lock<std::mutex> lock(m_Mutex);
        m_Changed.wait(lock, [this] { return m_Phase == Phase::Idle; });

        m_World = &world;
        m_DT = dt;
        m_Phase = Phase::Runtime;
        m_Changed.notify_all();

        m_Changed.wait(lock, [this] { return m_Phase == Phase::Complete; });
        m_World = nullptr;
        m_Phase = Phase::Idle;
        lock.unlock();
        m_Changed.notify_all();
    }

    void WorldUpdateThreads::RuntimeLoop()
    {
        std::unique_lock<std::mutex> lock(m_Mutex);
        for (;;)
        {
            m_Changed.wait(lock, [this]
            {
                return m_Phase == Phase::Runtime || m_Phase == Phase::PostPhysics || m_Phase == Phase::Stopping;
            });
            if (m_Phase == Phase::Stopping)
                return;

            World* world = m_World;
            const DeltaTime dt = m_DT;
            const bool runtimePhase = m_Phase == Phase::Runtime;
            lock.unlock();
            if (runtimePhase)
                world->OnRuntimeUpdate(dt);
            else
                world->OnPostPhysicsUpdate(dt);
            lock.lock();

            m_Phase = runtimePhase ? Phase::Physics : Phase::Complete;
            m_Changed.notify_all();
        }
    }

    void WorldUpdateThreads::PhysicsLoop()
    {
        std::unique_lock<std::mutex> lock(m_Mutex);
        for (;;)
        {
            m_Changed.wait(lock, [this] { return m_Phase == Phase::Physics || m_Phase == Phase::Stopping; });
            if (m_Phase == Phase::Stopping)
                return;

            World* world = m_World;
            const DeltaTime dt = m_DT;
            lock.unlock();
            world->OnPhysicsUpdate(dt);
            lock.lock();

            m_Phase = Phase::PostPhysics;
            m_Changed.notify_all();
        }
    }

    RuntimeLayer::RuntimeLayer(const std::string& projectManifestPath)
        : Layer("RuntimeLayer"), m_ManifestPath(projectManifestPath)
    {
    }

    void RuntimeLayer::OnAttach()
    {
        m_Project = Project::Load(m_ManifestPath);
        if (!m_Project)
        {
            Z_CORE_CRITICAL("RuntimeLayer: could not load project '{0}'", m_ManifestPath);
            return;
        }

        Application::Get().ChangeWindowTitle(m_Project->GetName().c_str());
        ScriptEngine::SetAssetRoot(m_Project->GetAssetDirectory());

        m_World = World::Load(m_Project->GetStartupWorldPath());
        if (!m_World)
        {
            Z_CORE_CRITICAL("RuntimeLayer: could not load the startup world of '{0}'", m_Project->GetName());
            return;
        }

        if (!m_World->OnRuntimeStart())
            Z_CORE_ERROR("RuntimeLayer: the world did not start (script errors?). Drawing it without scripts.");
    }

    void RuntimeLayer::OnDetach()
    {
        if (m_World)
            m_World->OnRuntimeStop();
    }

    void RuntimeLayer::OnUpdate(DeltaTime dt)
    {
        if (!m_World)
            return;

        m_UpdateThreads.Update(*m_World, dt);

        // A script called World::ChangeWorld. Done here, after the update has returned, so no script
        // is on the call stack while the old world (and its scripts) is torn down.
        std::string nextWorldPath;
        if (ScriptEngine::ConsumeWorldChange(nextWorldPath))
        {
            std::shared_ptr<World> next = World::Load(nextWorldPath);
            if (next)
            {
                m_World->OnRuntimeStop();
                m_World = next;
                if (!m_World->OnRuntimeStart())
                    Z_CORE_ERROR("RuntimeLayer: the new world did not start (script errors?). Drawing it without scripts.");
            }
            else
                Z_CORE_ERROR("RuntimeLayer: could not load world '{0}', staying in the current one", nextWorldPath);
        }

        Entity camera = m_World->GetPrimaryCamera();
        if (!camera)
            return;

        const auto& cameraData = camera.GetComponent<CameraComponent>();

        auto window = Application::Get().GetWindow();
        const float aspect = window->GetHeight() > 0 ? (float)window->GetWidth() / (float)window->GetHeight() : 1.f;

        const glm::mat4 view = m_World->GetWorldViewMatrix(camera.Handle());
        const glm::mat4 projection = cameraData.GetProjection(aspect);

        glEnable(GL_CULL_FACE);
        glCullFace(GL_BACK);
        glFrontFace(GL_CCW);

        WorldRenderer::RenderWorld(*m_World, view, projection, m_World->GetWorldPosition(camera.Handle()));
        WorldRenderer::RenderSprites(*m_World, view, projection);
    }
}

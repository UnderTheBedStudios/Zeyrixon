#pragma once

#include <Zeyrixon/Core/DeltaTime.h>

#include <condition_variable>
#include <mutex>
#include <thread>

namespace Zeyrixon
{
    class World;

    /* Runtime and Bullet use the same World registry, so they exchange ownership of it one phase
       at a time. Update() is a frame barrier: it returns only after post-physics work is complete. */
    class WorldUpdateThreads
    {
    public:
        WorldUpdateThreads();
        ~WorldUpdateThreads();

        WorldUpdateThreads(const WorldUpdateThreads&) = delete;
        WorldUpdateThreads& operator=(const WorldUpdateThreads&) = delete;

        void Update(World& world, DeltaTime dt);

    private:
        enum class Phase { Idle, Runtime, Physics, PostPhysics, Complete, Stopping };
        void RuntimeLoop();
        void PhysicsLoop();

        std::mutex m_Mutex;
        std::condition_variable m_Changed;
        std::thread m_RuntimeThread;
        std::thread m_PhysicsThread;
        World* m_World = nullptr;
        DeltaTime m_DT;
        Phase m_Phase = Phase::Idle;
    };
}

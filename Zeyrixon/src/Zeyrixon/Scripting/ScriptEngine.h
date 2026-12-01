#pragma once

#include <Zeyrixon/Core/Core.h>
#include <Zeyrixon/Core/DeltaTime.h>

#include <string>
#include <vector>
#include <cstdint>

/* Forward declared so that including this header does not drag <angelscript.h> into every
   file. A game that wants to register its own functions includes <angelscript.h> itself. */
class asIScriptEngine;

namespace Zeyrixon
{
    class World;
    struct ScriptComponent;

    struct ScriptEditorField
    {
        std::string Name;
        std::string Label;
        std::string Type;
        std::string DefaultValue;
    };

    /* The AngelScript side of the engine. Everything is static because there is exactly one
       scripting engine per process.

       Lifetime:   Init() / Shutdown()           called by Application
       Per play:   OnRuntimeStart / OnRuntimeUpdate / OnRuntimeStop, called by World */
    class Z_API ScriptEngine
    {
    public:
        static void Init();
        static void Shutdown();

        /* The raw AngelScript engine, so a game can register its own native types and
           functions (call this before the world starts). Null before Init(). */
        static asIScriptEngine* GetEngine();

        /* Relative ScriptComponent paths are resolved against this folder. The editor and the
           RuntimeLayer set it to the project's Assets folder when a project is loaded. */
        static void SetAssetRoot(const std::string& directory);
        static const std::string& GetAssetRoot();

        /* Fields marked [Editor] in the script class, with their AngelScript type and default.
           The builder processes metadata without executing the script. */
        static const std::vector<ScriptEditorField>& GetEditorFields(const ScriptComponent& script);

        /* Compiles every script used by an entity in the world, creates one script object per
           ScriptComponent and calls OnCreate on each. Returns false (and runs nothing) if a
           script fails to compile. */
        static bool OnRuntimeStart(World& world);
        static void OnRuntimeUpdate(World& world, DeltaTime dt);
        static void OnCollisionEvents(World& world);
        static void OnRuntimeStop(World& world);

        static bool IsRunning();

        // Behavior task scripts implement `BehaviorStatus Tick(Entity, float)`. Handles
        // are owned by the active runtime module.
        static uint64_t CreateBehaviorTask(const std::string& scriptPath, const std::string& className, uint64_t entityID);
        static int TickBehaviorTask(uint64_t handle, DeltaTime dt);
        static void DestroyBehaviorTask(uint64_t handle);

        /* A script asked to switch worlds (World::ChangeWorld). The swap can't happen inside the script
           call - destroying the old world would tear down the script that is still running - so the
           request is only recorded here. Whoever owns the active world (RuntimeLayer, the editor) calls
           ConsumeWorldChange() after World::OnUpdate returns and does the actual swap.
           `fullPath` is already resolved against the asset root. */
        static void RequestWorldChange(const std::string& fullPath);
        static bool ConsumeWorldChange(std::string& outFullPath);   // true once per request
    };
}

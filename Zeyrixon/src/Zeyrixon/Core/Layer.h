#pragma once

#include <Zeyrixon/Core/Core.h>
#include <Zeyrixon/Events/Event.h>
#include <Zeyrixon/Core/DeltaTime.h>

namespace Zeyrixon
{
    enum class LayerThreadRole
    {
        Render,
        Editor
    };

    class Z_API Layer
    {
    public:
        Layer(const std::string& name = "Layer");
        virtual ~Layer();

        virtual void OnAttach() {}
        virtual void OnDetach() {}
        virtual void OnUpdate(DeltaTime dt) {}
        virtual void OnImGuiRender() {}
        virtual void OnEvent(Event& event) {}
        virtual LayerThreadRole GetThreadRole() const { return LayerThreadRole::Render; }

        inline const std::string& GetName() const { return m_DebugName; }
    protected:
        std::string m_DebugName;
    };
}

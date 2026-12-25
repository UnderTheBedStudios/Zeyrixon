#pragma once

#include <cstdint>

#include <Zeyrixon/Core/Layer.h>

#include <Zeyrixon/Events/ApplicationEvent.h>
#include <Zeyrixon/Events/KeyEvent.h>
#include <Zeyrixon/Events/MouseEvent.h>


namespace Zeyrixon
{
    class ImGuiLayer : public Layer
    {
    public:
        ImGuiLayer();
        ~ImGuiLayer() = default;

        enum Themes
        {
            ImGuiClassic = 0,
            Dark = 1,
            ImGuiDark = 2,
            Light = 3,
            ImGuiLight = 4
        };

        virtual void OnAttach() override;
        virtual void OnDetach() override;
        virtual void OnEvent(Event& e) override;
        LayerThreadRole GetThreadRole() const override { return LayerThreadRole::Editor; }

        void Begin();
        void End();
        void PlatformBegin();
        void UpdatePlatformWindows();
        void RenderPlatformWindows();

        void BlockEvents(bool block) { m_BlockEvents = block; }

        void SetDarkThemeColors();
        //void SetNostalgicDarkThemeColors();

        void SetLightThemeColors();
        //void SetNostalgicLightThemeColors();

        void SetClassicImGuiThemeColors();
        void SetImGuiDarkThemeColors();
        void SetImGuiLightThemeColors();
        void ApplyNostalgiaStyle();

        bool IsNostalgiaEnabled() const { return m_Nostalgia; }
        void SetNostalgiaMode(bool enabled);
        uint32_t GetActiveWidgetID() const;
        Themes GetCurrentTheme() { return m_CurrentTheme; }

    private:
        bool m_BlockEvents = true;
        bool m_Nostalgia = false;

        Themes m_CurrentTheme = Themes::Dark;
    };
}

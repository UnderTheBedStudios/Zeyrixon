#pragma once

#include <ZeyrixonEditor/Core/EditorElements.h>

#include <imgui.h>
#include <imgui_internal.h>
#include <pugixml.hpp>

#include <filesystem>
#include <string>

namespace Editor
{
    class PrefabEditor
    {
    public:
        std::filesystem::path Path;
        std::string Label;
        std::string Status;
        bool Open = true;
        bool RequestFocus = false;

        bool Dirty() const { return m_Dirty; }

        bool Load(const std::filesystem::path& path)
        {
            const pugi::xml_parse_result result = m_Document.load_file(path.string().c_str());
            if (!result)
                return false;

            const pugi::xml_node prefab = m_Document.child("Prefab");
            if (!prefab || !prefab.child("Entity"))
            {
                m_Document.reset();
                return false;
            }

            Path = path;
            Label = path.filename().string() + "##" + path.string();
            m_DockspaceName = "PrefabDockspace##" + path.string();
            m_ViewportWindow = "Prefab Viewport###PrefabViewport" + path.string();
            m_OutlinerWindow = "Prefab Outline###PrefabOutline" + path.string();
            m_PropertiesWindow = "Prefab Properties###PrefabProperties" + path.string();
            m_Dirty = false;
            Status.clear();
            return true;
        }

        bool Save()
        {
            if (!m_Document.save_file(Path.string().c_str()))
            {
                Status = "Save failed";
                return false;
            }

            m_Dirty = false;
            Status = "Saved";
            return true;
        }

        // Call between BeginTabItem and EndTabItem.
        void Draw()
        {
            if (ImGui::NostalgiaButton("Save"))
                Save();

            ImGui::SameLine();
            ImGui::TextDisabled("%s", Status.empty() ? Path.string().c_str() : Status.c_str());

            if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)
                && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false))
                Save();

            ImGui::Separator();

            ImGuiID dockspaceId = ImGui::GetID(m_DockspaceName.c_str());
            if (!ImGui::DockBuilderGetNode(dockspaceId))
                BuildDefaultLayout(dockspaceId);

            ImGui::DockSpace(dockspaceId, ImVec2(0.0f, 0.0f));
            DrawViewportPanel();
            DrawPrefabOutlinerPanel();
            DrawPropertiesPanel();
        }

    private:
        pugi::xml_document m_Document;
        std::string m_DockspaceName;
        std::string m_ViewportWindow;
        std::string m_OutlinerWindow;
        std::string m_PropertiesWindow;
        bool m_Dirty = false;

        void BuildDefaultLayout(ImGuiID dockspaceId)
        {
            ImGui::DockBuilderRemoveNode(dockspaceId);
            ImGui::DockBuilderAddNode(dockspaceId, ImGuiDockNodeFlags_DockSpace);
            ImGui::DockBuilderSetNodeSize(dockspaceId, ImGui::GetContentRegionAvail());

            ImGuiID dockMain = dockspaceId;
            ImGuiID dockLeft = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Left, 0.20f, nullptr, &dockMain);
            ImGuiID dockRight = ImGui::DockBuilderSplitNode(dockMain, ImGuiDir_Right, 0.25f, nullptr, &dockMain);

            ImGui::DockBuilderDockWindow(m_ViewportWindow.c_str(), dockMain);
            ImGui::DockBuilderDockWindow(m_OutlinerWindow.c_str(), dockRight);
            ImGui::DockBuilderDockWindow(m_PropertiesWindow.c_str(), dockLeft);
            ImGui::DockBuilderFinish(dockspaceId);
        }

        void DrawViewportPanel()
        {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::Begin(m_ViewportWindow.c_str());
            // TODO: Render the prefab preview here.
            ImGui::End();
            ImGui::PopStyleVar();
        }

        void DrawPrefabOutlinerPanel()
        {
            ImGui::Begin(m_OutlinerWindow.c_str());
            ImGui::End();
        }

        void DrawPropertiesPanel()
        {
            ImGui::Begin(m_PropertiesWindow.c_str());
            ImGui::End();
        }
    };
}

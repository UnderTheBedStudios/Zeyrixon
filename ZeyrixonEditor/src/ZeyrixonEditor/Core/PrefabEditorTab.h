#pragma once

#include <ZeyrixonEditor/Core/EditorElements.h>
#include <ZeyrixonEditor/Commands/CommandsList.h>
#include <Zeyrixon/World/Entity.h>
#include <Zeyrixon/World/Components.h>
#include <Zeyrixon/World/World.h>
#include <Zeyrixon/World/ComponentRegistry.h>
#include <Zeyrixon/Renderer/WorldRenderer.h>
#include <Zeyrixon/Core/Application.h>
#include <Zeyrixon/ImGui/ImGuiLayer.h>
#include <Platform/OpenGL/OpenGLFramebuffer.h>
#include <ZeyrixonEditor/Core/EditorCamera.h>
#include <Zeyrixon/Events/Event.h>

#include <glad/glad.h>

#include <imgui.h>
#include <imgui_internal.h>
#include <pugixml.hpp>

#include <filesystem>
#include <cstdint>
#include <functional>
#include <string>
#include <memory>
#include <vector>

namespace
{
    bool PrefabDeleteKeyPressed()
    {
        return ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)
            && !ImGui::GetIO().WantTextInput
            && ImGui::IsKeyPressed(ImGuiKey_Delete, false);
    }
}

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

        void OnUpdate(Zeyrixon::DeltaTime dt)
        {
            m_Camera.OnUpdate(dt, m_ViewportHovered);
        }

        void OnMouseScroll(float yOffset)
        {
            if (m_ViewportHovered)
                m_Camera.OnMouseScroll(yOffset);
        }

        void ClearViewportHover() { m_ViewportHovered = false; }
        bool IsViewportHovered() const { return m_ViewportHovered; }

        bool Load(const std::filesystem::path& path)
        {
            pugi::xml_document document;
            const pugi::xml_parse_result result = document.load_file(path.string().c_str());
            if (!result)
                return false;

            const pugi::xml_node prefab = document.child("Prefab");
            if (!prefab || !prefab.child("Entity"))
                return false;

            m_Document.reset(document);

            Path = path;
            Label = path.filename().string() + "##" + path.string();
            m_DockspaceName = "PrefabDockspace##" + path.string();
            m_ViewportWindow = "Prefab Viewport###PrefabViewport" + path.string();
            m_OutlinerWindow = "Prefab Outline###PrefabOutline" + path.string();
            m_PropertiesWindow = "Prefab Properties###PrefabProperties" + path.string();
            m_Dirty = false;
            Status.clear();
            BuildPreviewWorld(prefab.child("Entity"));
            return true;
        }

        bool Save()
        {
            SyncDocumentFromPreview();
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
        std::shared_ptr<Zeyrixon::World> m_PreviewWorld;
        std::shared_ptr<Zeyrixon::OpenGLFramebuffer> m_Framebuffer;
        EditorCamera m_Camera;
        ImVec2 m_ViewportSize{ 0.0f, 0.0f };
        bool m_ViewportHovered = false;
        std::string m_DockspaceName;
        std::string m_ViewportWindow;
        std::string m_OutlinerWindow;
        std::string m_PropertiesWindow;
        bool m_Dirty = false;

        Zeyrixon::Entity m_SelectedEntity;

        void SyncDocumentFromPreview()
        {
            pugi::xml_node prefab = m_Document.child("Prefab");
            if (!prefab || !m_PreviewWorld)
                return;
            prefab.remove_children();
            auto& registry = Zeyrixon::ComponentRegistry::Get();
            std::function<void(Zeyrixon::Entity, pugi::xml_node)> writeEntity;
            writeEntity = [&](Zeyrixon::Entity entity, pugi::xml_node parent)
            {
                pugi::xml_node node = parent.append_child("Entity");
                node.append_attribute("name") = entity.GetComponent<Zeyrixon::TagComponent>().Tag.c_str();
                for (auto& component : registry.GetAll())
                    if (component.Serialize && component.Has(entity))
                        component.Serialize(entity, node.append_child(component.XmlName.c_str()));
                for (Zeyrixon::Entity child : m_PreviewWorld->GetChildren(entity))
                    writeEntity(child, node);
            };
            auto view = m_PreviewWorld->GetRegistry().view<Zeyrixon::IDComponent>();
            for (auto [handle, id] : view.each())
                if (id.ParentID == 0)
                    writeEntity(Zeyrixon::Entity{ handle, m_PreviewWorld.get() }, prefab);
        }

        void BuildPreviewWorld(pugi::xml_node root)
        {
            m_PreviewWorld = Zeyrixon::World::New("Prefab Preview");
            auto& registry = Zeyrixon::ComponentRegistry::Get();
            std::function<Zeyrixon::Entity(pugi::xml_node, Zeyrixon::Entity)> addEntity;
            addEntity = [&](pugi::xml_node node, Zeyrixon::Entity parent)
            {
                Zeyrixon::Entity entity = m_PreviewWorld->CreateEntity(node.attribute("name").as_string("Entity"));
                for (auto& component : registry.GetAll())
                {
                    if (!component.Deserialize || component.Name == "ID")
                        continue;
                    pugi::xml_node componentNode = node.child(component.XmlName.c_str());
                    if (!component.Core && !componentNode)
                        continue;
                    if (!component.Has(entity))
                        component.Add(entity);
                    component.Deserialize(entity, componentNode);
                }
                if (parent)
                    m_PreviewWorld->SetParent(entity, parent, false);
                for (pugi::xml_node child = node.child("Entity"); child; child = child.next_sibling("Entity"))
                    addEntity(child, entity);
                return entity;
            };
            addEntity(root, {});
        }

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
            const ImVec2 size = ImGui::GetContentRegionAvail();
            if (size.x > 1.0f && size.y > 1.0f)
            {
                if (!m_Framebuffer)
                {
                    Zeyrixon::FramebufferSpecification spec;
                    spec.Width = static_cast<uint32_t>(size.x);
                    spec.Height = static_cast<uint32_t>(size.y);
                    m_Framebuffer = std::make_shared<Zeyrixon::OpenGLFramebuffer>(spec);
                }
                else if (size.x != m_ViewportSize.x || size.y != m_ViewportSize.y)
                    m_Framebuffer->Resize(static_cast<uint32_t>(size.x), static_cast<uint32_t>(size.y));
                m_ViewportSize = size;
                m_Camera.SetViewportSize(size.x, size.y);

                m_Framebuffer->Bind();
                glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
                glEnable(GL_CULL_FACE);
                glCullFace(GL_BACK);
                glFrontFace(GL_CCW);
                const glm::mat4 view = m_Camera.GetView();
                const glm::mat4 projection = m_Camera.GetProjection();
                if (m_PreviewWorld)
                {
                    Zeyrixon::WorldRenderer::RenderWorld(*m_PreviewWorld, view, projection, m_Camera.GetPosition());
                    Zeyrixon::WorldRenderer::RenderSprites(*m_PreviewWorld, view, projection);
                }
                glDisable(GL_CULL_FACE);
                Zeyrixon::WorldRenderer::RenderGrid(view, projection, m_Camera.GetPosition(), m_Camera.Is2D());
                m_Framebuffer->Unbind();
                ImGui::Image((void*)(intptr_t)m_Framebuffer->GetColorAttachmentRenderID(), size, ImVec2(0, 1), ImVec2(1, 0));
            }
            m_ViewportHovered = ImGui::IsWindowHovered();
            Zeyrixon::Application::Get().GetImGuiLayer()->BlockEvents(!m_ViewportHovered);
            ImGui::End();
            ImGui::PopStyleVar();
        }

        void DrawPrefabOutlinerPanel()
        {
            ImGui::Begin(m_OutlinerWindow.c_str());
            if (!m_PreviewWorld)
            {
                ImGui::TextDisabled("Prefab has no entities.");
                ImGui::End();
                return;
            }
            // Deleting while the view loop is running can invalidate it, so the
            // actual deletion happens after the loop, using this.
            Zeyrixon::Entity entityToDelete;

            // Changing the hierarchy while the tree is being drawn would pull entities out from under the loop,
            // so drags and "create child" are noted here and carried out after it.
            struct PendingReparent { bool Valid = false; uint64_t Child = 0; uint64_t Parent = 0; } pendingReparent;
            Zeyrixon::Entity createChildOf;

            auto acceptEntityDrop = [&](uint64_t newParentID)
            {
                if (const ImGuiPayload* payload = ImGui::AcceptDragDropPayload("ZEYRIXON_ENTITY"))
                    pendingReparent = { true, *static_cast<const uint64_t*>(payload->Data), newParentID };
            };

            const bool worldOpen = ImGui::TreeNodeEx("Prefab", ImGuiTreeNodeFlags_DefaultOpen);

            // Dropping an entity on the prefab row makes it a root entity.
            if (ImGui::BeginDragDropTarget())
            {
                acceptEntityDrop(0);
                ImGui::EndDragDropTarget();
            }

            // One row per entity, with its children nested underneath.
            std::function<void(Zeyrixon::Entity)> drawNode = [&](Zeyrixon::Entity entity)
            {
                const auto& idComponent = entity.GetComponent<Zeyrixon::IDComponent>();
                const std::string& tag = entity.GetComponent<Zeyrixon::TagComponent>().Tag;
                const uint64_t entityID = idComponent.ID;
                const bool hasChildren = !idComponent.ChildIDs.empty();

                ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_SpanAvailWidth;
                if (!hasChildren)
                    flags |= ImGuiTreeNodeFlags_Leaf;
                if (m_SelectedEntity == entity)
                    flags |= ImGuiTreeNodeFlags_Selected;

                ImGui::PushID(static_cast<int>(static_cast<uint32_t>(entity.Handle())));
                const bool open = ImGui::TreeNodeEx(tag.c_str(), flags);

                if (ImGui::IsItemClicked(ImGuiMouseButton_Left) && !ImGui::IsItemToggledOpen())
                    m_SelectedEntity = entity;

                // Drag a row onto another row to make it that entity's child.
                if (ImGui::BeginDragDropSource())
                {
                    ImGui::SetDragDropPayload("ZEYRIXON_ENTITY", &entityID, sizeof(entityID));
                    ImGui::TextUnformatted(tag.c_str());
                    ImGui::EndDragDropSource();
                }
                if (ImGui::BeginDragDropTarget())
                {
                    acceptEntityDrop(entityID);
                    ImGui::EndDragDropTarget();
                }

                if (ImGui::BeginPopupContextItem())
                {
                    m_SelectedEntity = entity;
                    if (ImGui::MenuItem("Create Child Entity"))
                        createChildOf = entity;
                    if (idComponent.ParentID != 0 && ImGui::MenuItem("Unparent"))
                        pendingReparent = { true, entityID, 0 };
                    if (ImGui::MenuItem("Delete Entity"))
                        entityToDelete = entity;
                    ImGui::EndPopup();
                }

                if (open)
                {
                    // Copy first: drawing a child can't change this list, but a copy costs nothing and can't dangle.
                    const std::vector<uint64_t> childIDs = idComponent.ChildIDs;
                    for (uint64_t childID : childIDs)
                    {
                        Zeyrixon::Entity child = m_PreviewWorld->FindEntityByID(childID);
                        if (child)
                            drawNode(child);
                    }
                    ImGui::TreePop();
                }

                ImGui::PopID();
            };

            if (worldOpen)
            {
                auto view = m_PreviewWorld->GetRegistry().view<Zeyrixon::TagComponent, Zeyrixon::IDComponent>();
                for (auto [handle, tag, idComponent] : view.each())
                    if (idComponent.ParentID == 0)
                        drawNode(Zeyrixon::Entity{ handle, m_PreviewWorld.get() });
                ImGui::TreePop();
            }

        if (PrefabDeleteKeyPressed() && m_SelectedEntity)
            entityToDelete = m_SelectedEntity;

        if (ImGui::BeginPopupContextWindow(nullptr, ImGuiPopupFlags_MouseButtonRight | ImGuiPopupFlags_NoOpenOverItems))
        {
            if (ImGui::MenuItem("Create Entity"))
            {
                m_SelectedEntity = m_PreviewWorld->CreateEntity("Entity");
                m_Dirty = true;
            }

            if (ImGui::MenuItem("Create Sprite"))
            {
                Zeyrixon::Entity sprite = m_PreviewWorld->CreateEntity("Sprite");
                sprite.AddComponent<Zeyrixon::SpriteComponent>();
                m_SelectedEntity = sprite;
                m_Dirty = true;
            }

            if (ImGui::BeginMenu("Create Light"))
            {
                // Each light type gets sensible starting values: a sun is ~3, a bulb ~10, a torch ~30
                // (point and spot lights fade with distance, so they need more to look comparable).
                if (ImGui::MenuItem("Directional Light"))
                {
                    Zeyrixon::Entity entity = m_PreviewWorld->CreateEntity("Directional Light");
                    auto& light = entity.AddComponent<Zeyrixon::LightComponent>();
                    light.Type = Zeyrixon::LightType::Directional;
                    light.Intensity = 3.0f;
                    // Pitched down 50 degrees and turned 30, so it shines down and forward.
                    entity.GetComponent<Zeyrixon::TransformComponent>().Rotation = glm::radians(glm::vec3(-50.0f, 30.0f, 0.0f));
                    m_SelectedEntity = entity;
                    m_Dirty = true;
                }

                if (ImGui::MenuItem("Point Light"))
                {
                    Zeyrixon::Entity entity = m_PreviewWorld->CreateEntity("Point Light");
                    auto& light = entity.AddComponent<Zeyrixon::LightComponent>();
                    light.Type = Zeyrixon::LightType::Point;
                    light.Intensity = 10.0f;
                    entity.GetComponent<Zeyrixon::TransformComponent>().Position = glm::vec3(0.0f, 3.0f, 0.0f);
                    m_SelectedEntity = entity;
                    m_Dirty = true;
                }

                if (ImGui::MenuItem("Spot Light"))
                {
                    Zeyrixon::Entity entity = m_PreviewWorld->CreateEntity("Spot Light");
                    auto& light = entity.AddComponent<Zeyrixon::LightComponent>();
                    light.Type = Zeyrixon::LightType::Spot;
                    light.Intensity = 30.0f;
                    auto& transform = entity.GetComponent<Zeyrixon::TransformComponent>();
                    transform.Position = glm::vec3(0.0f, 4.0f, 0.0f);
                    transform.Rotation = glm::radians(glm::vec3(-90.0f, 0.0f, 0.0f));   // straight down
                    m_SelectedEntity = entity;
                    m_Dirty = true;
                }

                ImGui::EndMenu();
            }

            ImGui::EndPopup();
        }

            if (createChildOf)
            {
                Zeyrixon::Entity child = m_PreviewWorld->CreateEntity("Entity");
                m_PreviewWorld->SetParent(child, createChildOf, false);   // a fresh entity has an identity transform, so nothing to keep
                m_SelectedEntity = child;
                m_Dirty = true;
            }

            if (pendingReparent.Valid)
            {
                Zeyrixon::Entity child = m_PreviewWorld->FindEntityByID(pendingReparent.Child);
                Zeyrixon::Entity parent = m_PreviewWorld->FindEntityByID(pendingReparent.Parent);
                if (child && (!parent || (parent != child && !m_PreviewWorld->IsDescendantOf(parent, child))))
                    m_Dirty = m_PreviewWorld->SetParent(child, parent, true) || m_Dirty;
            }
            if (entityToDelete)
            {
                m_PreviewWorld->DestroyEntity(entityToDelete);
                m_SelectedEntity = {};
                m_Dirty = true;
            }

            ImGui::End();
        }

        void DrawPropertiesPanel()
        {
            ImGui::Begin(m_PropertiesWindow.c_str());

            if (!m_SelectedEntity)
            {
                ImGui::TextDisabled("Nothing selected.");

                ImGui::End();
                return;
            }

            auto& components = Zeyrixon::ComponentRegistry::Get().GetAll();

            for (auto& info : components)
            {
                if (!info.DrawInspector || !info.Has(m_SelectedEntity))
                    continue;

                ImGui::PushID(info.Name.c_str());

                bool open = ImGui::NostalgiaCollapsingHeader(info.Name.c_str(), ImGuiTreeNodeFlags_DefaultOpen);

                bool removeRequested = false;
                if (!info.Core && ImGui::BeginPopupContextItem())
                {
                    if (ImGui::MenuItem("Remove Component"))
                        removeRequested = true;
                    ImGui::EndPopup();
                }

                if (open)
                {
                    const bool track = static_cast<bool>(info.Serialize);
                    const std::string before = track ? SnapshotComponent(info, m_SelectedEntity) : std::string();

                    info.DrawInspector(m_SelectedEntity);

                    if (track)
                    {
                        std::string after = SnapshotComponent(info, m_SelectedEntity);
                        if (after != before)
                        {
                            m_Dirty = true;
                        }
                    }
                }

                if (removeRequested)
                {
                    info.Remove(m_SelectedEntity);
                    m_Dirty = true;
                }
                ImGui::PopID();
            }

            ImGui::Separator();

            if (ImGui::NostalgiaButton("Add Component"))
                ImGui::OpenPopup("AddComponentPopup");

            if (ImGui::BeginPopup("AddComponentPopup"))
            {
                for (auto& info : components)
                {
                    if (info.Core || info.Has(m_SelectedEntity))
                        continue;

                    if (ImGui::MenuItem(info.Name.c_str()))
                    {
                        info.Add(m_SelectedEntity);
                        m_Dirty = true;
                    }
                }
                ImGui::EndPopup();
            }

            ImGui::End();
        }
    };
}

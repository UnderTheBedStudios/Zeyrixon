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
#include <Platform/OpenGL/OpenGLTexture.h>
#include <Zeyrixon/Renderer/DebugRenderer.h>
#include <Zeyrixon/Renderer/Picking.h>
#include <Zeyrixon/Physics/Collider.h>
#include <Zeyrixon/Embedded/EmbeddedResources.h>
#include <ZeyrixonEditor/Core/EditorCamera.h>
#include <Zeyrixon/Events/Event.h>

#include <glad/glad.h>

#include <glm/gtc/type_ptr.hpp>

#include <imgui.h>
#include <imgui_internal.h>
#include <ImGuizmo.h>
#include <pugixml.hpp>

#include <filesystem>
#include <cstdint>
#include <functional>
#include <string>
#include <memory>

namespace
{
    /* "Edit Collider in Viewport" in the Collider inspector. It lives here, not in EditorLayer, because the
       inspector lambdas are free functions with no access to the layer. Only one entity is selected at a
       time, so one flag is enough. While it is on, the move/rotate/scale gizmo is hidden (both want the
       mouse) and the collider's resize handles are shown instead. */
    bool g_PrefabEditCollider = false;
    int g_PrefabEditColliderSlot = 0;   // which of the collider's slots the handles resize

    bool PrefabDeleteKeyPressed()
    {
        return ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)
            && !ImGui::GetIO().WantTextInput
            && ImGui::IsKeyPressed(ImGuiKey_Delete, false);
    }

    bool PrefabEditingColliderSlot(Zeyrixon::Entity entity)
    {
        return g_PrefabEditCollider && entity && entity.HasComponent<Zeyrixon::ColliderComponent>()
            && g_PrefabEditColliderSlot >= 0
            && g_PrefabEditColliderSlot < static_cast<int>(entity.GetComponent<Zeyrixon::ColliderComponent>().Slots.size());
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

        // I just Ctrl+C & Ctrl+V'd my EditorLayer OnUpdate function.
        void OnUpdate(Zeyrixon::DeltaTime dt)
        {
            /* In Game View the editor camera can't start a new drag, but it still finished one
            that's in progress, so the cursor always gets released. */
            m_Camera.OnUpdate(dt, m_ViewportHovered);
            // OnUpdate runs before Draw creates the viewport framebuffer on the first frame.
            // The viewport also leaves it unset when it has no drawable area yet.
            if (!m_Framebuffer)
                return;

            m_Framebuffer->Bind();

            glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);

            glEnable(GL_CULL_FACE);
            glCullFace(GL_BACK);
            glFrontFace(GL_CCW);

            const glm::mat4 view = m_Camera.GetView();
            const glm::mat4 projection = m_Camera.GetProjection();

            if (m_PreviewWorld)
            {
                Zeyrixon::WorldRenderer::RenderWorld(
                    *m_PreviewWorld, view, projection, m_Camera.GetPosition()
                );
            }

            glDisable(GL_CULL_FACE);
            // The grid goes last: it's blended over the scene and needs the scene's depth.
            if (m_ShowGrid) Zeyrixon::WorldRenderer::RenderGrid(view, projection, m_Camera.GetPosition(), m_Camera.Is2D());

            if (m_PreviewWorld)
                Zeyrixon::WorldRenderer::RenderSprites(*m_PreviewWorld, view, projection);

            // Physics wireframes, last so they sit on top. Colour tells the body type at a glance:
            // blue = static (no RigidBody, or Static), green = dynamic, yellow = kinematic. The selected
            // entity's collider is brighter.
            if (m_ShowColliders && m_PreviewWorld)
            {
                auto& registry = m_PreviewWorld->GetRegistry();
                for (auto [handle, localTransform, collider] : registry.view<Zeyrixon::TransformComponent, Zeyrixon::ColliderComponent>().each())
                {
                    const Zeyrixon::TransformComponent transform = m_PreviewWorld->GetWorldTransform(handle);   // parents included
                    glm::vec4 color(0.3f, 0.6f, 1.0f, 0.8f);
                    if (registry.all_of<Zeyrixon::RigidBodyComponent>(handle))
                    {
                        switch (registry.get<Zeyrixon::RigidBodyComponent>(handle).Type)
                        {
                            case Zeyrixon::BodyType::Dynamic:   color = glm::vec4(0.2f, 0.9f, 0.3f, 0.8f); break;
                            case Zeyrixon::BodyType::Kinematic: color = glm::vec4(1.0f, 0.85f, 0.2f, 0.8f); break;
                            default: break;
                        }
                    }

                    const bool selected = m_SelectedEntity && handle == m_SelectedEntity.Handle();

                    for (int i = 0; i < static_cast<int>(collider.Slots.size()); ++i)
                    {
                        glm::vec4 slotColor = color;
                        if (selected)
                        {
                            // The slot whose handles are showing is brighter still, so you can tell which is which.
                            const float brighten = (g_PrefabEditCollider && g_PrefabEditColliderSlot == i) ? 0.8f : 0.45f;
                            slotColor = glm::vec4(glm::mix(glm::vec3(color), glm::vec3(1.0f), brighten), 1.0f);
                        }

                        Zeyrixon::Physics::DrawColliderWireframe(collider.Slots[i], transform, slotColor);
                    }
                }

                Zeyrixon::DebugRenderer::Flush(view, projection);
            }

            m_Framebuffer->Unbind();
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

            namespace E = Zeyrixon::Embedded;
            m_DirectionalLightIcon = std::make_shared<Zeyrixon::OpenGLTexture2D>(E::DirectionalLightPng, E::DirectionalLightPngSize);
            m_PointLightIcon       = std::make_shared<Zeyrixon::OpenGLTexture2D>(E::PointLightPng, E::PointLightPngSize);
            m_SpotLightIcon        = std::make_shared<Zeyrixon::OpenGLTexture2D>(E::SpotLightPng, E::SpotLightPngSize);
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

        int m_GizmoOperation = 0;
        bool m_ShowColliders = false;
        bool m_ShowGizmos = false;
        bool m_ShowGrid = true;
        int m_HoveredColliderHandle = -1;
        int m_ActiveColliderHandle = -1;
        Zeyrixon::Entity m_HoveredLightGizmo;

        // A gizmo drag in progress.
        bool m_GizmoWasUsing = false;
        uint64_t m_GizmoEntityID = 0;
        std::string m_GizmoBefore;
        float m_ColliderGrabOffset = 0.0f;

        std::shared_ptr<Zeyrixon::OpenGLTexture2D> m_DirectionalLightIcon;
        std::shared_ptr<Zeyrixon::OpenGLTexture2D> m_PointLightIcon;
        std::shared_ptr<Zeyrixon::OpenGLTexture2D> m_SpotLightIcon;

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

        void DrawGizmo()
        {
            if (!m_ShowGizmos)
                return;

            const glm::mat4 view = m_Camera.GetView();
            const glm::mat4 projection = m_Camera.GetProjection();

            const ImVec2 viewportPos = ImGui::GetCursorScreenPos();

            ImGuizmo::SetOrthographic(m_Camera.IsOrthographic());
            ImGuizmo::SetDrawlist();
            ImGuizmo::SetRect(viewportPos.x, viewportPos.y, m_ViewportSize.x, m_ViewportSize.y);

            // While the collider's own resize handles are showing, the transform gizmo would fight them for the mouse.
            const bool editingCollider = PrefabEditingColliderSlot(m_SelectedEntity);

            if (!m_SelectedEntity || m_GizmoOperation == 0 || editingCollider
                || !m_SelectedEntity.HasComponent<Zeyrixon::TransformComponent>())
                return;

            auto& transform = m_SelectedEntity.GetComponent<Zeyrixon::TransformComponent>();

            /* The gizmo works in WORLD space. For a root entity that is just its own transform, built exactly as
            before. For a child the gizmo sits on its world matrix, and a drag is turned back into a local
            transform (local = inverse(parent world) * new world) before it is written. */
            const bool hasParent = m_SelectedEntity.GetComponent<Zeyrixon::IDComponent>().ParentID != 0;
            const glm::mat4 parentWorld = hasParent ? m_PreviewWorld->GetParentWorldMatrix(m_SelectedEntity.Handle()) : glm::mat4(1.0f);

            glm::vec3 rotationDegrees = glm::degrees(transform.Rotation);

            float matrix[16];
            if (hasParent)
            {
                const glm::mat4 world = m_PreviewWorld->GetWorldMatrix(m_SelectedEntity.Handle());
                std::memcpy(matrix, glm::value_ptr(world), sizeof(matrix));
            }
            else
            {
                ImGuizmo::RecomposeMatrixFromComponents(
                    glm::value_ptr(transform.Position), glm::value_ptr(rotationDegrees),
                    glm::value_ptr(transform.Scale), matrix
                );
            }

            ImGuizmo::Manipulate(
                glm::value_ptr(view), glm::value_ptr(projection),
                static_cast<ImGuizmo::OPERATION>(m_GizmoOperation), ImGuizmo::WORLD, matrix
            );

            const bool gizmoUsing = ImGuizmo::IsUsing();
            auto* transformInfo = Zeyrixon::ComponentRegistry::Get().Find("Transform");

            // The original write-back, unchanged.
            if (gizmoUsing && hasParent)
            {
                glm::mat4 newWorld;
                std::memcpy(glm::value_ptr(newWorld), matrix, sizeof(matrix));
                if (std::abs(glm::determinant(parentWorld)) > 1e-12f)
                    transform.SetFromMatrix(glm::inverse(parentWorld) * newWorld);
            }
            else if (gizmoUsing)
            {
                glm::vec3 position, rotation, scale;
                ImGuizmo::DecomposeMatrixToComponents(
                    matrix, glm::value_ptr(position), glm::value_ptr(rotation), glm::value_ptr(scale)
                );

                transform.Position = position;
                transform.Rotation = glm::radians(rotation);
                transform.Scale = scale;
            }
        }

        void DrawColliderGizmo()
        {
            if (!m_ShowGizmos) return;

            m_HoveredColliderHandle = -1;

            const bool canEdit = m_PreviewWorld && PrefabEditingColliderSlot(m_SelectedEntity)
                && m_SelectedEntity.HasComponent<Zeyrixon::TransformComponent>();
            if (!canEdit)
            {
                m_ActiveColliderHandle = -1;
                return;
            }

            const ImVec2 viewportPos = ImGui::GetCursorScreenPos();
                
            // The collider handles work in world space, so for a child use its world transform (a root's is its own).
            const Zeyrixon::TransformComponent transform = m_PreviewWorld->GetWorldTransform(m_SelectedEntity.Handle());

            // From here on `collider` is the ONE slot the handles resize (the rest of this function only ever
            // deals with a single shape).
            auto& collider = m_SelectedEntity.GetComponent<Zeyrixon::ColliderComponent>().Slots[g_PrefabEditColliderSlot];

            // The shape exactly as the physics engine sees it, and its local axes as they point in the world.
            const Zeyrixon::Physics::ColliderShapeWorld shape = Zeyrixon::Physics::ComputeWorldShape(collider, transform);
            const glm::mat3 axes = glm::mat3_cast(shape.Rotation);   // column i = local axis i in world space

            /* One handle on each side of each axis. A box and a sphere get all six; a capsule's X and Z handles
            set the radius and its Y handles set the height. `Distance` is how far the handle sits from the
            centre, in world units. */
            struct Handle { int Id; int Axis; float Sign; float Distance; };
            Handle handles[6];
            int handleCount = 0;
            auto addPair = [&](int axis, float distance)
            {
                handles[handleCount++] = { axis * 2,     axis,  1.0f, distance };
                handles[handleCount++] = { axis * 2 + 1, axis, -1.0f, distance };
            };

            switch (collider.Shape)
            {
                case Zeyrixon::ColliderShape::Box:
                    addPair(0, shape.HalfExtents.x);
                    addPair(1, shape.HalfExtents.y);
                    addPair(2, shape.HalfExtents.z);
                    break;
                case Zeyrixon::ColliderShape::Sphere:
                    addPair(0, shape.Radius);
                    addPair(1, shape.Radius);
                    addPair(2, shape.Radius);
                    break;
                case Zeyrixon::ColliderShape::Capsule:
                    addPair(0, shape.Radius);
                    addPair(1, shape.HalfHeight);
                    addPair(2, shape.Radius);
                    break;
            }

            const glm::mat4 viewProjection = m_Camera.GetProjection() * m_Camera.GetView();

            // World position -> pixel position on screen. False when the point is behind the camera.
            auto project = [&](const glm::vec3& world, ImVec2& screen) -> bool
            {
                const glm::vec4 clip = viewProjection * glm::vec4(world, 1.0f);
                if (clip.w <= 0.0001f)
                    return false;

                const glm::vec3 ndc = glm::vec3(clip) / clip.w;
                screen = ImVec2(viewportPos.x + (ndc.x * 0.5f + 0.5f) * m_ViewportSize.x,
                                viewportPos.y + (1.0f - (ndc.y * 0.5f + 0.5f)) * m_ViewportSize.y);
                return true;
            };

            const ImVec2 mouse = ImGui::GetMousePos();
            glm::vec3 rayOrigin, rayDirection;
            m_Camera.ScreenPointToRay(glm::vec2(mouse.x - viewportPos.x, mouse.y - viewportPos.y),
                                            glm::vec2(m_ViewportSize.x, m_ViewportSize.y), rayOrigin, rayDirection);

            /* Where along a handle's axis (measured from the collider's centre) is the mouse pointing?
            A mouse ray and an axis are two lines in 3D that almost never touch, so we take the point on the
            axis that is CLOSEST to the ray. With the axis written P + s*A and the ray O + t*D (A and D unit
            length), minimising the distance between them gives
                s = (b*f - c) / (1 - b*b)     where  b = A.D,  c = A.(P-O),  f = D.(P-O)
            When the ray is parallel to the axis (1 - b*b ~ 0) there is no single closest point, so we report
            failure and the handle simply doesn't move that frame. */
            auto distanceAlongAxis = [&](const glm::vec3& axis, float& out) -> bool
            {
                const glm::vec3 toCenter = shape.Center - rayOrigin;
                const float b = glm::dot(axis, rayDirection);
                const float c = glm::dot(axis, toCenter);
                const float f = glm::dot(rayDirection, toCenter);
                const float denominator = 1.0f - b * b;
                if (denominator < 1e-4f)
                    return false;

                out = (b * f - c) / denominator;
                return true;
            };

            constexpr float pickRadius = 10.0f;   // pixels around a handle in which the mouse counts as on it
            const bool altHeld = Zeyrixon::Input::IsKeyPressed(Z_KEY_LEFT_ALT);   // Alt + drag orbits the camera

            if (m_ActiveColliderHandle < 0)
            {
                // Not dragging: find the handle nearest the mouse, if it is close enough.
                if (m_ViewportHovered && !altHeld)
                {
                    float closest = pickRadius;
                    for (int i = 0; i < handleCount; ++i)
                    {
                        ImVec2 screen;
                        if (!project(shape.Center + axes[handles[i].Axis] * handles[i].Sign * handles[i].Distance, screen))
                            continue;

                        const float dx = mouse.x - screen.x;
                        const float dy = mouse.y - screen.y;
                        const float distance = std::sqrt(dx * dx + dy * dy);
                        if (distance < closest)
                        {
                            closest = distance;
                            m_HoveredColliderHandle = handles[i].Id;
                        }
                    }
                }

                if (m_HoveredColliderHandle >= 0 && ImGui::IsMouseClicked(ImGuiMouseButton_Left))
                {
                    m_ActiveColliderHandle = m_HoveredColliderHandle;

                    // Remember where on the handle we grabbed it; otherwise it would snap its centre to the cursor.
                    m_ColliderGrabOffset = 0.0f;
                    for (int i = 0; i < handleCount; ++i)
                    {
                        float grabbed;
                        if (handles[i].Id == m_ActiveColliderHandle
                            && distanceAlongAxis(axes[handles[i].Axis] * handles[i].Sign, grabbed))
                            m_ColliderGrabOffset = grabbed - handles[i].Distance;
                    }
                }
            }
            else if (ImGui::IsMouseDown(ImGuiMouseButton_Left))
            {
                // Dragging: turn "the mouse is this far along the axis" back into the collider's own units.
                for (int i = 0; i < handleCount; ++i)
                {
                    const Handle& handle = handles[i];
                    float along;
                    if (handle.Id != m_ActiveColliderHandle
                        || !distanceAlongAxis(axes[handle.Axis] * handle.Sign, along))
                        continue;

                    const float wanted = std::max(along - m_ColliderGrabOffset, 0.01f);   // world units from the centre

                    // The same clamp ComputeWorldShape uses; dividing by it undoes the entity's Scale.
                    const glm::vec3 scale = glm::max(glm::abs(transform.Scale), glm::vec3(0.001f));

                    switch (collider.Shape)
                    {
                        case Zeyrixon::ColliderShape::Box:
                            collider.HalfExtents[handle.Axis] = wanted / scale[handle.Axis];
                            break;

                        case Zeyrixon::ColliderShape::Sphere:
                            collider.Radius = wanted / std::max({ scale.x, scale.y, scale.z });
                            break;

                        case Zeyrixon::ColliderShape::Capsule:
                            if (handle.Axis == 1)
                                collider.Height = std::max(2.0f * wanted / scale.y, 2.0f * collider.Radius);
                            else
                            {
                                collider.Radius = wanted / std::max(scale.x, scale.z);
                                collider.Height = std::max(collider.Height, 2.0f * collider.Radius);   // keep the caps from overlapping
                            }
                            break;
                    }
                }
            }
            else
            {
                m_ActiveColliderHandle = -1;   // mouse released
            }

            // Draw the handles last, so they show the size the drag just produced.
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            for (int i = 0; i < handleCount; ++i)
            {
                const Handle& handle = handles[i];

                // Recompute from the (possibly just changed) collider, not from the values gathered above.
                const Zeyrixon::Physics::ColliderShapeWorld current = Zeyrixon::Physics::ComputeWorldShape(collider, transform);
                float distance = 0.0f;
                switch (collider.Shape)
                {
                    case Zeyrixon::ColliderShape::Box:     distance = current.HalfExtents[handle.Axis]; break;
                    case Zeyrixon::ColliderShape::Sphere:  distance = current.Radius; break;
                    case Zeyrixon::ColliderShape::Capsule: distance = handle.Axis == 1 ? current.HalfHeight : current.Radius; break;
                }

                ImVec2 screen;
                if (!project(current.Center + glm::mat3_cast(current.Rotation)[handle.Axis] * handle.Sign * distance, screen))
                    continue;

                const bool hot = handle.Id == m_ActiveColliderHandle || handle.Id == m_HoveredColliderHandle;
                const float radius = hot ? 7.0f : 5.0f;
                drawList->AddCircleFilled(screen, radius, hot ? IM_COL32(255, 200, 60, 255) : IM_COL32(255, 255, 255, 235));
                drawList->AddCircle(screen, radius, IM_COL32(20, 20, 20, 255), 0, 1.5f);
            }

            if (m_ActiveColliderHandle >= 0)
            {
                // A readout next to the cursor while dragging, in the collider's own units.
                char text[96];
                switch (collider.Shape)
                {
                    case Zeyrixon::ColliderShape::Box:
                        std::snprintf(text, sizeof(text), "Half extents %.2f  %.2f  %.2f",
                                    collider.HalfExtents.x, collider.HalfExtents.y, collider.HalfExtents.z);
                        break;
                    case Zeyrixon::ColliderShape::Sphere:
                        std::snprintf(text, sizeof(text), "Radius %.2f", collider.Radius);
                        break;
                    default:
                        std::snprintf(text, sizeof(text), "Radius %.2f  Height %.2f", collider.Radius, collider.Height);
                        break;
                }
                drawList->AddText(ImVec2(mouse.x + 14.0f, mouse.y + 10.0f), IM_COL32(255, 255, 255, 255), text);
            }
        }

        void DrawLightGizmos()
        {
            if (!m_ShowGizmos) return;

            m_HoveredLightGizmo = Zeyrixon::Entity{};

            // Lights don't affect sprites, so there is nothing to show in the 2D view or the game view.
            if (m_Camera.Is2D() || !m_PreviewWorld)
                return;

            const glm::mat4 viewProjection = m_Camera.GetProjection() * m_Camera.GetView();
            const ImVec2 viewportPos = ImGui::GetCursorScreenPos();

            // World position -> pixel position on screen. False when the point is behind the camera.
            auto project = [&](const glm::vec3& world, ImVec2& screen) -> bool
            {
                const glm::vec4 clip = viewProjection * glm::vec4(world, 1.0f);
                if (clip.w <= 0.0001f)
                    return false;

                const glm::vec3 ndc = glm::vec3(clip) / clip.w;
                if (ndc.z < -1.0f || ndc.z > 1.0f)
                    return false;

                screen = ImVec2(viewportPos.x + (ndc.x * 0.5f + 0.5f) * m_ViewportSize.x,
                                viewportPos.y + (1.0f - (ndc.y * 0.5f + 0.5f)) * m_ViewportSize.y);
                return true;
            };

            // A line between two world points; skipped if either end can't be projected.
            ImDrawList* drawList = ImGui::GetWindowDrawList();
            auto line = [&](const glm::vec3& a, const glm::vec3& b, ImU32 color, float thickness)
            {
                ImVec2 sa, sb;
                if (project(a, sa) && project(b, sb))
                    drawList->AddLine(sa, sb, color, thickness);
            };

            // A circle lying in the plane spanned by `axisA` and `axisB`, drawn as a ring of short lines.
            auto circle = [&](const glm::vec3& center, const glm::vec3& axisA, const glm::vec3& axisB,
                            float radius, ImU32 color, float thickness)
            {
                constexpr int segments = 48;
                glm::vec3 previous = center + axisA * radius;
                for (int i = 1; i <= segments; ++i)
                {
                    const float angle = glm::two_pi<float>() * static_cast<float>(i) / static_cast<float>(segments);
                    const glm::vec3 point = center + (axisA * std::cos(angle) + axisB * std::sin(angle)) * radius;
                    line(previous, point, color, thickness);
                    previous = point;
                }
            };

            /* Is something solid between the camera and this point? The scene's depth buffer still holds this
            frame's picture, so read the depth under the point's pixel and compare it to the point's own
            distance. Both are measured along the camera's view direction, so this works for perspective and
            orthographic views alike. One-pixel read per light per frame is cheap. */
            const glm::mat4 view = m_Camera.GetView();
            const glm::mat4 inverseViewProjection = glm::inverse(viewProjection);
            auto isOccluded = [&](const glm::vec3& world, const ImVec2& screen) -> bool
            {
                const int pixelX = static_cast<int>(screen.x - viewportPos.x);
                const int pixelY = static_cast<int>(m_ViewportSize.y - (screen.y - viewportPos.y));   // GL's origin is bottom-left
                if (pixelX < 0 || pixelY < 0 || pixelX >= static_cast<int>(m_ViewportSize.x) || pixelY >= static_cast<int>(m_ViewportSize.y))
                    return false;

                GLint previousReadFramebuffer = 0;
                glGetIntegerv(GL_READ_FRAMEBUFFER_BINDING, &previousReadFramebuffer);
                glBindFramebuffer(GL_READ_FRAMEBUFFER, m_Framebuffer->GetRendererID());

                float storedDepth = 1.0f;   // 1 = nothing drawn there
                glReadPixels(pixelX, pixelY, 1, 1, GL_DEPTH_COMPONENT, GL_FLOAT, &storedDepth);

                glBindFramebuffer(GL_READ_FRAMEBUFFER, static_cast<GLuint>(previousReadFramebuffer));

                // Stored depth is 0..1; undo the projection to find where that surface is in the world.
                const glm::vec2 ndc((screen.x - viewportPos.x) / m_ViewportSize.x * 2.0f - 1.0f,
                                    1.0f - (screen.y - viewportPos.y) / m_ViewportSize.y * 2.0f);
                glm::vec4 surface = inverseViewProjection * glm::vec4(ndc, storedDepth * 2.0f - 1.0f, 1.0f);
                surface /= surface.w;

                const float surfaceDistance = -(view * surface).z;
                const float lightDistance = -(view * glm::vec4(world, 1.0f)).z;

                // A little slack so a light sitting right on a surface doesn't count as hidden by it.
                return surfaceDistance < lightDistance - std::max(0.1f, lightDistance * 0.01f);
            };

            const ImVec2 mouse = ImGui::GetMousePos();
            const bool mouseInViewport = mouse.x >= viewportPos.x && mouse.x <= viewportPos.x + m_ViewportSize.x
                                    && mouse.y >= viewportPos.y && mouse.y <= viewportPos.y + m_ViewportSize.y;

            constexpr float iconSize = 32.0f;   // pixels; the same size at any distance, like most editors
            constexpr float half = iconSize * 0.5f;
            float closestMouseDistance = half;  // must be inside the icon to count as hovered

            auto lights = m_PreviewWorld->GetRegistry().view<Zeyrixon::TransformComponent, Zeyrixon::LightComponent>();
            for (auto [handle, transform, light] : lights.each())
            {
                const glm::mat4 lightWorld = m_PreviewWorld->GetWorldMatrix(handle);   // a parented light is drawn where it really is
                const glm::vec3 lightPosition = glm::vec3(lightWorld[3]);

                ImVec2 center;
                if (!project(lightPosition, center))
                    continue;

                Zeyrixon::Entity entity(handle, m_PreviewWorld.get());
                const bool selected = (entity == m_SelectedEntity);

                const std::shared_ptr<Zeyrixon::OpenGLTexture2D>& icon =
                    light.Type == Zeyrixon::LightType::Directional ? m_DirectionalLightIcon
                : light.Type == Zeyrixon::LightType::Spot        ? m_SpotLightIcon
                                                                : m_PointLightIcon;
                if (!icon || !icon->IsLoaded())
                    continue;

                // Hover: the nearest icon centre to the mouse, inside the icon's radius.
                if (mouseInViewport)
                {
                    const float dx = mouse.x - center.x;
                    const float dy = mouse.y - center.y;
                    const float distance = std::sqrt(dx * dx + dy * dy);
                    if (distance < closestMouseDistance)
                    {
                        closestMouseDistance = distance;
                        m_HoveredLightGizmo = entity;
                    }
                }
                const bool hovered = (m_HoveredLightGizmo == entity);

                // A pale disc behind the drawing keeps the black line art readable over dark parts of the scene
                // (and gives the icon a clear click target).
                // Behind a wall or other solid? Dim it (rather than hide it) so you can still find and click it.
                const float visibility = isOccluded(lightPosition, center) ? 0.35f : 1.0f;

                const float radius = half + 3.0f;
                drawList->AddCircleFilled(center, radius, IM_COL32(235, 235, 235, static_cast<int>((hovered || selected ? 235 : 170) * visibility)), 32);
                if (selected)
                    drawList->AddCircle(center, radius, IM_COL32(255, 175, 40, 255), 32, 2.5f);
                else if (hovered)
                    drawList->AddCircle(center, radius, IM_COL32(90, 150, 255, 255), 32, 2.0f);

                // The icons were loaded flipped (see the content browser icons), hence the swapped V coordinates.
                drawList->AddImage((void*)(intptr_t)icon->GetRendererID(),
                                ImVec2(center.x - half, center.y - half), ImVec2(center.x + half, center.y + half),
                                ImVec2(0, 1), ImVec2(1, 0), IM_COL32(255, 255, 255, static_cast<int>(255 * visibility)));

                // ---- Extra outlines for the selected light only ----
                if (!selected)
                    continue;

                const ImU32 outerColor = IM_COL32(255, 200, 70, 230);
                const ImU32 innerColor = IM_COL32(255, 200, 70, 110);
                const glm::vec3 position = lightPosition;
                const glm::vec3 direction = Zeyrixon::LightComponent::GetDirection(lightWorld);

                // Two axes at right angles to the light's direction, for drawing circles around it.
                const glm::vec3 helperUp = std::abs(direction.y) > 0.99f ? glm::vec3(0.f, 0.f, 1.f) : glm::vec3(0.f, 1.f, 0.f);
                const glm::vec3 axisA = glm::normalize(glm::cross(direction, helperUp));
                const glm::vec3 axisB = glm::cross(axisA, direction);

                switch (light.Type)
                {
                    case Zeyrixon::LightType::Directional:
                    {
                        // Parallel rays: a bundle of equal arrows along the direction the light travels.
                        constexpr float length = 3.0f;
                        constexpr float spread = 0.6f;
                        const glm::vec3 offsets[5] = { glm::vec3(0.f), axisA * spread, -axisA * spread, axisB * spread, -axisB * spread };
                        for (const glm::vec3& offset : offsets)
                            line(position + offset, position + offset + direction * length, outerColor, 1.5f);

                        // Arrow head on the middle ray.
                        const glm::vec3 tip = position + direction * length;
                        line(tip, tip - direction * 0.4f + axisA * 0.2f, outerColor, 1.5f);
                        line(tip, tip - direction * 0.4f - axisA * 0.2f, outerColor, 1.5f);
                        line(tip, tip - direction * 0.4f + axisB * 0.2f, outerColor, 1.5f);
                        line(tip, tip - direction * 0.4f - axisB * 0.2f, outerColor, 1.5f);
                        break;
                    }

                    case Zeyrixon::LightType::Point:
                    {
                        // Three rings make a sphere the size of the light's range.
                        const glm::vec3 x(1.f, 0.f, 0.f), y(0.f, 1.f, 0.f), z(0.f, 0.f, 1.f);
                        circle(position, x, y, light.Range, outerColor, 1.5f);
                        circle(position, y, z, light.Range, outerColor, 1.5f);
                        circle(position, x, z, light.Range, outerColor, 1.5f);
                        break;
                    }

                    case Zeyrixon::LightType::Spot:
                    {
                        // Same clamping the renderer applies, so the outline is what you actually get.
                        const float outer = glm::clamp(light.OuterConeAngle, 1.0f, 89.0f);
                        const float inner = glm::clamp(light.InnerConeAngle, 0.0f, outer);
                        const float range = std::max(light.Range, 0.01f);

                        // The cone's base sits where the edge of the beam meets the range.
                        auto drawCone = [&](float angleDegrees, ImU32 color, bool drawEdges)
                        {
                            const float angle = glm::radians(angleDegrees);
                            const glm::vec3 baseCenter = position + direction * (range * std::cos(angle));
                            const float baseRadius = range * std::sin(angle);
                            circle(baseCenter, axisA, axisB, baseRadius, color, 1.5f);

                            if (drawEdges)
                            {
                                line(position, baseCenter + axisA * baseRadius, color, 1.5f);
                                line(position, baseCenter - axisA * baseRadius, color, 1.5f);
                                line(position, baseCenter + axisB * baseRadius, color, 1.5f);
                                line(position, baseCenter - axisB * baseRadius, color, 1.5f);
                            }
                        };

                        drawCone(outer, outerColor, true);
                        drawCone(inner, innerColor, false);
                        break;
                    }
                }
            }
        }

        void DrawViewportPanel()
        {
            ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0.0f, 0.0f));
            ImGui::NostalgiaBeginPanel(m_ViewportWindow.c_str());
            const ImVec2 viewportPos = ImGui::GetCursorScreenPos();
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
                ImGui::Image((void*)(intptr_t)m_Framebuffer->GetColorAttachmentRenderID(), size, ImVec2(0, 1), ImVec2(1, 0));
            }
            m_ViewportHovered = ImGui::IsWindowHovered();
            Zeyrixon::Application::Get().GetImGuiLayer()->BlockEvents(!m_ViewportHovered);

            DrawLightGizmos();
            DrawColliderGizmo();
            DrawGizmo();

            ImVec2 padding = ImVec2(10.0f, 10.0f);
            ImGui::SetCursorScreenPos(ImVec2(viewportPos.x + padding.x, viewportPos.y + padding.y));

            ImGui::BeginGroup();

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.1f, 0.4f, 0.8f, 0.8f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                if (ImGui::NostalgiaButton("\uf245"))       { m_GizmoOperation = 0; }
                ImGui::SameLine();
                if (ImGui::NostalgiaButton("\U000F01BE"))   { m_GizmoOperation = ImGuizmo::TRANSLATE; }
                ImGui::SameLine();
                if (ImGui::NostalgiaButton("\U000F0D98"))   { m_GizmoOperation = ImGuizmo::ROTATE; }
                ImGui::SameLine();
                if (ImGui::NostalgiaButton("\U000F0A68"))   { m_GizmoOperation = ImGuizmo::SCALE; }
                ImGui::SameLine();
                ImGui::NostalgiaCheckbox("Colliders", &m_ShowColliders);
                ImGui::SameLine();
                ImGui::NostalgiaCheckbox("Gizmos Enabled", &m_ShowGizmos);
                ImGui::SameLine();
                ImGui::NostalgiaCheckbox("Enable Grid", &m_ShowGrid);

                ImGui::PopStyleVar();
                ImGui::PopStyleColor();

            ImGui::EndGroup();

            padding = ImVec2(10.0f, 10.0f);
            const float targetY = viewportPos.y + padding.y;

            float currentX = viewportPos.x + m_ViewportSize.x - padding.x;

            float itemSpacingX = 10.f;

            ImGui::BeginGroup();

                ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.1f, 0.4f, 0.8f, 0.8f));
                ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 4.0f);

                float btnWidth1 = 60.0f;
                currentX -= btnWidth1;
                ImGui::SetCursorScreenPos(ImVec2(currentX, targetY));
                if (ImGui::NostalgiaButton("2D View", ImVec2(btnWidth1, 0)))
                    m_Camera.SetViewType(Editor::EditorCamera::ViewType::View2D);

                float btnWidth2 = 60.0f;
                currentX -= (btnWidth2 + itemSpacingX);
                ImGui::SetCursorScreenPos(ImVec2(currentX, targetY));
                if (ImGui::NostalgiaButton("3D View", ImVec2(btnWidth2, 0)))
                    m_Camera.SetViewType(Editor::EditorCamera::ViewType::View3D);

                float btnWidth3 = 100.0f;
                currentX -= (btnWidth3 + itemSpacingX);
                ImGui::SetCursorScreenPos(ImVec2(currentX, targetY));

                // The text after ### is the widget ID, so it stays the same when the label changes.
                const char* viewModeName = m_Camera.IsOrthographic() ? "Orthographic" : "Perspective";
                const std::string viewModeLabel = std::string(viewModeName) + "###ViewMode";

                if (ImGui::NostalgiaButton(viewModeLabel.c_str(), ImVec2(btnWidth3, 0)))
                    ImGui::OpenPopup("ViewModePopup");

                // Open the menu just below the button instead of at the mouse.
                ImGui::SetNextWindowPos(ImVec2(currentX, targetY + ImGui::GetFrameHeight()));
                if (ImGui::BeginPopup("ViewModePopup"))
                {
                    if (ImGui::MenuItem("Perspective", nullptr, !m_Camera.IsOrthographic()))
                        m_Camera.SetProjectionType(Editor::EditorCamera::ProjectionType::Perspective);

                    if (ImGui::MenuItem("Orthographic", nullptr, m_Camera.IsOrthographic()))
                        m_Camera.SetProjectionType(Editor::EditorCamera::ProjectionType::Orthographic);

                    ImGui::EndPopup();
                }

                ImGui::PopStyleVar();
                ImGui::PopStyleColor();

            ImGui::EndGroup();

            /* Click to select. Skipped over toolbar buttons and gizmo, and while Alt is held
           (Alt + left drag orbits the camera). */
            if (m_ViewportHovered
                && m_PreviewWorld
                && ImGui::IsMouseClicked(ImGuiMouseButton_Left)
                && !ImGui::IsAnyItemHovered()
                && !ImGuizmo::IsOver()
                && m_HoveredColliderHandle < 0 && m_ActiveColliderHandle < 0   // clicking a resize handle is not a click on empty space
                && !Zeyrixon::Input::IsKeyPressed(Z_KEY_LEFT_ALT))
            {
                const ImVec2 mouse = ImGui::GetMousePos();
                const glm::vec2 point(mouse.x - viewportPos.x, mouse.y - viewportPos.y);

                glm::vec3 origin, direction;
                m_Camera.ScreenPointToRay(point, glm::vec2(m_ViewportSize.x, m_ViewportSize.y), origin, direction);

                // A light icon under the mouse wins over whatever mesh is behind it. An empty click gives an
                // invalid entity, which also deselects.
                if (m_HoveredLightGizmo)
                    m_SelectedEntity = m_HoveredLightGizmo;
                else
                    m_SelectedEntity = Zeyrixon::Picking::PickEntity(*m_PreviewWorld, origin, direction);
            }

            ImGui::End();
            ImGui::PopStyleVar();
        }

        void DrawPrefabOutlinerPanel()
        {
            ImGui::NostalgiaBeginPanel(m_OutlinerWindow.c_str());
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
                    light.CastShadows = true;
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
            ImGui::NostalgiaBeginPanel(m_PropertiesWindow.c_str());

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

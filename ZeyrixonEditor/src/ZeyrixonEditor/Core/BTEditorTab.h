#pragma once

#include <ZeyrixonEditor/Core/EditorElements.h>
#include <Zeyrixon/World/BehaviorTree.h>
#include <Zeyrixon/Scripting/ScriptEngine.h>

#include <GraphEditor.h>
#include <imgui.h>
#include <imgui_internal.h>
#include <pugixml.hpp>
#include <tinyfiledialogs.h>

#include <algorithm>
#include <cstdio>
#include <cstring>
#include <filesystem>
#include <string>
#include <vector>

namespace Editor
{
    /* The data behind one open .zbeht file, plus the callbacks GraphEditor::Show needs.
       GraphEditor's naming is backwards from what you'd guess: a link's "input node" is where the line
       STARTS (it uses that node's output slot), so for a behavior tree that is the PARENT, and the
       link's "output node" is the CHILD. */
    class BTGraphDelegate : public GraphEditor::Delegate
    {
    public:
        enum NodeType : GraphEditor::TemplateIndex
        {
            Root = 0,
            Selector = 1,
            Sequence = 2,
            Task = 3,

            TemplateCount   // keep this LAST: it sizes the template table
        };

        static constexpr int kMaxSlots = 8;

        /* Parent outputs are on top and child inputs are on the bottom for bottom-to-top flow. */
        struct TypeInfo
        {
            const char* Name;
            ImU32 Header;
            int Inputs;
            int Outputs;
        };

        static const TypeInfo& GetTypeInfo(NodeType type)
        {
            static const TypeInfo infos[TemplateCount] =
            {
                { "Root",     IM_COL32(170, 60, 60, 255),   0, 1 },
                { "Selector", IM_COL32(60, 110, 170, 255),  1, 1 },
                { "Sequence", IM_COL32(160, 200, 250, 255), 1, 1 },
                { "Task",     IM_COL32(60, 150, 90, 255),   1, 0 },
            };
            return infos[type];
        }

        static ImVec2 NodeSize(NodeType type)
        {
            (void)type;
            return ImVec2(200.0f, 60.0f);
        }

        struct BTNode
        {
            std::string Name;
            NodeType Type = Task;
            float X = 0.0f;
            float Y = 0.0f;
            bool Selected = false;
            unsigned int ID = 0;    // stable, written to the file; 0 means "not assigned yet"
            std::string ScriptPath;
            std::string ScriptClass;
        };

        std::vector<BTNode> Nodes;
        std::vector<GraphEditor::Link> Links;
        std::string TreeName = "NewBT";
        bool Dirty = false;

        unsigned int NextID = 1;
        unsigned int AllocateID() { return NextID++; }

        // Filled by RightClick (called from inside GraphEditor::Show), consumed by the tab afterwards.
        bool ContextMenuRequested = false;
        GraphEditor::NodeIndex ContextMenuNode = static_cast<GraphEditor::NodeIndex>(-1);

        BTGraphDelegate()
        {
            static const char* inputNames[kMaxSlots]  = { "In 1", "In 2", "In 3", "In 4", "In 5", "In 6", "In 7", "In 8" };
            static const char* outputNames[kMaxSlots] = { "Out", "Out 2", "Out 3", "Out 4", "Out 5", "Out 6", "Out 7", "Out 8" };
            static ImU32 slotColors[kMaxSlots]        = { IM_COL32(200, 200, 200, 255), IM_COL32(200, 200, 200, 255),
                                                          IM_COL32(200, 200, 200, 255), IM_COL32(200, 200, 200, 255),
                                                          IM_COL32(200, 200, 200, 255), IM_COL32(200, 200, 200, 255),
                                                          IM_COL32(200, 200, 200, 255), IM_COL32(200, 200, 200, 255) };

            // The name and color arrays must have at least as many entries as the slot count, or GraphEditor
            // reads past their end. They're kMaxSlots long and the counts are clamped to that.
            for (int i = 0; i < TemplateCount; ++i)
            {
                const TypeInfo& info = GetTypeInfo(static_cast<NodeType>(i));

                GraphEditor::Template t{};
                t.mHeaderColor = info.Header;
                t.mBackgroundColor = IM_COL32(55, 55, 55, 255);
                t.mBackgroundColorOver = IM_COL32(70, 70, 70, 255);
                t.mInputCount = static_cast<ImU8>(std::min(info.Inputs, kMaxSlots));
                t.mInputNames = inputNames;
                t.mInputColors = slotColors;
                t.mOutputCount = static_cast<ImU8>(std::min(info.Outputs, kMaxSlots));
                t.mOutputNames = outputNames;
                t.mOutputColors = slotColors;

                /* Inputs sit at the bottom and outputs at the top. */
                {
                    for (int slot = 0; slot < t.mInputCount; ++slot)
                        m_InputPositions[i][slot] = ImVec2(0.5f, 1.0f);
                    for (int slot = 0; slot < t.mOutputCount; ++slot)
                        m_OutputPositions[i][slot] = ImVec2(0.5f, 0.0f);
                    t.mInputPositions = m_InputPositions[i];
                    t.mOutputPositions = m_OutputPositions[i];
                }

                m_Templates[i] = t;
            }
        }

        // ---- file io -------------------------------------------------------------------------

        static const char* TypeToString(NodeType type)
        {
            return GetTypeInfo(type).Name;
        }

        static NodeType TypeFromString(const std::string& s)
        {
            for (int i = 0; i < TemplateCount; ++i)
                if (s == GetTypeInfo(static_cast<NodeType>(i)).Name)
                    return static_cast<NodeType>(i);
            return Task;
        }

        /* PLACEHOLDER SCHEMA - swap this for whatever your behavior tree runtime reads:
             <BehaviorTree Name="NewBT">
               <Node Type="Root" Name="Root" X="0" Y="0"/>
               <Link Parent="0" ParentSlot="0" Child="1" ChildSlot="0"/>   (node indices, in order; slots default to 0)
             </BehaviorTree>
           An empty tree (what "Create Behavior Tree" writes) loads as just a Root node. */
        bool Load(const std::filesystem::path& path)
        {
            pugi::xml_document doc;
            if (!doc.load_file(path.string().c_str()))
                return false;

            pugi::xml_node root = doc.child("BehaviorTree");
            if (!root)
                return false;

            Nodes.clear();
            Links.clear();
            NextID = 1;
            TreeName = root.attribute("Name").as_string();
            const bool needsVerticalMigration = std::string(root.attribute("VerticalFlow").as_string()) != "BottomToTop";

            for (pugi::xml_node n : root.children("Node"))
            {
                BTNode node;
                node.Name = n.attribute("Name").as_string("Node");
                node.Type = TypeFromString(n.attribute("Type").as_string());
                node.X = n.attribute("X").as_float();
                node.Y = n.attribute("Y").as_float();
                node.ID = n.attribute("ID").as_uint(0);
                node.ScriptPath = n.attribute("ScriptPath").as_string();
                node.ScriptClass = n.attribute("ScriptClass").as_string();
                if (!node.ScriptClass.empty()) node.Name = node.ScriptClass;
                Nodes.push_back(std::move(node));
            }

            // Keep the counter past every existing ID, then give an ID to any node that has none (older files).
            for (const BTNode& n : Nodes)
                NextID = std::max(NextID, n.ID + 1);
            for (BTNode& n : Nodes)
                if (n.ID == 0)
                    n.ID = AllocateID();

            for (pugi::xml_node l : root.children("Link"))
            {
                const size_t parent = l.attribute("Parent").as_ullong(static_cast<unsigned long long>(-1));
                const size_t child = l.attribute("Child").as_ullong(static_cast<unsigned long long>(-1));
                if (parent >= Nodes.size() || child >= Nodes.size() || parent == child)
                    continue;

                GraphEditor::Link link{};
                link.mInputNodeIndex = parent;
                link.mInputSlotIndex = l.attribute("ParentSlot").as_uint(0);
                link.mOutputNodeIndex = child;
                link.mOutputSlotIndex = l.attribute("ChildSlot").as_uint(0);
                Links.push_back(link);
            }

            if (Nodes.empty())
                Nodes.push_back({ "Root", Root, 0.0f, 0.0f, false, AllocateID() });

            if (needsVerticalMigration && Nodes.size() > 1)
            {
                float minY = Nodes.front().Y;
                float maxY = Nodes.front().Y;
                for (const BTNode& node : Nodes)
                {
                    minY = std::min(minY, node.Y);
                    maxY = std::max(maxY, node.Y);
                }
                for (BTNode& node : Nodes)
                    node.Y = minY + maxY - node.Y;
            }

            Dirty = needsVerticalMigration;
            return true;
        }

        bool Save(const std::filesystem::path& path)
        {
            pugi::xml_document doc;
            pugi::xml_node decl = doc.append_child(pugi::node_declaration);
            decl.append_attribute("version") = "1.0";

            pugi::xml_node root = doc.append_child("BehaviorTree");
            root.append_attribute("Name") = TreeName.c_str();
            root.append_attribute("VerticalFlow") = "BottomToTop";

            for (size_t nodeIndex = 0; nodeIndex < Nodes.size(); ++nodeIndex)
            {
                const BTNode& n = Nodes[nodeIndex];
                pugi::xml_node node = root.append_child("Node");
                node.append_attribute("Type") = TypeToString(n.Type);
                node.append_attribute("Name") = n.Name.c_str();
                node.append_attribute("X") = n.X;
                node.append_attribute("Y") = n.Y;
                node.append_attribute("ID") = n.ID;
                node.append_attribute("Priority") = GetPriority(nodeIndex);
                if (n.Type == Task)
                {
                    node.append_attribute("ScriptPath") = n.ScriptPath.c_str();
                    node.append_attribute("ScriptClass") = n.ScriptClass.c_str();
                }
            }

            for (const GraphEditor::Link& l : Links)
            {
                pugi::xml_node link = root.append_child("Link");
                link.append_attribute("Parent") = static_cast<unsigned long long>(l.mInputNodeIndex);
                link.append_attribute("ParentSlot") = static_cast<unsigned long long>(l.mInputSlotIndex);
                link.append_attribute("Child") = static_cast<unsigned long long>(l.mOutputNodeIndex);
                link.append_attribute("ChildSlot") = static_cast<unsigned long long>(l.mOutputSlotIndex);
            }

            if (!doc.save_file(path.string().c_str()))
                return false;

            Dirty = false;
            return true;
        }

        // ---- editing -------------------------------------------------------------------------

        void AddNode(const char* name, NodeType type, ImVec2 position)
        {
            Nodes.push_back({ name, type, position.x, position.y, false, AllocateID() });
            Dirty = true;
        }

        void DeleteNode(size_t index)
        {
            if (index >= Nodes.size() || Nodes[index].Type == Root)
                return;

            Nodes.erase(Nodes.begin() + static_cast<std::ptrdiff_t>(index));
            Links.erase(std::remove_if(Links.begin(), Links.end(), [&](const GraphEditor::Link& l)
            {
                return l.mInputNodeIndex == index || l.mOutputNodeIndex == index;
            }), Links.end());

            // Everything after the deleted node moved down one slot.
            for (GraphEditor::Link& l : Links)
            {
                if (l.mInputNodeIndex > index)  --l.mInputNodeIndex;
                if (l.mOutputNodeIndex > index) --l.mOutputNodeIndex;
            }
            Dirty = true;
        }

        // ---- GraphEditor::Delegate -----------------------------------------------------------

        bool AllowedLink(GraphEditor::NodeIndex from, GraphEditor::NodeIndex to) override
        {
            return from != to;
        }

        void SelectNode(GraphEditor::NodeIndex nodeIndex, bool selected) override
        {
            if (nodeIndex < Nodes.size())
                Nodes[nodeIndex].Selected = selected;
        }

        void MoveSelectedNodes(const ImVec2 delta) override
        {
            for (BTNode& n : Nodes)
            {
                if (n.Selected)
                {
                    n.X += delta.x;
                    n.Y += delta.y;
                }
            }
            Dirty = true;
        }

        void RightClick(GraphEditor::NodeIndex nodeIndex, GraphEditor::SlotIndex, GraphEditor::SlotIndex) override
        {
            ContextMenuRequested = true;
            ContextMenuNode = nodeIndex;   // -1 when the click landed on empty canvas
        }

        void AddLink(GraphEditor::NodeIndex inputNodeIndex, GraphEditor::SlotIndex inputSlotIndex,
                     GraphEditor::NodeIndex outputNodeIndex, GraphEditor::SlotIndex outputSlotIndex) override
        {
            GraphEditor::Link link{};
            link.mInputNodeIndex = inputNodeIndex;
            link.mInputSlotIndex = inputSlotIndex;
            link.mOutputNodeIndex = outputNodeIndex;
            link.mOutputSlotIndex = outputSlotIndex;
            Links.push_back(link);
            Dirty = true;
        }

        void DelLink(GraphEditor::LinkIndex linkIndex) override
        {
            if (linkIndex < Links.size())
            {
                Links.erase(Links.begin() + static_cast<std::ptrdiff_t>(linkIndex));
                Dirty = true;
            }
        }

        void CustomDraw(ImDrawList* drawList, ImRect rectangle, GraphEditor::NodeIndex nodeIndex) override
        {
            const int priority = GetPriority(nodeIndex);
            if (priority > 0)
            {
                const float radius = ImGui::GetFontSize() * 0.9f;
                const ImVec2 center(rectangle.Max.x + 4.0f, rectangle.Min.y - radius + 2.0f);
                drawList->AddCircleFilled(center, radius, IM_COL32(255, 255, 255, 255), 24);
                drawList->AddCircle(center, radius, IM_COL32(20, 20, 20, 255), 24, 2.5f);
                char label[16];
                snprintf(label, sizeof(label), "%d", priority);
                const ImVec2 textSize = ImGui::CalcTextSize(label);
                drawList->AddText(ImVec2(center.x - textSize.x * 0.5f, center.y - textSize.y * 0.5f),
                                  IM_COL32(20, 20, 20, 255), label);
            }
        }

        const size_t GetTemplateCount() override { return TemplateCount; }
        const GraphEditor::Template GetTemplate(GraphEditor::TemplateIndex index) override { return m_Templates[index]; }

        const size_t GetNodeCount() override { return Nodes.size(); }
        const GraphEditor::Node GetNode(GraphEditor::NodeIndex index) override
        {
            const BTNode& n = Nodes[index];
            GraphEditor::Node node{};
            node.mName = n.Name.c_str();
            node.mTemplateIndex = n.Type;
            const ImVec2 size = NodeSize(n.Type);
            node.mRect = ImRect(ImVec2(n.X, n.Y), ImVec2(n.X + size.x, n.Y + size.y));
            node.mSelected = n.Selected;
            return node;
        }

        const size_t GetLinkCount() override { return Links.size(); }
        const GraphEditor::Link GetLink(GraphEditor::LinkIndex index) override { return Links[index]; }

        int GetPriority(GraphEditor::NodeIndex nodeIndex) const
        {
            for (const GraphEditor::Link& parentLink : Links)
            {
                if (parentLink.mOutputNodeIndex != nodeIndex)
                    continue;

                std::vector<size_t> siblings;
                for (const GraphEditor::Link& link : Links)
                    if (link.mInputNodeIndex == parentLink.mInputNodeIndex
                        && std::find(siblings.begin(), siblings.end(), link.mOutputNodeIndex) == siblings.end())
                        siblings.push_back(link.mOutputNodeIndex);

                std::stable_sort(siblings.begin(), siblings.end(), [&](size_t left, size_t right)
                {
                    return Nodes[left].X < Nodes[right].X;
                });
                const auto found = std::find(siblings.begin(), siblings.end(), nodeIndex);
                return found == siblings.end() ? 0 : static_cast<int>(found - siblings.begin()) + 1;
            }
            return 0;
        }

    private:
        GraphEditor::Template m_Templates[TemplateCount]{};
        ImVec2 m_InputPositions[TemplateCount][kMaxSlots]{};    // referenced by m_Templates, so they must outlive it
        ImVec2 m_OutputPositions[TemplateCount][kMaxSlots]{};
    };

    // One tab in the editor's tab bar.
    struct BTEditorTab
    {
        std::filesystem::path Path;
        std::string Label;            // "file.zbeht##/full/path" - the ## part keeps the tab ID unique
        std::string Status;
        bool Open = true;             // ImGui clears this when the tab's X is clicked
        bool RequestFocus = false;    // set when the file is double-clicked again while already open

        BTGraphDelegate Graph;
        GraphEditor::Options Options;
        GraphEditor::ViewState View;
        GraphEditor::FitOnScreen Fit = GraphEditor::Fit_AllNodes;   // frame the whole tree the first time

        bool Dirty() const { return Graph.Dirty; }

        bool Load(const std::filesystem::path& path)
        {
            if (!Graph.Load(path))
                return false;

            Path = path;
            Label = path.filename().string() + "##" + path.string();
            return true;
        }

        bool Save()
        {
            const bool ok = Graph.Save(Path);
            Status = ok ? "Saved" : "Save failed";
            return ok;
        }

        // Call between BeginTabItem and EndTabItem.
        void Draw()
        {
            if (ImGui::NostalgiaButton("Save"))
                Save();
            ImGui::SameLine();
            if (ImGui::NostalgiaButton("Fit View"))
                Fit = GraphEditor::Fit_AllNodes;
            ImGui::SameLine();
            ImGui::TextDisabled("%s", Status.empty() ? Path.string().c_str() : Status.c_str());

            if (ImGui::IsWindowFocused(ImGuiFocusedFlags_RootAndChildWindows)
                && ImGui::GetIO().KeyCtrl && ImGui::IsKeyPressed(ImGuiKey_S, false))
                Save();

            ImGui::Separator();

            if (ImGui::BeginChild("##GraphCanvas", ImVec2(0.0f, 0.0f), false,
                ImGuiWindowFlags_NoScrollbar | ImGuiWindowFlags_NoScrollWithMouse))
            {
                const ImVec2 canvasMin = ImGui::GetCursorScreenPos();
                GraphEditor::Show(Graph, Options, View, true, &Fit);
                DrawContextMenu(canvasMin);
            }
            ImGui::EndChild();
        }

    private:
        GraphEditor::NodeIndex m_MenuNode = static_cast<GraphEditor::NodeIndex>(-1);
        ImVec2 m_MenuGraphPos{ 0.0f, 0.0f };
        char m_TaskScriptPath[512]{};
        char m_TaskClassName[128]{};

        void DrawContextMenu(const ImVec2& canvasMin)
        {
            if (Graph.ContextMenuRequested)
            {
                Graph.ContextMenuRequested = false;
                m_MenuNode = Graph.ContextMenuNode;
                m_TaskScriptPath[0] = '\0';
                m_TaskClassName[0] = '\0';
                if (m_MenuNode < Graph.Nodes.size() && Graph.Nodes[m_MenuNode].Type == BTGraphDelegate::Task)
                {
                    std::strncpy(m_TaskScriptPath, Graph.Nodes[m_MenuNode].ScriptPath.c_str(), sizeof(m_TaskScriptPath) - 1);
                    std::strncpy(m_TaskClassName, Graph.Nodes[m_MenuNode].ScriptClass.c_str(), sizeof(m_TaskClassName) - 1);
                }

                // Inverse of how GraphEditor places nodes: screen = canvasMin + (graph + scroll) * zoom.
                const ImVec2 mouse = ImGui::GetMousePos();
                m_MenuGraphPos = ImVec2((mouse.x - canvasMin.x) / View.mFactor - View.mPosition.x,
                                        (mouse.y - canvasMin.y) / View.mFactor - View.mPosition.y);
                ImGui::OpenPopup("##BTContext");
            }

            if (ImGui::BeginPopup("##BTContext"))
            {
                if (m_MenuNode < Graph.Nodes.size())
                {
                    const bool isRoot = Graph.Nodes[m_MenuNode].Type == BTGraphDelegate::Root;
                    if (Graph.Nodes[m_MenuNode].Type == BTGraphDelegate::Task)
                    {
                        ImGui::Separator();
                        ImGui::TextDisabled("AngelScript task");
                        if (ImGui::NostalgiaInputText("Script File", m_TaskScriptPath, sizeof(m_TaskScriptPath)))
                        {
                            Graph.Nodes[m_MenuNode].ScriptPath = m_TaskScriptPath;
                            Graph.Dirty = true;
                        }
                        ImGui::SameLine();
                        if (ImGui::NostalgiaButton("Browse..."))
                        {
                            const char* patterns[] = { "*.as" };
                            const char* chosen = tinyfd_openFileDialog("Choose behavior task script",
                                Zeyrixon::ScriptEngine::GetAssetRoot().c_str(), 1, patterns, "AngelScript", 0);
                            if (chosen)
                            {
                                std::strncpy(m_TaskScriptPath, chosen, sizeof(m_TaskScriptPath) - 1);
                                m_TaskScriptPath[sizeof(m_TaskScriptPath) - 1] = '\0';
                                Graph.Nodes[m_MenuNode].ScriptPath = m_TaskScriptPath;
                                Graph.Dirty = true;
                            }
                        }
                        if (ImGui::NostalgiaInputText("Class", m_TaskClassName, sizeof(m_TaskClassName)))
                        {
                            Graph.Nodes[m_MenuNode].ScriptClass = m_TaskClassName;
                            Graph.Nodes[m_MenuNode].Name = m_TaskClassName[0] ? m_TaskClassName : "Task";
                            Graph.Dirty = true;
                        }
                    }
                    if (ImGui::MenuItem("Delete Node", nullptr, false, !isRoot))
                        Graph.DeleteNode(m_MenuNode);
                }
                else
                {
                    if (ImGui::MenuItem("Add Selector"))
                        Graph.AddNode("Selector", BTGraphDelegate::Selector, m_MenuGraphPos);
                    if (ImGui::MenuItem("Add Sequence"))
                        Graph.AddNode("Sequence", BTGraphDelegate::Sequence, m_MenuGraphPos);
                    if (ImGui::MenuItem("Add Task"))
                        Graph.AddNode("Task", BTGraphDelegate::Task, m_MenuGraphPos);
                }
                ImGui::EndPopup();
            }
        }
    };
}

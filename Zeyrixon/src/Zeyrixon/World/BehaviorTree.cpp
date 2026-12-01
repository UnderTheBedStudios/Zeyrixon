#include <pch.h>

#include <Zeyrixon/World/BehaviorTree.h>
#include <Zeyrixon/Core/Log.h>
#include <Zeyrixon/World/Entity.h>
#include <Zeyrixon/Scripting/ScriptEngine.h>

#include <pugixml.hpp>

#include <algorithm>
#include <cstddef>
#include <limits>

namespace Zeyrixon
{
    BehaviorTree::BehaviorTree(const std::string& behaviorTreePath, World& currentWorld, uint64_t controlledEntityID)
        : m_ControlledEntityID(controlledEntityID), m_ActiveWorld(&currentWorld), m_BehaviorTreePath(behaviorTreePath)
    {
        pugi::xml_document doc;
        pugi::xml_parse_result result = doc.load_file(behaviorTreePath.c_str());
        if (!result)
        {
            Z_CORE_ERROR("Failed to load BehaviorTree '{0}': {1}", behaviorTreePath, result.description());
            return;
        }

        pugi::xml_node root = doc.child("BehaviorTree");
        if (!root)
        {
            Z_CORE_ERROR("BehaviorTree file '{0}' has no <BehaviorTree> root node", behaviorTreePath);
            return;
        }
        m_BehaviorTreeName = root.attribute("Name").as_string("Untitled");

        if (!currentWorld.FindEntityByID(controlledEntityID))
        {
            Z_CORE_ERROR("BehaviorTree has no entity to control! Attempted ID is: {0}", controlledEntityID);
            return;
        }

        for (pugi::xml_node n : root.children("Node"))
        {
            BTNode node;
            node.ID = n.attribute("ID").as_int();
            node.Name = n.attribute("Name").as_string();
            node.Priority = n.attribute("Priority").as_int();
            node.ScriptPath = n.attribute("ScriptPath").as_string();
            node.ScriptClass = n.attribute("ScriptClass").as_string();

            const std::string type = n.attribute("Type").as_string();
            if (type == "Selector")
                node.Type = NodeType::Selector;
            else if (type == "Sequence")
                node.Type = NodeType::Sequence;
            else if (type == "Task")
                node.Type = NodeType::Task;
            else
                node.Type = NodeType::Root;

            m_AllNodes.push_back(node);
        }
        m_Children.resize(m_AllNodes.size());
        m_ScriptTaskHandles.resize(m_AllNodes.size(), 0);
        for (size_t i = 0; i < m_AllNodes.size(); ++i)
        {
            if (m_AllNodes[i].Type != NodeType::Task)
                continue;
            Z_CORE_INFO("Behavior task node '{0}' has script '{1}' and class '{2}'",
                        m_AllNodes[i].Name, m_AllNodes[i].ScriptPath, m_AllNodes[i].ScriptClass);
            if (m_AllNodes[i].ScriptPath.empty() || m_AllNodes[i].ScriptClass.empty())
            {
                Z_CORE_ERROR("Behavior task node '{0}' is missing its AngelScript file or class", m_AllNodes[i].Name);
                continue;
            }
                m_ScriptTaskHandles[i] = ScriptEngine::CreateBehaviorTask(m_AllNodes[i].ScriptPath, m_AllNodes[i].ScriptClass, m_ControlledEntityID);
        }
        for (pugi::xml_node link : root.children("Link"))
        {
            // BTEditorTab writes Parent and Child as positions in the Node list.
            const size_t parent = static_cast<size_t>(link.attribute("Parent").as_ullong(static_cast<unsigned long long>(-1)));
            const size_t child = static_cast<size_t>(link.attribute("Child").as_ullong(static_cast<unsigned long long>(-1)));
            if (parent >= m_AllNodes.size() || child >= m_AllNodes.size() || parent == child)
            {
                Z_CORE_WARN("BehaviorTree '{0}' contains an invalid link ({1} -> {2})", m_BehaviorTreeName, parent, child);
                continue;
            }
            m_Children[parent].push_back(child);
        }

        m_IsValid = true;
        Z_CORE_INFO("Loaded behavior tree '{0}' with {1} node(s) for entity {2}",
                    m_BehaviorTreeName, m_AllNodes.size(), m_ControlledEntityID);
    }

    BehaviorTree::~BehaviorTree()
    {
        for (uint64_t handle : m_ScriptTaskHandles)
            if (handle)
                ScriptEngine::DestroyBehaviorTask(handle);
        m_ActiveWorld = nullptr;
    }

    void BehaviorTree::BTUpdate(DeltaTime dt)
    {
        if (m_AllNodes.empty())
        {
            Z_CORE_WARN("BehaviorTree '{0}' has no nodes", m_BehaviorTreeName);
            return;
        }

        // Start at the explicit Root node when present; older files may not have one.
        size_t rootIndex = 0;
        for (size_t i = 0; i < m_AllNodes.size(); ++i)
        {
            if (m_AllNodes[i].Type == NodeType::Root)
            {
                rootIndex = i;
                break;
            }
        }

        std::vector<bool> visited(m_AllNodes.size(), false);
        TickNode(rootIndex, dt, visited);
    }

    int BehaviorTree::RunTask(size_t nodeIndex, DeltaTime dt)
    {
        const BTNode& nodeInformation = m_AllNodes[nodeIndex];
        Z_CORE_TRACE("Behavior Tree '{0}' is running node '{1}' (ID {2})",
                     m_BehaviorTreeName, nodeInformation.Name, nodeInformation.ID);
        const uint64_t taskHandle = m_ScriptTaskHandles[nodeIndex];
        if (!taskHandle)
        {
            Z_CORE_WARN("Behavior task node '{0}' has no valid AngelScript class assigned", nodeInformation.Name);
            return 0;
        }
        const int result = ScriptEngine::TickBehaviorTask(taskHandle, dt);
        Z_CORE_INFO("Behavior task '{0}' ticked (status {1})", nodeInformation.Name, result);
        return result;
    }

    int BehaviorTree::TickNode(size_t nodeIndex, DeltaTime dt, std::vector<bool>& visited)
    {
        if (nodeIndex >= m_AllNodes.size() || visited[nodeIndex])
            return 0;

        visited[nodeIndex] = true;
        const BTNode& node = m_AllNodes[nodeIndex];
        if (node.Type == NodeType::Task)
            return RunTask(nodeIndex, dt);

        // Lower numbered priorities run first. Zero means no saved priority and
        // sorts after explicitly prioritized siblings; stable_sort keeps link
        // order for ties.
        std::vector<size_t> children = m_Children[nodeIndex];
        std::stable_sort(children.begin(), children.end(), [this](size_t left, size_t right)
        {
            const int leftPriority = m_AllNodes[left].Priority == 0
                ? std::numeric_limits<int>::max() : m_AllNodes[left].Priority;
            const int rightPriority = m_AllNodes[right].Priority == 0
                ? std::numeric_limits<int>::max() : m_AllNodes[right].Priority;
            return leftPriority < rightPriority;
        });
        if (children.empty())
            return node.Type == NodeType::Root ? 1 : 0;
        int aggregate = node.Type == NodeType::Selector ? 0 : 1;
        for (size_t childIndex : children)
        {
            const int result = TickNode(childIndex, dt, visited);
            if (result == 2)
                return result;
            if (node.Type == NodeType::Selector && result == 1)
                return result;
            if (node.Type != NodeType::Selector && result == 0)
                return result;
            aggregate = result;
        }
        return aggregate;
    }
}

#pragma once

#include "just/scene/node.hpp"

#include <memory>
#include <string>
#include <unordered_map>
#include <vector>

namespace just {

class Scene {
public:
    Scene();

    NodeId root_id() const { return root_id_; }

    Node* create_node(const std::string& name, NodeKind kind, NodeId parent_id = kInvalidNodeId);
    bool destroy_node(NodeId id);
    bool reparent_node(NodeId id, NodeId new_parent_id);

    Node* find(NodeId id);
    const Node* find(NodeId id) const;
    Node* find_by_name(const std::string& name);
    Node* find_child_by_name(NodeId parent_id, const std::string& name);

    // Computes composed world-space 2D transform from root down to `id`.
    Transform2D world_transform(NodeId id) const;

    // Collects all node IDs in depth-first traversal order.
    std::vector<NodeId> traverse_dfs() const;

    // Snapshot / restore for Play <-> Stop in JustStudio.
    Scene clone() const;
    void reset_demo_scene();

private:
    void collect_dfs(NodeId id, std::vector<NodeId>& out) const;
    void destroy_subtree(NodeId id);
    bool is_descendant(NodeId candidate, NodeId ancestor) const;

    NodeId next_id_ = 1;
    NodeId root_id_ = kInvalidNodeId;
    std::unordered_map<NodeId, Node> nodes_;
};

} // namespace just

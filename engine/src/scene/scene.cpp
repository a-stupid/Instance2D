#include "just/scene/scene.hpp"

#include <algorithm>
#include <cmath>

namespace just {

Scene::Scene() {
    Node root{};
    root.id = next_id_++;
    root.parent = kInvalidNodeId;
    root.name = "World";
    root.kind = NodeKind::Node2D;
    root_id_ = root.id;
    nodes_.emplace(root.id, std::move(root));
}

Node* Scene::create_node(const std::string& name, NodeKind kind, NodeId parent_id) {
    if (parent_id == kInvalidNodeId || nodes_.find(parent_id) == nodes_.end()) {
        parent_id = root_id_;
    }

    Node node{};
    node.id = next_id_++;
    node.parent = parent_id;
    node.name = name;
    node.kind = kind;

    const NodeId id = node.id;
    nodes_.emplace(id, std::move(node));
    nodes_.at(parent_id).children.push_back(id);
    return &nodes_.at(id);
}

bool Scene::destroy_node(NodeId id) {
    if (id == kInvalidNodeId || id == root_id_) {
        return false;
    }
    auto it = nodes_.find(id);
    if (it == nodes_.end()) {
        return false;
    }

    const NodeId parent_id = it->second.parent;
    if (auto pit = nodes_.find(parent_id); pit != nodes_.end()) {
        auto& siblings = pit->second.children;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), id), siblings.end());
    }

    destroy_subtree(id);
    return true;
}

void Scene::destroy_subtree(NodeId id) {
    auto it = nodes_.find(id);
    if (it == nodes_.end()) {
        return;
    }
    auto children = it->second.children;
    nodes_.erase(it);
    for (NodeId child : children) {
        destroy_subtree(child);
    }
}

bool Scene::is_descendant(NodeId candidate, NodeId ancestor) const {
    NodeId cur = candidate;
    while (cur != kInvalidNodeId) {
        if (cur == ancestor) {
            return true;
        }
        const Node* n = find(cur);
        cur = n ? n->parent : kInvalidNodeId;
    }
    return false;
}

bool Scene::reparent_node(NodeId id, NodeId new_parent_id) {
    if (id == root_id_ || id == kInvalidNodeId || new_parent_id == kInvalidNodeId) {
        return false;
    }
    if (nodes_.find(id) == nodes_.end() || nodes_.find(new_parent_id) == nodes_.end()) {
        return false;
    }
    if (is_descendant(new_parent_id, id)) {
        return false;
    }

    Node& node = nodes_.at(id);
    if (node.parent == new_parent_id) {
        return true;
    }

    if (auto pit = nodes_.find(node.parent); pit != nodes_.end()) {
        auto& siblings = pit->second.children;
        siblings.erase(std::remove(siblings.begin(), siblings.end(), id), siblings.end());
    }

    node.parent = new_parent_id;
    nodes_.at(new_parent_id).children.push_back(id);
    return true;
}

Node* Scene::find(NodeId id) {
    auto it = nodes_.find(id);
    return it == nodes_.end() ? nullptr : &it->second;
}

const Node* Scene::find(NodeId id) const {
    auto it = nodes_.find(id);
    return it == nodes_.end() ? nullptr : &it->second;
}

Node* Scene::find_by_name(const std::string& name) {
    for (NodeId id : traverse_dfs()) {
        Node* n = find(id);
        if (n && n->name == name) {
            return n;
        }
    }
    return nullptr;
}

Node* Scene::find_child_by_name(NodeId parent_id, const std::string& name) {
    const Node* parent = find(parent_id);
    if (!parent) {
        return nullptr;
    }
    for (NodeId cid : parent->children) {
        Node* child = find(cid);
        if (child && child->name == name) {
            return child;
        }
    }
    return nullptr;
}

Transform2D Scene::world_transform(NodeId id) const {
    std::vector<const Node*> chain;
    NodeId cur = id;
    while (cur != kInvalidNodeId) {
        const Node* n = find(cur);
        if (!n) break;
        chain.push_back(n);
        cur = n->parent;
    }

    Transform2D acc{};
    for (auto it = chain.rbegin(); it != chain.rend(); ++it) {
        const Transform2D& local = (*it)->transform;
        const float rad = acc.rotation_deg * 3.14159265358979323846f / 180.0f;
        const float c = std::cos(rad);
        const float s = std::sin(rad);

        const float sx = local.position.x * acc.scale.x;
        const float sy = local.position.y * acc.scale.y;

        acc.position.x += sx * c - sy * s;
        acc.position.y += sx * s + sy * c;
        acc.rotation_deg += local.rotation_deg;
        acc.scale.x *= local.scale.x;
        acc.scale.y *= local.scale.y;
    }
    return acc;
}

std::vector<NodeId> Scene::traverse_dfs() const {
    std::vector<NodeId> out;
    out.reserve(nodes_.size());
    collect_dfs(root_id_, out);
    return out;
}

void Scene::collect_dfs(NodeId id, std::vector<NodeId>& out) const {
    const Node* n = find(id);
    if (!n) return;
    out.push_back(id);
    for (NodeId child : n->children) {
        collect_dfs(child, out);
    }
}

Scene Scene::clone() const {
    Scene copy;
    copy.next_id_ = next_id_;
    copy.root_id_ = root_id_;
    copy.nodes_ = nodes_;
    return copy;
}

void Scene::reset_demo_scene() {
    nodes_.clear();
    next_id_ = 1;

    Node root{};
    root.id = next_id_++;
    root.name = "World";
    root.kind = NodeKind::Node2D;
    root_id_ = root.id;
    nodes_.emplace(root.id, std::move(root));

    Node* cam = create_node("MainCamera", NodeKind::Camera2D, root_id_);
    cam->zoom = 1.0f;

    Node* player = create_node("Player", NodeKind::Rect2D, root_id_);
    player->transform.position = {0.0f, 0.0f};
    player->size = {96.0f, 96.0f};
    player->color = {0.26f, 0.72f, 0.98f, 1.0f};
    player->script_source =
R"(// JustScript attached to Player
math := require("std/math")
speed := 180
elapsed := 0

function on_ready(self) {
    print("Player ready: " .. self:get_name())
}

function on_update(self, dt) {
    elapsed = elapsed + dt
    self:set_rotation(elapsed * 45)
    self:set_position(math.sin(elapsed * 2) * speed, math.cos(elapsed) * 60)
}
)";

    Node* badge = create_node("ChildBadge", NodeKind::Rect2D, player->id);
    badge->transform.position = {64.0f, 0.0f};
    badge->size = {28.0f, 28.0f};
    badge->color = {0.98f, 0.76f, 0.24f, 1.0f};

    Node* ground = create_node("Floor", NodeKind::Rect2D, root_id_);
    ground->transform.position = {0.0f, 180.0f};
    ground->size = {520.0f, 36.0f};
    ground->color = {0.22f, 0.28f, 0.36f, 1.0f};
}

} // namespace just

#pragma once

#include "just/core/types.hpp"

#include <string>
#include <vector>

namespace just {

enum class NodeKind {
    Node2D,
    Rect2D,
    Camera2D,
};

inline const char* node_kind_name(NodeKind kind) {
    switch (kind) {
        case NodeKind::Node2D:   return "Node2D";
        case NodeKind::Rect2D:   return "Rect2D";
        case NodeKind::Camera2D: return "Camera2D";
    }
    return "Node2D";
}

struct Node {
    NodeId id = kInvalidNodeId;
    NodeId parent = kInvalidNodeId;
    std::vector<NodeId> children;

    std::string name = "Node";
    NodeKind kind = NodeKind::Node2D;
    bool visible = true;

    Transform2D transform{};

    // Rect2D visual properties
    Vec2 size{80.0f, 80.0f};
    Color color{0.32f, 0.72f, 0.96f, 1.0f};

    // Camera2D properties
    float zoom = 1.0f;

    // Embedded JustScript source attached to this Node (Roblox/Godot-style script)
    std::string script_source;
};

} // namespace just

#pragma once

#include <cmath>
#include <cstdint>

namespace just {

using NodeId = uint64_t;
constexpr NodeId kInvalidNodeId = 0;

struct Vec2 {
    float x = 0.0f;
    float y = 0.0f;

    Vec2 operator+(const Vec2& o) const { return {x + o.x, y + o.y}; }
    Vec2 operator-(const Vec2& o) const { return {x - o.x, y - o.y}; }
    Vec2 operator*(float s) const { return {x * s, y * s}; }
    Vec2 operator*(const Vec2& o) const { return {x * o.x, y * o.y}; }
};

struct Color {
    float r = 1.0f;
    float g = 1.0f;
    float b = 1.0f;
    float a = 1.0f;
};

struct Transform2D {
    Vec2 position{0.0f, 0.0f};
    float rotation_deg = 0.0f;
    Vec2 scale{1.0f, 1.0f};
};

// Column-major 4x4 matrix for Vulkan GLSL push constants.
struct Mat4 {
    float m[16] = {
        1, 0, 0, 0,
        0, 1, 0, 0,
        0, 0, 1, 0,
        0, 0, 0, 1
    };

    static Mat4 ortho_vulkan(float left, float right, float bottom, float top) {
        Mat4 out{};
        out.m[0]  = 2.0f / (right - left);
        out.m[5]  = 2.0f / (bottom - top); // Vulkan Y-down clip space
        out.m[10] = 1.0f;
        out.m[12] = -(right + left) / (right - left);
        out.m[13] = -(bottom + top) / (bottom - top);
        out.m[15] = 1.0f;
        return out;
    }
};

} // namespace just

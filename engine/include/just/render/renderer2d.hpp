#pragma once

#include "just/core/types.hpp"
#include "just/render/vulkan_context.hpp"
#include "just/scene/scene.hpp"

#include <vulkan/vulkan.h>

#include <cstdint>
#include <vector>

namespace just {

class Renderer2D {
public:
    Renderer2D() = default;
    ~Renderer2D();

    Renderer2D(const Renderer2D&) = delete;
    Renderer2D& operator=(const Renderer2D&) = delete;

    bool init(VulkanContext& ctx, uint32_t width, uint32_t height);
    void shutdown();

    void resize(uint32_t width, uint32_t height);

    // Records offscreen 2D render pass commands into `cmd`.
    void render_scene(
        VkCommandBuffer cmd,
        const Scene& scene,
        NodeId selected_node,
        bool show_grid
    );

    VkDescriptorSet viewport_texture() const { return imgui_descriptor_; }
    uint32_t width() const { return width_; }
    uint32_t height() const { return height_; }

private:
    struct Vertex2D {
        float x, y;
        float r, g, b, a;
    };

    bool create_render_pass();
    bool create_pipeline();
    bool create_vertex_buffer();
    bool create_offscreen_target(uint32_t width, uint32_t height);
    void destroy_offscreen_target();

    void push_quad(Vec2 center, Vec2 size, float rotation_deg, const Color& color);
    void push_outline(Vec2 center, Vec2 size, float rotation_deg, float thickness, const Color& color);

    VulkanContext* ctx_ = nullptr;
    uint32_t width_ = 0;
    uint32_t height_ = 0;

    VkRenderPass render_pass_ = VK_NULL_HANDLE;
    VkPipelineLayout pipeline_layout_ = VK_NULL_HANDLE;
    VkPipeline pipeline_ = VK_NULL_HANDLE;

    // Offscreen color attachment
    VkImage color_image_ = VK_NULL_HANDLE;
    VkDeviceMemory color_memory_ = VK_NULL_HANDLE;
    VkImageView color_view_ = VK_NULL_HANDLE;
    VkSampler color_sampler_ = VK_NULL_HANDLE;
    VkFramebuffer framebuffer_ = VK_NULL_HANDLE;
    VkDescriptorSet imgui_descriptor_ = VK_NULL_HANDLE;

    // Dynamic host-visible vertex buffer
    static constexpr size_t kMaxVertices = 65536;
    VkBuffer vertex_buffer_ = VK_NULL_HANDLE;
    VkDeviceMemory vertex_memory_ = VK_NULL_HANDLE;
    void* vertex_mapped_ = nullptr;
    std::vector<Vertex2D> vertices_;
};

} // namespace just

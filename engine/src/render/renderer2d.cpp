#include "just/render/renderer2d.hpp"
#include "just/core/log.hpp"

#include <imgui_impl_vulkan.h>

#include <cmath>
#include <cstring>
#include <fstream>
#include <string>

namespace just {

namespace {

std::vector<char> read_binary_file(const std::string& path) {
    std::ifstream file(path, std::ios::ate | std::ios::binary);
    if (!file.is_open()) {
        return {};
    }
    const size_t size = static_cast<size_t>(file.tellg());
    std::vector<char> buf(size);
    file.seekg(0);
    file.read(buf.data(), static_cast<std::streamsize>(size));
    return buf;
}

VkShaderModule create_shader_module(VkDevice device, const std::vector<char>& code) {
    if (code.empty()) return VK_NULL_HANDLE;
    VkShaderModuleCreateInfo ci{};
    ci.sType = VK_STRUCTURE_TYPE_SHADER_MODULE_CREATE_INFO;
    ci.codeSize = code.size();
    ci.pCode = reinterpret_cast<const uint32_t*>(code.data());
    VkShaderModule mod = VK_NULL_HANDLE;
    if (vkCreateShaderModule(device, &ci, nullptr, &mod) != VK_SUCCESS) {
        return VK_NULL_HANDLE;
    }
    return mod;
}

constexpr VkFormat kOffscreenFormat = VK_FORMAT_R8G8B8A8_UNORM;

} // namespace

Renderer2D::~Renderer2D() {
    shutdown();
}

bool Renderer2D::init(VulkanContext& ctx, uint32_t width, uint32_t height) {
    ctx_ = &ctx;
    if (!create_render_pass()) return false;
    if (!create_pipeline()) return false;
    if (!create_vertex_buffer()) return false;
    if (!create_offscreen_target(width > 0 ? width : 640, height > 0 ? height : 360)) return false;
    return true;
}

void Renderer2D::shutdown() {
    if (!ctx_ || ctx_->device() == VK_NULL_HANDLE) {
        return;
    }
    ctx_->wait_idle();
    VkDevice dev = ctx_->device();

    destroy_offscreen_target();

    if (vertex_mapped_) {
        vkUnmapMemory(dev, vertex_memory_);
        vertex_mapped_ = nullptr;
    }
    if (vertex_buffer_ != VK_NULL_HANDLE) {
        vkDestroyBuffer(dev, vertex_buffer_, nullptr);
        vertex_buffer_ = VK_NULL_HANDLE;
    }
    if (vertex_memory_ != VK_NULL_HANDLE) {
        vkFreeMemory(dev, vertex_memory_, nullptr);
        vertex_memory_ = VK_NULL_HANDLE;
    }
    if (pipeline_ != VK_NULL_HANDLE) {
        vkDestroyPipeline(dev, pipeline_, nullptr);
        pipeline_ = VK_NULL_HANDLE;
    }
    if (pipeline_layout_ != VK_NULL_HANDLE) {
        vkDestroyPipelineLayout(dev, pipeline_layout_, nullptr);
        pipeline_layout_ = VK_NULL_HANDLE;
    }
    if (render_pass_ != VK_NULL_HANDLE) {
        vkDestroyRenderPass(dev, render_pass_, nullptr);
        render_pass_ = VK_NULL_HANDLE;
    }
    ctx_ = nullptr;
}

void Renderer2D::resize(uint32_t width, uint32_t height) {
    if (!ctx_ || width == 0 || height == 0) return;
    if (width == width_ && height == height_) return;

    ctx_->wait_idle();
    destroy_offscreen_target();
    create_offscreen_target(width, height);
}

bool Renderer2D::create_render_pass() {
    VkAttachmentDescription color_att{};
    color_att.format = kOffscreenFormat;
    color_att.samples = VK_SAMPLE_COUNT_1_BIT;
    color_att.loadOp = VK_ATTACHMENT_LOAD_OP_CLEAR;
    color_att.storeOp = VK_ATTACHMENT_STORE_OP_STORE;
    color_att.stencilLoadOp = VK_ATTACHMENT_LOAD_OP_DONT_CARE;
    color_att.stencilStoreOp = VK_ATTACHMENT_STORE_OP_DONT_CARE;
    color_att.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;
    color_att.finalLayout = VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL;

    VkAttachmentReference color_ref{};
    color_ref.attachment = 0;
    color_ref.layout = VK_IMAGE_LAYOUT_COLOR_ATTACHMENT_OPTIMAL;

    VkSubpassDescription subpass{};
    subpass.pipelineBindPoint = VK_PIPELINE_BIND_POINT_GRAPHICS;
    subpass.colorAttachmentCount = 1;
    subpass.pColorAttachments = &color_ref;

    VkSubpassDependency deps[2]{};
    deps[0].srcSubpass = VK_SUBPASS_EXTERNAL;
    deps[0].dstSubpass = 0;
    deps[0].srcStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    deps[0].dstStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[0].srcAccessMask = VK_ACCESS_SHADER_READ_BIT;
    deps[0].dstAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;

    deps[1].srcSubpass = 0;
    deps[1].dstSubpass = VK_SUBPASS_EXTERNAL;
    deps[1].srcStageMask = VK_PIPELINE_STAGE_COLOR_ATTACHMENT_OUTPUT_BIT;
    deps[1].dstStageMask = VK_PIPELINE_STAGE_FRAGMENT_SHADER_BIT;
    deps[1].srcAccessMask = VK_ACCESS_COLOR_ATTACHMENT_WRITE_BIT;
    deps[1].dstAccessMask = VK_ACCESS_SHADER_READ_BIT;

    VkRenderPassCreateInfo rp_ci{};
    rp_ci.sType = VK_STRUCTURE_TYPE_RENDER_PASS_CREATE_INFO;
    rp_ci.attachmentCount = 1;
    rp_ci.pAttachments = &color_att;
    rp_ci.subpassCount = 1;
    rp_ci.pSubpasses = &subpass;
    rp_ci.dependencyCount = 2;
    rp_ci.pDependencies = deps;

    if (vkCreateRenderPass(ctx_->device(), &rp_ci, nullptr, &render_pass_) != VK_SUCCESS) {
        ConsoleLog::instance().error("Renderer2D: failed to create offscreen render pass.");
        return false;
    }
    return true;
}

bool Renderer2D::create_pipeline() {
    const std::string shader_dir = JUST_SHADER_DIR;
    auto vert_code = read_binary_file(shader_dir + "/quad2d.vert.spv");
    auto frag_code = read_binary_file(shader_dir + "/quad2d.frag.spv");
    if (vert_code.empty() || frag_code.empty()) {
        ConsoleLog::instance().error("Renderer2D: failed to load compiled SPIR-V shaders from " + shader_dir);
        return false;
    }

    VkShaderModule vert_mod = create_shader_module(ctx_->device(), vert_code);
    VkShaderModule frag_mod = create_shader_module(ctx_->device(), frag_code);

    VkPipelineShaderStageCreateInfo stages[2]{};
    stages[0].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[0].stage = VK_SHADER_STAGE_VERTEX_BIT;
    stages[0].module = vert_mod;
    stages[0].pName = "main";

    stages[1].sType = VK_STRUCTURE_TYPE_PIPELINE_SHADER_STAGE_CREATE_INFO;
    stages[1].stage = VK_SHADER_STAGE_FRAGMENT_BIT;
    stages[1].module = frag_mod;
    stages[1].pName = "main";

    VkVertexInputBindingDescription binding{};
    binding.binding = 0;
    binding.stride = sizeof(Vertex2D);
    binding.inputRate = VK_VERTEX_INPUT_RATE_VERTEX;

    VkVertexInputAttributeDescription attrs[2]{};
    attrs[0].location = 0;
    attrs[0].binding = 0;
    attrs[0].format = VK_FORMAT_R32G32_SFLOAT;
    attrs[0].offset = offsetof(Vertex2D, x);

    attrs[1].location = 1;
    attrs[1].binding = 0;
    attrs[1].format = VK_FORMAT_R32G32B32A32_SFLOAT;
    attrs[1].offset = offsetof(Vertex2D, r);

    VkPipelineVertexInputStateCreateInfo vi{};
    vi.sType = VK_STRUCTURE_TYPE_PIPELINE_VERTEX_INPUT_STATE_CREATE_INFO;
    vi.vertexBindingDescriptionCount = 1;
    vi.pVertexBindingDescriptions = &binding;
    vi.vertexAttributeDescriptionCount = 2;
    vi.pVertexAttributeDescriptions = attrs;

    VkPipelineInputAssemblyStateCreateInfo ia{};
    ia.sType = VK_STRUCTURE_TYPE_PIPELINE_INPUT_ASSEMBLY_STATE_CREATE_INFO;
    ia.topology = VK_PRIMITIVE_TOPOLOGY_TRIANGLE_LIST;

    VkPipelineViewportStateCreateInfo vp{};
    vp.sType = VK_STRUCTURE_TYPE_PIPELINE_VIEWPORT_STATE_CREATE_INFO;
    vp.viewportCount = 1;
    vp.scissorCount = 1;

    VkDynamicState dyn_states[] = { VK_DYNAMIC_STATE_VIEWPORT, VK_DYNAMIC_STATE_SCISSOR };
    VkPipelineDynamicStateCreateInfo dyn{};
    dyn.sType = VK_STRUCTURE_TYPE_PIPELINE_DYNAMIC_STATE_CREATE_INFO;
    dyn.dynamicStateCount = 2;
    dyn.pDynamicStates = dyn_states;

    VkPipelineRasterizationStateCreateInfo rast{};
    rast.sType = VK_STRUCTURE_TYPE_PIPELINE_RASTERIZATION_STATE_CREATE_INFO;
    rast.polygonMode = VK_POLYGON_MODE_FILL;
    rast.cullMode = VK_CULL_MODE_NONE;
    rast.frontFace = VK_FRONT_FACE_CLOCKWISE;
    rast.lineWidth = 1.0f;

    VkPipelineMultisampleStateCreateInfo ms{};
    ms.sType = VK_STRUCTURE_TYPE_PIPELINE_MULTISAMPLE_STATE_CREATE_INFO;
    ms.rasterizationSamples = VK_SAMPLE_COUNT_1_BIT;

    VkPipelineColorBlendAttachmentState blend_att{};
    blend_att.colorWriteMask = VK_COLOR_COMPONENT_R_BIT | VK_COLOR_COMPONENT_G_BIT |
                               VK_COLOR_COMPONENT_B_BIT | VK_COLOR_COMPONENT_A_BIT;
    blend_att.blendEnable = VK_TRUE;
    blend_att.srcColorBlendFactor = VK_BLEND_FACTOR_SRC_ALPHA;
    blend_att.dstColorBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend_att.colorBlendOp = VK_BLEND_OP_ADD;
    blend_att.srcAlphaBlendFactor = VK_BLEND_FACTOR_ONE;
    blend_att.dstAlphaBlendFactor = VK_BLEND_FACTOR_ONE_MINUS_SRC_ALPHA;
    blend_att.alphaBlendOp = VK_BLEND_OP_ADD;

    VkPipelineColorBlendStateCreateInfo blend{};
    blend.sType = VK_STRUCTURE_TYPE_PIPELINE_COLOR_BLEND_STATE_CREATE_INFO;
    blend.attachmentCount = 1;
    blend.pAttachments = &blend_att;

    VkPushConstantRange pc_range{};
    pc_range.stageFlags = VK_SHADER_STAGE_VERTEX_BIT;
    pc_range.offset = 0;
    pc_range.size = sizeof(Mat4);

    VkPipelineLayoutCreateInfo pl_ci{};
    pl_ci.sType = VK_STRUCTURE_TYPE_PIPELINE_LAYOUT_CREATE_INFO;
    pl_ci.pushConstantRangeCount = 1;
    pl_ci.pPushConstantRanges = &pc_range;

    if (vkCreatePipelineLayout(ctx_->device(), &pl_ci, nullptr, &pipeline_layout_) != VK_SUCCESS) {
        vkDestroyShaderModule(ctx_->device(), vert_mod, nullptr);
        vkDestroyShaderModule(ctx_->device(), frag_mod, nullptr);
        return false;
    }

    VkGraphicsPipelineCreateInfo gp_ci{};
    gp_ci.sType = VK_STRUCTURE_TYPE_GRAPHICS_PIPELINE_CREATE_INFO;
    gp_ci.stageCount = 2;
    gp_ci.pStages = stages;
    gp_ci.pVertexInputState = &vi;
    gp_ci.pInputAssemblyState = &ia;
    gp_ci.pViewportState = &vp;
    gp_ci.pRasterizationState = &rast;
    gp_ci.pMultisampleState = &ms;
    gp_ci.pColorBlendState = &blend;
    gp_ci.pDynamicState = &dyn;
    gp_ci.layout = pipeline_layout_;
    gp_ci.renderPass = render_pass_;
    gp_ci.subpass = 0;

    VkResult res = vkCreateGraphicsPipelines(ctx_->device(), VK_NULL_HANDLE, 1, &gp_ci, nullptr, &pipeline_);
    vkDestroyShaderModule(ctx_->device(), vert_mod, nullptr);
    vkDestroyShaderModule(ctx_->device(), frag_mod, nullptr);

    if (res != VK_SUCCESS) {
        ConsoleLog::instance().error("Renderer2D: failed to create Vulkan graphics pipeline.");
        return false;
    }
    return true;
}

bool Renderer2D::create_vertex_buffer() {
    VkDevice dev = ctx_->device();
    VkDeviceSize buf_size = sizeof(Vertex2D) * kMaxVertices;

    VkBufferCreateInfo bci{};
    bci.sType = VK_STRUCTURE_TYPE_BUFFER_CREATE_INFO;
    bci.size = buf_size;
    bci.usage = VK_BUFFER_USAGE_VERTEX_BUFFER_BIT;
    bci.sharingMode = VK_SHARING_MODE_EXCLUSIVE;

    if (vkCreateBuffer(dev, &bci, nullptr, &vertex_buffer_) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements req{};
    vkGetBufferMemoryRequirements(dev, vertex_buffer_, &req);

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = ctx_->find_memory_type(
        req.memoryTypeBits,
        VK_MEMORY_PROPERTY_HOST_VISIBLE_BIT | VK_MEMORY_PROPERTY_HOST_COHERENT_BIT
    );

    if (vkAllocateMemory(dev, &mai, nullptr, &vertex_memory_) != VK_SUCCESS) {
        return false;
    }
    vkBindBufferMemory(dev, vertex_buffer_, vertex_memory_, 0);
    vkMapMemory(dev, vertex_memory_, 0, buf_size, 0, &vertex_mapped_);
    return true;
}

bool Renderer2D::create_offscreen_target(uint32_t width, uint32_t height) {
    VkDevice dev = ctx_->device();
    width_ = width;
    height_ = height;

    VkImageCreateInfo ici{};
    ici.sType = VK_STRUCTURE_TYPE_IMAGE_CREATE_INFO;
    ici.imageType = VK_IMAGE_TYPE_2D;
    ici.format = kOffscreenFormat;
    ici.extent = { width_, height_, 1 };
    ici.mipLevels = 1;
    ici.arrayLayers = 1;
    ici.samples = VK_SAMPLE_COUNT_1_BIT;
    ici.tiling = VK_IMAGE_TILING_OPTIMAL;
    ici.usage = VK_IMAGE_USAGE_COLOR_ATTACHMENT_BIT | VK_IMAGE_USAGE_SAMPLED_BIT;
    ici.initialLayout = VK_IMAGE_LAYOUT_UNDEFINED;

    if (vkCreateImage(dev, &ici, nullptr, &color_image_) != VK_SUCCESS) {
        return false;
    }

    VkMemoryRequirements req{};
    vkGetImageMemoryRequirements(dev, color_image_, &req);

    VkMemoryAllocateInfo mai{};
    mai.sType = VK_STRUCTURE_TYPE_MEMORY_ALLOCATE_INFO;
    mai.allocationSize = req.size;
    mai.memoryTypeIndex = ctx_->find_memory_type(req.memoryTypeBits, VK_MEMORY_PROPERTY_DEVICE_LOCAL_BIT);

    if (vkAllocateMemory(dev, &mai, nullptr, &color_memory_) != VK_SUCCESS) {
        return false;
    }
    vkBindImageMemory(dev, color_image_, color_memory_, 0);

    VkImageViewCreateInfo ivci{};
    ivci.sType = VK_STRUCTURE_TYPE_IMAGE_VIEW_CREATE_INFO;
    ivci.image = color_image_;
    ivci.viewType = VK_IMAGE_VIEW_TYPE_2D;
    ivci.format = kOffscreenFormat;
    ivci.subresourceRange.aspectMask = VK_IMAGE_ASPECT_COLOR_BIT;
    ivci.subresourceRange.levelCount = 1;
    ivci.subresourceRange.layerCount = 1;

    if (vkCreateImageView(dev, &ivci, nullptr, &color_view_) != VK_SUCCESS) {
        return false;
    }

    VkSamplerCreateInfo sci{};
    sci.sType = VK_STRUCTURE_TYPE_SAMPLER_CREATE_INFO;
    sci.magFilter = VK_FILTER_LINEAR;
    sci.minFilter = VK_FILTER_LINEAR;
    sci.addressModeU = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeV = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;
    sci.addressModeW = VK_SAMPLER_ADDRESS_MODE_CLAMP_TO_EDGE;

    if (vkCreateSampler(dev, &sci, nullptr, &color_sampler_) != VK_SUCCESS) {
        return false;
    }

    VkFramebufferCreateInfo fbci{};
    fbci.sType = VK_STRUCTURE_TYPE_FRAMEBUFFER_CREATE_INFO;
    fbci.renderPass = render_pass_;
    fbci.attachmentCount = 1;
    fbci.pAttachments = &color_view_;
    fbci.width = width_;
    fbci.height = height_;
    fbci.layers = 1;

    if (vkCreateFramebuffer(dev, &fbci, nullptr, &framebuffer_) != VK_SUCCESS) {
        return false;
    }

    imgui_descriptor_ = ImGui_ImplVulkan_AddTexture(
        color_sampler_,
        color_view_,
        VK_IMAGE_LAYOUT_SHADER_READ_ONLY_OPTIMAL
    );
    return true;
}

void Renderer2D::destroy_offscreen_target() {
    if (!ctx_) return;
    VkDevice dev = ctx_->device();

    if (imgui_descriptor_ != VK_NULL_HANDLE) {
        ImGui_ImplVulkan_RemoveTexture(imgui_descriptor_);
        imgui_descriptor_ = VK_NULL_HANDLE;
    }
    if (framebuffer_ != VK_NULL_HANDLE) {
        vkDestroyFramebuffer(dev, framebuffer_, nullptr);
        framebuffer_ = VK_NULL_HANDLE;
    }
    if (color_sampler_ != VK_NULL_HANDLE) {
        vkDestroySampler(dev, color_sampler_, nullptr);
        color_sampler_ = VK_NULL_HANDLE;
    }
    if (color_view_ != VK_NULL_HANDLE) {
        vkDestroyImageView(dev, color_view_, nullptr);
        color_view_ = VK_NULL_HANDLE;
    }
    if (color_image_ != VK_NULL_HANDLE) {
        vkDestroyImage(dev, color_image_, nullptr);
        color_image_ = VK_NULL_HANDLE;
    }
    if (color_memory_ != VK_NULL_HANDLE) {
        vkFreeMemory(dev, color_memory_, nullptr);
        color_memory_ = VK_NULL_HANDLE;
    }
}

void Renderer2D::push_quad(Vec2 center, Vec2 size, float rotation_deg, const Color& color) {
    if (vertices_.size() + 6 > kMaxVertices) return;

    const float hw = size.x * 0.5f;
    const float hh = size.y * 0.5f;
    const float rad = rotation_deg * 3.14159265358979323846f / 180.0f;
    const float c = std::cos(rad);
    const float s = std::sin(rad);

    auto xf = [&](float lx, float ly) -> Vertex2D {
        return Vertex2D{
            center.x + (lx * c - ly * s),
            center.y + (lx * s + ly * c),
            color.r, color.g, color.b, color.a
        };
    };

    Vertex2D tl = xf(-hw, -hh);
    Vertex2D tr = xf( hw, -hh);
    Vertex2D br = xf( hw,  hh);
    Vertex2D bl = xf(-hw,  hh);

    vertices_.push_back(tl);
    vertices_.push_back(tr);
    vertices_.push_back(br);
    vertices_.push_back(tl);
    vertices_.push_back(br);
    vertices_.push_back(bl);
}

void Renderer2D::push_outline(Vec2 center, Vec2 size, float rotation_deg, float t, const Color& color) {
    const float rad = rotation_deg * 3.14159265358979323846f / 180.0f;
    const float c = std::cos(rad);
    const float s = std::sin(rad);
    auto offset = [&](float lx, float ly) -> Vec2 {
        return { center.x + lx * c - ly * s, center.y + lx * s + ly * c };
    };

    const float hw = size.x * 0.5f;
    const float hh = size.y * 0.5f;
    push_quad(offset(0.0f, -hh), {size.x + t, t}, rotation_deg, color);
    push_quad(offset(0.0f,  hh), {size.x + t, t}, rotation_deg, color);
    push_quad(offset(-hw, 0.0f), {t, size.y + t}, rotation_deg, color);
    push_quad(offset( hw, 0.0f), {t, size.y + t}, rotation_deg, color);
}

void Renderer2D::render_scene(
    VkCommandBuffer cmd,
    const Scene& scene,
    NodeId selected_node,
    bool show_grid
) {
    if (!ctx_ || framebuffer_ == VK_NULL_HANDLE) return;

    vertices_.clear();

    // Find active Camera2D (or default origin camera)
    Vec2 cam_pos{0.0f, 0.0f};
    float cam_zoom = 1.0f;
    for (NodeId id : scene.traverse_dfs()) {
        const Node* n = scene.find(id);
        if (n && n->visible && n->kind == NodeKind::Camera2D) {
            cam_pos = scene.world_transform(id).position;
            cam_zoom = n->zoom > 0.05f ? n->zoom : 0.05f;
            break;
        }
    }

    const float half_w = (static_cast<float>(width_) * 0.5f) / cam_zoom;
    const float half_h = (static_cast<float>(height_) * 0.5f) / cam_zoom;

    // Optional studio grid
    if (show_grid) {
        const float step = 64.0f;
        const Color grid_col{0.19f, 0.22f, 0.27f, 0.7f};
        const Color axis_x{0.65f, 0.24f, 0.26f, 0.85f};
        const Color axis_y{0.24f, 0.65f, 0.36f, 0.85f};

        const float min_x = std::floor((cam_pos.x - half_w) / step) * step;
        const float max_x = cam_pos.x + half_w;
        const float min_y = std::floor((cam_pos.y - half_h) / step) * step;
        const float max_y = cam_pos.y + half_h;

        for (float x = min_x; x <= max_x; x += step) {
            bool is_axis = std::fabs(x) < 0.01f;
            push_quad({x, cam_pos.y}, {is_axis ? 2.0f : 1.0f, half_h * 2.0f}, 0.0f, is_axis ? axis_y : grid_col);
        }
        for (float y = min_y; y <= max_y; y += step) {
            bool is_axis = std::fabs(y) < 0.01f;
            push_quad({cam_pos.x, y}, {half_w * 2.0f, is_axis ? 2.0f : 1.0f}, 0.0f, is_axis ? axis_x : grid_col);
        }
    }

    // Draw all visible Rect2D nodes in Scene Tree order
    for (NodeId id : scene.traverse_dfs()) {
        const Node* n = scene.find(id);
        if (!n || !n->visible) continue;

        if (n->kind == NodeKind::Rect2D) {
            Transform2D wt = scene.world_transform(id);
            Vec2 scaled_size{ n->size.x * wt.scale.x, n->size.y * wt.scale.y };
            push_quad(wt.position, scaled_size, wt.rotation_deg, n->color);

            if (id == selected_node) {
                push_outline(wt.position, scaled_size, wt.rotation_deg, 2.5f, {1.0f, 0.85f, 0.25f, 1.0f});
            }
        }
    }

    if (!vertices_.empty() && vertex_mapped_) {
        std::memcpy(vertex_mapped_, vertices_.data(), vertices_.size() * sizeof(Vertex2D));
    }

    VkRenderPassBeginInfo rp{};
    rp.sType = VK_STRUCTURE_TYPE_RENDER_PASS_BEGIN_INFO;
    rp.renderPass = render_pass_;
    rp.framebuffer = framebuffer_;
    rp.renderArea.extent = { width_, height_ };
    VkClearValue clear{};
    clear.color = {{0.11f, 0.13f, 0.17f, 1.0f}};
    rp.clearValueCount = 1;
    rp.pClearValues = &clear;

    vkCmdBeginRenderPass(cmd, &rp, VK_SUBPASS_CONTENTS_INLINE);

    VkViewport viewport{};
    viewport.width = static_cast<float>(width_);
    viewport.height = static_cast<float>(height_);
    viewport.minDepth = 0.0f;
    viewport.maxDepth = 1.0f;
    vkCmdSetViewport(cmd, 0, 1, &viewport);

    VkRect2D scissor{{0, 0}, {width_, height_}};
    vkCmdSetScissor(cmd, 0, 1, &scissor);

    if (!vertices_.empty()) {
        vkCmdBindPipeline(cmd, VK_PIPELINE_BIND_POINT_GRAPHICS, pipeline_);

        Mat4 view_proj = Mat4::ortho_vulkan(
            cam_pos.x - half_w,
            cam_pos.x + half_w,
            cam_pos.y + half_h,
            cam_pos.y - half_h
        );
        vkCmdPushConstants(cmd, pipeline_layout_, VK_SHADER_STAGE_VERTEX_BIT, 0, sizeof(Mat4), &view_proj);

        VkDeviceSize offset = 0;
        vkCmdBindVertexBuffers(cmd, 0, 1, &vertex_buffer_, &offset);
        vkCmdDraw(cmd, static_cast<uint32_t>(vertices_.size()), 1, 0, 0);
    }

    vkCmdEndRenderPass(cmd);
}

} // namespace just

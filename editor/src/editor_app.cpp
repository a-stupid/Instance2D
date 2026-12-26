#include "editor_app.hpp"
#include "just/core/log.hpp"

#include <imgui.h>
#include <imgui_impl_sdl3.h>
#include <imgui_impl_vulkan.h>

#include <algorithm>
#include <cstdio>
#include <cstring>

namespace just {

namespace {

int input_text_string_callback(ImGuiInputTextCallbackData* data) {
    if (data->EventFlag == ImGuiInputTextFlags_CallbackResize) {
        auto* str = static_cast<std::string*>(data->UserData);
        str->resize(static_cast<size_t>(data->BufTextLen));
        data->Buf = str->data();
    }
    return 0;
}

bool input_text_std_string(const char* label, std::string& str) {
    return ImGui::InputText(
        label,
        str.data(),
        str.capacity() + 1,
        ImGuiInputTextFlags_CallbackResize,
        input_text_string_callback,
        &str
    );
}

bool input_text_multiline_std_string(const char* label, std::string& str, const ImVec2& size) {
    return ImGui::InputTextMultiline(
        label,
        str.data(),
        str.capacity() + 1,
        size,
        ImGuiInputTextFlags_AllowTabInput | ImGuiInputTextFlags_CallbackResize,
        input_text_string_callback,
        &str
    );
}

} // namespace

EditorApp::~EditorApp() {
    shutdown();
}

bool EditorApp::init() {
    if (!SDL_Init(SDL_INIT_VIDEO | SDL_INIT_GAMEPAD)) {
        std::fprintf(stderr, "SDL_Init failed: %s\n", SDL_GetError());
        return false;
    }

    window_ = SDL_CreateWindow(
        "JustStudio — 2D Engine & Editor (Vulkan + JustScript)",
        1440,
        900,
        SDL_WINDOW_VULKAN | SDL_WINDOW_RESIZABLE | SDL_WINDOW_HIGH_PIXEL_DENSITY
    );
    if (!window_) {
        std::fprintf(stderr, "SDL_CreateWindow failed: %s\n", SDL_GetError());
        return false;
    }

    if (!vk_.init(window_)) {
        return false;
    }

    // Dear ImGui context (with Docking enabled)
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.ConfigFlags |= ImGuiConfigFlags_DockingEnable;

    apply_studio_theme();

    ImGui_ImplSDL3_InitForVulkan(window_);

    ImGui_ImplVulkan_InitInfo init_info{};
    init_info.Instance = vk_.instance();
    init_info.PhysicalDevice = vk_.physical_device();
    init_info.Device = vk_.device();
    init_info.QueueFamily = vk_.queue_family();
    init_info.Queue = vk_.queue();
    init_info.DescriptorPool = vk_.descriptor_pool();
    init_info.PipelineInfoMain.RenderPass = vk_.main_window_data()->RenderPass;
    init_info.PipelineInfoMain.Subpass = 0;
    init_info.PipelineInfoMain.MSAASamples = VK_SAMPLE_COUNT_1_BIT;
    init_info.MinImageCount = vk_.min_image_count();
    init_info.ImageCount = vk_.main_window_data()->ImageCount;
    ImGui_ImplVulkan_Init(&init_info);

    if (!renderer_.init(vk_, desired_vp_w_, desired_vp_h_)) {
        return false;
    }

    scene_.reset_demo_scene();
    if (Node* player = scene_.find_by_name("Player")) {
        selected_node_ = player->id;
    } else {
        selected_node_ = scene_.root_id();
    }

    ConsoleLog::instance().info(std::string("JustStudio initialized | JustScript v") + just_version());
    ConsoleLog::instance().info("Press Play to run attached JustScript behaviors.");
    return true;
}

void EditorApp::shutdown() {
    scripts_.stop();
    if (vk_.device() != VK_NULL_HANDLE) {
        vk_.wait_idle();
        renderer_.shutdown();
        ImGui_ImplVulkan_Shutdown();
        ImGui_ImplSDL3_Shutdown();
        ImGui::DestroyContext();
        vk_.shutdown();
    }
    if (window_) {
        SDL_DestroyWindow(window_);
        window_ = nullptr;
    }
    SDL_Quit();
}

void EditorApp::apply_studio_theme() {
    ImGui::StyleColorsDark();
    ImGuiStyle& style = ImGui::GetStyle();
    style.WindowRounding = 4.0f;
    style.FrameRounding = 3.0f;
    style.TabRounding = 4.0f;
    style.ScrollbarRounding = 4.0f;
    style.WindowPadding = ImVec2(8.0f, 8.0f);
    style.FramePadding = ImVec2(6.0f, 4.0f);

    ImVec4* c = style.Colors;
    c[ImGuiCol_WindowBg]      = ImVec4(0.11f, 0.12f, 0.15f, 1.00f);
    c[ImGuiCol_Header]        = ImVec4(0.20f, 0.24f, 0.31f, 1.00f);
    c[ImGuiCol_HeaderHovered] = ImVec4(0.26f, 0.32f, 0.42f, 1.00f);
    c[ImGuiCol_HeaderActive]  = ImVec4(0.22f, 0.48f, 0.78f, 1.00f);
    c[ImGuiCol_Tab]           = ImVec4(0.14f, 0.16f, 0.20f, 1.00f);
    c[ImGuiCol_TabSelected]   = ImVec4(0.20f, 0.36f, 0.56f, 1.00f);
    c[ImGuiCol_TitleBg]       = ImVec4(0.09f, 0.10f, 0.13f, 1.00f);
    c[ImGuiCol_TitleBgActive] = ImVec4(0.13f, 0.16f, 0.22f, 1.00f);
}

void EditorApp::run() {
    Uint64 last_ticks = SDL_GetTicksNS();

    while (running_) {
        SDL_Event ev{};
        while (SDL_PollEvent(&ev)) {
            ImGui_ImplSDL3_ProcessEvent(&ev);
            if (ev.type == SDL_EVENT_QUIT) {
                running_ = false;
            } else if (ev.type == SDL_EVENT_WINDOW_RESIZED || ev.type == SDL_EVENT_WINDOW_PIXEL_SIZE_CHANGED) {
                int w = 0, h = 0;
                SDL_GetWindowSizeInPixels(window_, &w, &h);
                vk_.handle_resize(w, h);
            }
        }

        const Uint64 now = SDL_GetTicksNS();
        const float dt = std::min(static_cast<float>(now - last_ticks) / 1e9f, 0.05f);
        last_ticks = now;

        if (playing_) {
            scripts_.update(scene_, dt);
        }

        if (desired_vp_w_ != renderer_.width() || desired_vp_h_ != renderer_.height()) {
            renderer_.resize(desired_vp_w_, desired_vp_h_);
        }

        ImGui_ImplVulkan_NewFrame();
        ImGui_ImplSDL3_NewFrame();
        ImGui::NewFrame();

        draw_ui();

        ImGui::Render();
        ImDrawData* draw_data = ImGui::GetDrawData();
        if (draw_data->DisplaySize.x <= 0.0f || draw_data->DisplaySize.y <= 0.0f) {
            continue;
        }

        VkCommandBuffer cmd = VK_NULL_HANDLE;
        uint32_t image_index = 0;
        if (vk_.begin_frame(cmd, image_index)) {
            renderer_.render_scene(cmd, scene_, playing_ ? kInvalidNodeId : selected_node_, show_grid_);
            vk_.end_frame_and_present(cmd, image_index, draw_data);
        }
    }
}

void EditorApp::enter_play_mode() {
    if (playing_) return;
    edit_snapshot_ = scene_.clone();
    playing_ = true;
    ConsoleLog::instance().info("--- Entering Play Mode ---");
    scripts_.start_scene(scene_);
}

void EditorApp::exit_play_mode() {
    if (!playing_) return;
    scripts_.stop();
    scene_ = edit_snapshot_.clone();
    playing_ = false;
    script_edit_node_ = kInvalidNodeId;
    ConsoleLog::instance().info("--- Stopped Play Mode (Scene restored) ---");
}

void EditorApp::draw_ui() {
    ImGui::DockSpaceOverViewport(0, ImGui::GetMainViewport());

    draw_menu_and_toolbar();
    draw_hierarchy_panel();
    draw_viewport_panel();
    draw_inspector_panel();
    draw_script_editor_panel();
    draw_console_panel();
}

void EditorApp::draw_menu_and_toolbar() {
    if (ImGui::BeginMainMenuBar()) {
        if (ImGui::BeginMenu("File")) {
            if (ImGui::MenuItem("Reset Demo Scene", nullptr, false, !playing_)) {
                scene_.reset_demo_scene();
                selected_node_ = scene_.root_id();
                script_edit_node_ = kInvalidNodeId;
            }
            if (ImGui::MenuItem("Exit")) {
                running_ = false;
            }
            ImGui::EndMenu();
        }
        if (ImGui::BeginMenu("Scene")) {
            if (ImGui::MenuItem("Add Node2D", nullptr, false, !playing_)) {
                Node* n = scene_.create_node("Node2D", NodeKind::Node2D, selected_node_);
                selected_node_ = n->id;
            }
            if (ImGui::MenuItem("Add Rect2D", nullptr, false, !playing_)) {
                Node* n = scene_.create_node("Rect2D", NodeKind::Rect2D, selected_node_);
                selected_node_ = n->id;
            }
            if (ImGui::MenuItem("Add Camera2D", nullptr, false, !playing_)) {
                Node* n = scene_.create_node("Camera2D", NodeKind::Camera2D, selected_node_);
                selected_node_ = n->id;
            }
            ImGui::EndMenu();
        }

        ImGui::Separator();

        if (!playing_) {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.56f, 0.28f, 1.0f));
            if (ImGui::SmallButton("  Play  ")) {
                enter_play_mode();
            }
            ImGui::PopStyleColor();
        } else {
            ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.72f, 0.20f, 0.22f, 1.0f));
            if (ImGui::SmallButton("  Stop  ")) {
                exit_play_mode();
            }
            ImGui::PopStyleColor();
        }

        ImGui::SameLine();
        ImGui::Checkbox("Grid", &show_grid_);

        ImGui::SameLine();
        ImGui::TextDisabled("| Mode: %s | Vulkan + JustScript %s",
            playing_ ? "PLAYING" : "EDIT",
            just_version()
        );

        ImGui::EndMainMenuBar();
    }
}

void EditorApp::draw_hierarchy_panel() {
    ImGui::Begin("Scene Tree");

    if (!playing_) {
        if (ImGui::SmallButton("+ Rect2D")) {
            Node* n = scene_.create_node("Rect2D", NodeKind::Rect2D, selected_node_);
            selected_node_ = n->id;
        }
        ImGui::SameLine();
        if (ImGui::SmallButton("+ Node2D")) {
            Node* n = scene_.create_node("Node2D", NodeKind::Node2D, selected_node_);
            selected_node_ = n->id;
        }
        ImGui::SameLine();
        if (selected_node_ != scene_.root_id() && ImGui::SmallButton("Delete")) {
            Node* cur = scene_.find(selected_node_);
            NodeId parent = cur ? cur->parent : scene_.root_id();
            scene_.destroy_node(selected_node_);
            selected_node_ = parent;
        }
        ImGui::Separator();
    }

    draw_hierarchy_node(scene_.root_id());
    ImGui::End();
}

void EditorApp::draw_hierarchy_node(NodeId id) {
    Node* node = scene_.find(id);
    if (!node) return;

    ImGuiTreeNodeFlags flags = ImGuiTreeNodeFlags_OpenOnArrow | ImGuiTreeNodeFlags_DefaultOpen | ImGuiTreeNodeFlags_SpanAvailWidth;
    if (node->children.empty()) {
        flags |= ImGuiTreeNodeFlags_Leaf;
    }
    if (selected_node_ == id) {
        flags |= ImGuiTreeNodeFlags_Selected;
    }

    std::string label = node->name + "  [" + node_kind_name(node->kind) + "]";
    if (!node->script_source.empty()) {
        label += " *";
    }

    bool opened = ImGui::TreeNodeEx(reinterpret_cast<void*>(static_cast<uintptr_t>(id)), flags, "%s", label.c_str());
    if (ImGui::IsItemClicked()) {
        selected_node_ = id;
    }

    if (opened) {
        for (NodeId child : node->children) {
            draw_hierarchy_node(child);
        }
        ImGui::TreePop();
    }
}

void EditorApp::draw_viewport_panel() {
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(0, 0));
    ImGui::Begin("2D Viewport");

    ImVec2 avail = ImGui::GetContentRegionAvail();
    if (avail.x > 1.0f && avail.y > 1.0f) {
        desired_vp_w_ = static_cast<uint32_t>(avail.x);
        desired_vp_h_ = static_cast<uint32_t>(avail.y);

        if (renderer_.viewport_texture() != VK_NULL_HANDLE) {
            ImGui::Image(reinterpret_cast<ImTextureID>(renderer_.viewport_texture()), avail);
        }
    }

    ImGui::End();
    ImGui::PopStyleVar();
}

void EditorApp::draw_inspector_panel() {
    ImGui::Begin("Inspector");

    Node* node = scene_.find(selected_node_);
    if (!node) {
        ImGui::TextDisabled("Select a node in Scene Tree.");
        ImGui::End();
        return;
    }

    ImGui::Text("Type: %s (ID %llu)", node_kind_name(node->kind), static_cast<unsigned long long>(node->id));
    ImGui::Separator();

    input_text_std_string("Name", node->name);
    ImGui::Checkbox("Visible", &node->visible);

    if (ImGui::CollapsingHeader("Transform2D", ImGuiTreeNodeFlags_DefaultOpen)) {
        ImGui::DragFloat2("Position", &node->transform.position.x, 1.0f);
        ImGui::DragFloat("Rotation", &node->transform.rotation_deg, 0.5f);
        ImGui::DragFloat2("Scale", &node->transform.scale.x, 0.05f);
    }

    if (node->kind == NodeKind::Rect2D) {
        if (ImGui::CollapsingHeader("Rect2D", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::DragFloat2("Size", &node->size.x, 1.0f, 1.0f, 4096.0f);
            ImGui::ColorEdit4("Color", &node->color.r);
        }
    } else if (node->kind == NodeKind::Camera2D) {
        if (ImGui::CollapsingHeader("Camera2D", ImGuiTreeNodeFlags_DefaultOpen)) {
            ImGui::DragFloat("Zoom", &node->zoom, 0.05f, 0.1f, 10.0f);
        }
    }

    ImGui::End();
}

void EditorApp::draw_script_editor_panel() {
    ImGui::Begin("JustScript Editor");

    Node* node = scene_.find(selected_node_);
    if (!node) {
        ImGui::TextDisabled("Select a node to attach or edit a JustScript.");
        ImGui::End();
        return;
    }

    if (script_edit_node_ != node->id) {
        script_edit_node_ = node->id;
        script_buffer_ = node->script_source;
        diagnostics_ = ScriptEngine::analyze(script_buffer_, node->name + ".jus");
    }

    ImGui::Text("Node: %s", node->name.c_str());
    ImGui::SameLine();
    if (ImGui::SmallButton("Insert Template")) {
        script_buffer_ =
R"(function on_ready(self) {
    print("Hello from " .. self:get_name())
}

function on_update(self, dt) {
    self:set_rotation(self:get_rotation() + 60 * dt)
}
)";
        node->script_source = script_buffer_;
        diagnostics_ = ScriptEngine::analyze(script_buffer_, node->name + ".jus");
    }
    ImGui::SameLine();
    if (ImGui::SmallButton("Clear Script")) {
        script_buffer_.clear();
        node->script_source.clear();
        diagnostics_.clear();
    }

    const float diag_height = 78.0f;
    ImVec2 avail = ImGui::GetContentRegionAvail();
    ImVec2 editor_size(avail.x, std::max(120.0f, avail.y - diag_height));

    if (input_text_multiline_std_string("##script_source", script_buffer_, editor_size)) {
        node->script_source = script_buffer_;
        diagnostics_ = ScriptEngine::analyze(script_buffer_, node->name + ".jus");
    }

    ImGui::Separator();
    ImGui::BeginChild("Diagnostics", ImVec2(0, 0), false);
    if (diagnostics_.empty()) {
        ImGui::TextColored(ImVec4(0.35f, 0.85f, 0.45f, 1.0f), "Analyzer: No issues");
    } else {
        for (const auto& d : diagnostics_) {
            ImVec4 col = d.is_error ? ImVec4(0.95f, 0.35f, 0.35f, 1.0f) : ImVec4(0.95f, 0.80f, 0.30f, 1.0f);
            ImGui::TextColored(col, "Line %d: %s", d.line, d.message.c_str());
        }
    }
    ImGui::EndChild();

    ImGui::End();
}

void EditorApp::draw_console_panel() {
    ImGui::Begin("Console");
    if (ImGui::SmallButton("Clear")) {
        ConsoleLog::instance().clear();
    }
    ImGui::Separator();

    ImGui::BeginChild("ConsoleScroll", ImVec2(0, 0), false, ImGuiWindowFlags_HorizontalScrollbar);
    for (const auto& entry : ConsoleLog::instance().entries()) {
        ImVec4 col(0.85f, 0.87f, 0.90f, 1.0f);
        switch (entry.level) {
            case LogLevel::Info:   col = ImVec4(0.75f, 0.82f, 0.92f, 1.0f); break;
            case LogLevel::Warn:   col = ImVec4(0.95f, 0.80f, 0.30f, 1.0f); break;
            case LogLevel::Error:  col = ImVec4(0.95f, 0.35f, 0.35f, 1.0f); break;
            case LogLevel::Script: col = ImVec4(0.45f, 0.92f, 0.65f, 1.0f); break;
        }
        ImGui::TextColored(col, "%s", entry.message.c_str());
    }
    if (ImGui::GetScrollY() >= ImGui::GetScrollMaxY()) {
        ImGui::SetScrollHereY(1.0f);
    }
    ImGui::EndChild();
    ImGui::End();
}

} // namespace just

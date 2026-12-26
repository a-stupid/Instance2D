#pragma once

#include "just/render/renderer2d.hpp"
#include "just/render/vulkan_context.hpp"
#include "just/scene/scene.hpp"
#include "just/scripting/script_engine.hpp"

#include <SDL3/SDL.h>

#include <string>
#include <vector>

namespace just {

class EditorApp {
public:
    EditorApp() = default;
    ~EditorApp();

    bool init();
    void run();
    void shutdown();

private:
    void apply_studio_theme();
    void draw_ui();
    void draw_menu_and_toolbar();
    void draw_hierarchy_panel();
    void draw_hierarchy_node(NodeId id);
    void draw_viewport_panel();
    void draw_inspector_panel();
    void draw_script_editor_panel();
    void draw_console_panel();

    void enter_play_mode();
    void exit_play_mode();

    SDL_Window* window_ = nullptr;
    VulkanContext vk_;
    Renderer2D renderer_;

    Scene scene_;
    Scene edit_snapshot_;
    ScriptEngine scripts_;

    NodeId selected_node_ = kInvalidNodeId;
    bool playing_ = false;
    bool show_grid_ = true;
    bool running_ = true;

    uint32_t desired_vp_w_ = 800;
    uint32_t desired_vp_h_ = 500;

    // Script editor state & cached diagnostics
    NodeId script_edit_node_ = kInvalidNodeId;
    std::string script_buffer_;
    std::vector<ScriptDiagnostic> diagnostics_;
};

} // namespace just

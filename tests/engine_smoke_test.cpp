#include "just/core/log.hpp"
#include "just/scene/scene.hpp"
#include "just/scripting/script_engine.hpp"

#include <cassert>
#include <cmath>
#include <iostream>

int main() {
    just::Scene scene;
    scene.reset_demo_scene();

    just::Node* player = scene.find_by_name("Player");
    assert(player != nullptr);

    just::Node* child = scene.find_child_by_name(player->id, "ChildBadge");
    assert(child != nullptr);

    // Verify JustScript live analyzer on Player's default script
    auto diags = just::ScriptEngine::analyze(player->script_source, "Player.jus");
    for (const auto& d : diags) {
        std::cerr << "Unexpected diagnostic line " << d.line << ": " << d.message << "\n";
    }
    assert(diags.empty());

    // Start Play mode and step simulation
    just::ScriptEngine scripts;
    scripts.start_scene(scene);
    scripts.update(scene, 0.5f);

    // Player should have moved and rotated from (0,0) and 0 deg
    assert(std::fabs(player->transform.rotation_deg - 22.5f) < 0.01f);
    assert(std::fabs(player->transform.position.x) > 1.0f);

    // Child world transform should inherit parent's position + rotation
    just::Transform2D child_world = scene.world_transform(child->id);
    assert(std::fabs(child_world.rotation_deg - 22.5f) < 0.01f);

    // Verify on_ready print reached ConsoleLog
    bool saw_ready = false;
    for (const auto& e : just::ConsoleLog::instance().entries()) {
        if (e.level == just::LogLevel::Script && e.message.find("Player ready: Player") != std::string::npos) {
            saw_ready = true;
        }
    }
    assert(saw_ready);

    scripts.stop();
    std::cout << "[PASS] JustStudio engine + Scene Tree + JustScript VM smoke test passed!\n";
    return 0;
}

#pragma once

#include "just/core/types.hpp"
#include "just/scene/scene.hpp"

#include <justscript.h>

#include <string>
#include <unordered_map>
#include <vector>

namespace just {

struct ScriptDiagnostic {
    bool is_error = true;
    int line = 1;
    std::string message;
};

struct NodeHandle {
    Scene* scene = nullptr;
    NodeId id = kInvalidNodeId;
};

struct VMHostContext {
    Scene* scene = nullptr;
    JustUserdataTypeId node_type = JUST_USERDATA_TYPE_INVALID;
    std::string node_name;
};

class ScriptEngine {
public:
    ScriptEngine() = default;
    ~ScriptEngine();

    ScriptEngine(const ScriptEngine&) = delete;
    ScriptEngine& operator=(const ScriptEngine&) = delete;

    // Initializes a sandboxed JustScript VM for every node that has script_source
    // and invokes `on_ready(self)` if defined.
    void start_scene(Scene& scene);

    // Steps `on_update(self, dt)` for all active scripted nodes.
    void update(Scene& scene, float dt);

    // Tears down all script VMs cleanly.
    void stop();

    bool is_running() const { return running_; }

    // Runs JustScript's embedded static analyzer for live diagnostics in the Studio editor.
    static std::vector<ScriptDiagnostic> analyze(const std::string& source, const std::string& name = "script.jus");

private:
    struct NodeScriptInstance {
        NodeId node_id = kInvalidNodeId;
        JustVM* vm = nullptr;
        JustUserdataTypeId node_type = JUST_USERDATA_TYPE_INVALID;
        JustRef self_ref = JUST_REF_NONE;
        JustRef on_update_ref = JUST_REF_NONE;
    };

    void register_engine_api(NodeScriptInstance& inst, VMHostContext* host_ctx);

    bool running_ = false;
    std::vector<NodeScriptInstance> instances_;
    std::vector<std::unique_ptr<VMHostContext>> host_contexts_;
};

} // namespace just

#include "just/scripting/script_engine.hpp"
#include "just/core/log.hpp"

#include <cstring>

namespace just {

namespace {

void node_handle_destructor(void* ptr) {
    delete static_cast<NodeHandle*>(ptr);
}

Node* resolve_node(JustCallContext* ctx, int arg_idx) {
    auto* host = static_cast<VMHostContext*>(just_get_userdata(ctx->vm));
    if (!host || !host->scene) {
        return nullptr;
    }
    auto* handle = static_cast<NodeHandle*>(just_check_userdata(ctx, arg_idx, host->node_type));
    if (!handle || !handle->scene) {
        return nullptr;
    }
    return handle->scene->find(handle->id);
}

JustValue make_node_userdata(JustVM* vm, Scene* scene, NodeId id) {
    auto* host = static_cast<VMHostContext*>(just_get_userdata(vm));
    if (!host || !scene || id == kInvalidNodeId) {
        return just_nil();
    }
    auto* handle = new NodeHandle{scene, id};
    return just_new_userdata(vm, host->node_type, handle);
}

JustStatus node_get_name(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_nil());
    return just_ok(ctx, just_str(ctx->vm, n->name.c_str()));
}

JustStatus node_set_name(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_nil());
    n->name = just_arg_opt_str(ctx, 1, n->name.c_str());
    return just_ok(ctx, just_nil());
}

JustStatus node_get_x(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_num(0.0));
    return just_ok(ctx, just_num(static_cast<double>(n->transform.position.x)));
}

JustStatus node_get_y(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_num(0.0));
    return just_ok(ctx, just_num(static_cast<double>(n->transform.position.y)));
}

JustStatus node_set_position(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_nil());
    n->transform.position.x = static_cast<float>(just_arg_opt_num(ctx, 1, n->transform.position.x));
    n->transform.position.y = static_cast<float>(just_arg_opt_num(ctx, 2, n->transform.position.y));
    return just_ok(ctx, just_nil());
}

JustStatus node_translate(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_nil());
    n->transform.position.x += static_cast<float>(just_arg_opt_num(ctx, 1, 0.0));
    n->transform.position.y += static_cast<float>(just_arg_opt_num(ctx, 2, 0.0));
    return just_ok(ctx, just_nil());
}

JustStatus node_get_rotation(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_num(0.0));
    return just_ok(ctx, just_num(static_cast<double>(n->transform.rotation_deg)));
}

JustStatus node_set_rotation(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_nil());
    n->transform.rotation_deg = static_cast<float>(just_arg_opt_num(ctx, 1, n->transform.rotation_deg));
    return just_ok(ctx, just_nil());
}

JustStatus node_set_scale(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_nil());
    n->transform.scale.x = static_cast<float>(just_arg_opt_num(ctx, 1, n->transform.scale.x));
    n->transform.scale.y = static_cast<float>(just_arg_opt_num(ctx, 2, n->transform.scale.y));
    return just_ok(ctx, just_nil());
}

JustStatus node_set_color(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_nil());
    n->color.r = static_cast<float>(just_arg_opt_num(ctx, 1, n->color.r));
    n->color.g = static_cast<float>(just_arg_opt_num(ctx, 2, n->color.g));
    n->color.b = static_cast<float>(just_arg_opt_num(ctx, 3, n->color.b));
    n->color.a = static_cast<float>(just_arg_opt_num(ctx, 4, n->color.a));
    return just_ok(ctx, just_nil());
}

JustStatus node_set_visible(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_nil());
    n->visible = just_as_bool(just_arg(ctx, 1));
    return just_ok(ctx, just_nil());
}

JustStatus node_find_child(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    auto* host = static_cast<VMHostContext*>(just_get_userdata(ctx->vm));
    if (!n || !host || !host->scene) return just_ok(ctx, just_nil());
    const char* name = just_arg_opt_str(ctx, 1, "");
    Node* child = host->scene->find_child_by_name(n->id, name);
    if (!child) return just_ok(ctx, just_nil());
    return just_ok(ctx, make_node_userdata(ctx->vm, host->scene, child->id));
}

JustStatus node_tostring(JustCallContext* ctx) {
    Node* n = resolve_node(ctx, 0);
    if (!n) return just_ok(ctx, just_str(ctx->vm, "Node(destroyed)"));
    std::string label = std::string(node_kind_name(n->kind)) + "(" + n->name + ")";
    return just_ok(ctx, just_str(ctx->vm, label.c_str()));
}

JustStatus scene_find_fn(JustCallContext* ctx) {
    auto* host = static_cast<VMHostContext*>(just_get_userdata(ctx->vm));
    if (!host || !host->scene) return just_ok(ctx, just_nil());
    const char* name = just_arg_opt_str(ctx, 0, "");
    Node* target = host->scene->find_by_name(name);
    if (!target) return just_ok(ctx, just_nil());
    return just_ok(ctx, make_node_userdata(ctx->vm, host->scene, target->id));
}

void on_script_print(void* userdata, const char* text, size_t len) {
    auto* host = static_cast<VMHostContext*>(userdata);
    std::string msg(text, len);
    while (!msg.empty() && (msg.back() == '\n' || msg.back() == '\r')) {
        msg.pop_back();
    }
    std::string prefix = host ? ("[" + host->node_name + "] ") : "[Script] ";
    ConsoleLog::instance().script(prefix + msg);
}

} // namespace

ScriptEngine::~ScriptEngine() {
    stop();
}

void ScriptEngine::register_engine_api(NodeScriptInstance& inst, VMHostContext* host_ctx) {
    static const JustMethodDef kNodeMethods[] = {
        {"get_name",     node_get_name},
        {"set_name",     node_set_name},
        {"get_x",        node_get_x},
        {"get_y",        node_get_y},
        {"set_position", node_set_position},
        {"translate",    node_translate},
        {"get_rotation", node_get_rotation},
        {"set_rotation", node_set_rotation},
        {"set_scale",    node_set_scale},
        {"set_color",    node_set_color},
        {"set_visible",  node_set_visible},
        {"find_child",   node_find_child},
        {nullptr,        nullptr},
    };

    static const JustMethodDef kNodeMetamethods[] = {
        {"__tostring", node_tostring},
        {nullptr,      nullptr},
    };

    static const JustUserdataType kNodeTypeDef = {
        "Node",
        node_handle_destructor,
        kNodeMethods,
        kNodeMetamethods,
    };

    inst.node_type = just_register_type(inst.vm, &kNodeTypeDef);
    host_ctx->node_type = inst.node_type;

    // Expose `scene` helper table with `scene.find(name)`
    JustValue scene_tbl = just_table(inst.vm);
    just_table_set(inst.vm, scene_tbl, "find", just_new_fn(inst.vm, "scene.find", scene_find_fn));
    just_set_global(inst.vm, "scene", scene_tbl);
}

void ScriptEngine::start_scene(Scene& scene) {
    stop();
    running_ = true;

    for (NodeId id : scene.traverse_dfs()) {
        Node* node = scene.find(id);
        if (!node || node->script_source.empty()) {
            continue;
        }

        auto host_ctx = std::make_unique<VMHostContext>();
        host_ctx->scene = &scene;
        host_ctx->node_name = node->name;

        JustVMConfig cfg = just_config_default();
        cfg.allow_io = false;
        cfg.allow_os_env = false;
        cfg.max_instructions = 2'000'000;
        cfg.timeout_seconds = 0.25;
        cfg.on_print = on_script_print;
        cfg.userdata = host_ctx.get();

        JustVM* vm = just_open(&cfg);
        if (!vm) {
            ConsoleLog::instance().error("Failed to create JustScript VM for node '" + node->name + "'");
            continue;
        }

        NodeScriptInstance inst{};
        inst.node_id = node->id;
        inst.vm = vm;
        register_engine_api(inst, host_ctx.get());

        // Evaluate node's script source
        std::string chunk_name = node->name + ".jus";
        JustCallResult res = just_eval_named(vm, node->script_source.c_str(), chunk_name.c_str());
        if (!res.ok) {
            ConsoleLog::instance().error(
                "[" + node->name + "] Script error: " + (res.error ? res.error : "unknown error")
            );
            just_close(vm);
            continue;
        }

        // Pin `self` userdata
        JustValue self_val = make_node_userdata(vm, &scene, node->id);
        inst.self_ref = just_ref(vm, self_val);

        // Call `on_ready(self)` if defined
        JustValue on_ready = just_get_global(vm, "on_ready");
        if (just_is_func(on_ready)) {
            JustValue argv[1] = { self_val };
            JustCallResult r = just_call(vm, on_ready, 1, argv);
            if (!r.ok) {
                ConsoleLog::instance().error(
                    "[" + node->name + "] on_ready error: " + (r.error ? r.error : "unknown error")
                );
            }
        }

        // Cache `on_update` callback if defined
        JustValue on_update = just_get_global(vm, "on_update");
        if (just_is_func(on_update)) {
            inst.on_update_ref = just_ref(vm, on_update);
        }

        instances_.push_back(inst);
        host_contexts_.push_back(std::move(host_ctx));
    }
}

void ScriptEngine::update(Scene& scene, float dt) {
    if (!running_) {
        return;
    }

    for (size_t i = 0; i < instances_.size(); ++i) {
        NodeScriptInstance& inst = instances_[i];
        if (!inst.vm || inst.on_update_ref == JUST_REF_NONE) {
            continue;
        }
        Node* node = scene.find(inst.node_id);
        if (!node) {
            continue;
        }

        JustValue fn = just_ref_get(inst.vm, inst.on_update_ref);
        JustValue self_val = just_ref_get(inst.vm, inst.self_ref);
        JustValue argv[2] = { self_val, just_num(static_cast<double>(dt)) };

        JustCallResult res = just_call(inst.vm, fn, 2, argv);
        if (!res.ok) {
            ConsoleLog::instance().error(
                "[" + node->name + "] on_update error: " + (res.error ? res.error : "unknown error")
            );
            // Disable further ticks for this broken script until Stop/Play
            just_unref(inst.vm, inst.on_update_ref);
            inst.on_update_ref = JUST_REF_NONE;
        }
    }
}

void ScriptEngine::stop() {
    for (auto& inst : instances_) {
        if (inst.vm) {
            if (inst.self_ref != JUST_REF_NONE) {
                just_unref(inst.vm, inst.self_ref);
            }
            if (inst.on_update_ref != JUST_REF_NONE) {
                just_unref(inst.vm, inst.on_update_ref);
            }
            just_close(inst.vm);
        }
    }
    instances_.clear();
    host_contexts_.clear();
    running_ = false;
}

std::vector<ScriptDiagnostic> ScriptEngine::analyze(const std::string& source, const std::string& name) {
    std::vector<ScriptDiagnostic> out;
    if (source.empty()) {
        return out;
    }

    JustAnalysis* analysis = just_analyze(source.c_str(), name.c_str(), nullptr);
    if (!analysis) {
        return out;
    }

    const size_t count = just_analysis_diag_count(analysis);
    out.reserve(count);
    for (size_t i = 0; i < count; ++i) {
        JustDiagInfo info{};
        if (just_analysis_get_diag(analysis, i, &info)) {
            out.push_back(ScriptDiagnostic{
                info.severity == JUST_DIAG_SEVERITY_ERROR,
                info.line,
                info.message ? info.message : ""
            });
        }
    }

    just_analysis_destroy(analysis);
    return out;
}

} // namespace just

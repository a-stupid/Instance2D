# JustStudio

2D Game Engine & Studio Editor built with **C++20**, **SDL3**, **Vulkan**, **Dear ImGui (Docking)**, and [**JustScript**](https://github.com/a-stupid/JustScript) (via git submodule).

## Architecture

```text
├── CMakeLists.txt
├── external/JustScript/   # Git submodule (C23 scripting VM + static analyzer)
├── shaders/               # Vulkan GLSL 450 shaders (compiled to SPIR-V at build time)
├── engine/                # Static library `just_engine` (Scene Tree, Vulkan 2D Renderer, ScriptEngine)
├── editor/                # Executable `JustStudio` (Dockable Editor UI + Viewport + Script Editor + Console)
└── tests/                 # Headless engine + JustScript integration tests
```

## Features (Phase 1 MVP)

- **Scene Tree (Node / Instance)**: Parent-child 2D transform hierarchy (`Node2D`, `Rect2D`, `Camera2D`) with Play/Stop scene snapshot & restore.
- **Vulkan 2D Offscreen Renderer**: Batched 2D quad renderer compiled from GLSL 450 -> SPIR-V, rendering into an offscreen `VkImage` displayed inside JustStudio's dockable `2D Viewport`.
- **JustScript Integration**:
  - Sandboxed per-node `JustVM` (`max_instructions`, `timeout_seconds`, `on_print` routed to Studio Console).
  - Native `Node` userdata bindings (`self:get_name()`, `self:set_position(x, y)`, `self:translate(dx, dy)`, `self:set_rotation(deg)`, `self:set_scale(sx, sy)`, `self:set_color(r, g, b, a)`, `self:find_child(name)`, and `scene.find(name)`).
  - Live in-editor static analysis powered by `just_analyze()`.

## Build & Run

```bash
git clone --recursive https://github.com/a-stupid/Instance2D.git
cd Instance2D

cmake -B build -G Ninja -DCMAKE_C_COMPILER=clang -DCMAKE_CXX_COMPILER=clang++
cmake --build build -j

# Run headless engine + JustScript test
ctest --test-dir build --output-on-failure

# Launch JustStudio
./build/JustStudio
```

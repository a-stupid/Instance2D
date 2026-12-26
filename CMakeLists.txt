cmake_minimum_required(VERSION 3.24)
project(JustStudio VERSION 0.1.0 LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 20)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_CXX_EXTENSIONS OFF)

set(CMAKE_EXPORT_COMPILE_COMMANDS ON)

include(FetchContent)

# ---------------------------------------------------------------------------
# System dependencies: Vulkan + glslangValidator / glslc
# ---------------------------------------------------------------------------
find_package(Vulkan REQUIRED)

find_program(GLSL_COMPILER NAMES glslc glslangValidator)
if(NOT GLSL_COMPILER)
    message(FATAL_ERROR "Neither glslc nor glslangValidator was found. Install glslang-tools or the Vulkan SDK.")
endif()
message(STATUS "Using GLSL compiler: ${GLSL_COMPILER}")

# ---------------------------------------------------------------------------
# External: JustScript (C23 static library from git submodule)
# ---------------------------------------------------------------------------
set(JUSTSCRIPT_DIR "${CMAKE_CURRENT_SOURCE_DIR}/external/JustScript")

set(JUSTSCRIPT_SRCS
    "${JUSTSCRIPT_DIR}/src/common/memory.c"
    "${JUSTSCRIPT_DIR}/src/common/arena.c"
    "${JUSTSCRIPT_DIR}/src/ast/lexer.c"
    "${JUSTSCRIPT_DIR}/src/ast/ast.c"
    "${JUSTSCRIPT_DIR}/src/ast/parser.c"
    "${JUSTSCRIPT_DIR}/src/ast/parser_expr.c"
    "${JUSTSCRIPT_DIR}/src/bytecode/chunk.c"
    "${JUSTSCRIPT_DIR}/src/compiler/compiler.c"
    "${JUSTSCRIPT_DIR}/src/compiler/compiler_expr.c"
    "${JUSTSCRIPT_DIR}/src/compiler/compiler_stmt.c"
    "${JUSTSCRIPT_DIR}/src/vm/value.c"
    "${JUSTSCRIPT_DIR}/src/vm/table.c"
    "${JUSTSCRIPT_DIR}/src/vm/object.c"
    "${JUSTSCRIPT_DIR}/src/vm/gc.c"
    "${JUSTSCRIPT_DIR}/src/vm/vm.c"
    "${JUSTSCRIPT_DIR}/src/vm/vm_meta.c"
    "${JUSTSCRIPT_DIR}/src/vm/vm_exec.c"
    "${JUSTSCRIPT_DIR}/src/vm/vm_builtins.c"
    "${JUSTSCRIPT_DIR}/src/vm/vm_coroutine.c"
    "${JUSTSCRIPT_DIR}/src/vm/vm_scheduler.c"
    "${JUSTSCRIPT_DIR}/src/require/path_utils.c"
    "${JUSTSCRIPT_DIR}/src/require/resolver.c"
    "${JUSTSCRIPT_DIR}/src/require/require.c"
    "${JUSTSCRIPT_DIR}/src/stdlib/std_math.c"
    "${JUSTSCRIPT_DIR}/src/stdlib/std_string.c"
    "${JUSTSCRIPT_DIR}/src/stdlib/std_table.c"
    "${JUSTSCRIPT_DIR}/src/stdlib/std_io.c"
    "${JUSTSCRIPT_DIR}/src/stdlib/std_os.c"
    "${JUSTSCRIPT_DIR}/src/stdlib/std_json.c"
    "${JUSTSCRIPT_DIR}/src/stdlib/std_coroutine.c"
    "${JUSTSCRIPT_DIR}/src/stdlib/std_task.c"
    "${JUSTSCRIPT_DIR}/src/stdlib/std_debug.c"
    "${JUSTSCRIPT_DIR}/src/tooling/shape.c"
    "${JUSTSCRIPT_DIR}/src/tooling/analyzer.c"
    "${JUSTSCRIPT_DIR}/src/api/justscript.c"
)

add_library(justscript STATIC ${JUSTSCRIPT_SRCS})
set_target_properties(justscript PROPERTIES
    C_STANDARD 23
    C_STANDARD_REQUIRED ON
    C_EXTENSIONS OFF
)
target_include_directories(justscript
    PUBLIC
        "${JUSTSCRIPT_DIR}/include"
    PRIVATE
        "${JUSTSCRIPT_DIR}/src"
        "${JUSTSCRIPT_DIR}/src/common"
        "${JUSTSCRIPT_DIR}/src/ast"
        "${JUSTSCRIPT_DIR}/src/bytecode"
        "${JUSTSCRIPT_DIR}/src/compiler"
        "${JUSTSCRIPT_DIR}/src/vm"
        "${JUSTSCRIPT_DIR}/src/require"
        "${JUSTSCRIPT_DIR}/src/stdlib"
        "${JUSTSCRIPT_DIR}/src/tooling"
        "${JUSTSCRIPT_DIR}/src/cli"
)
if(UNIX)
    target_link_libraries(justscript PUBLIC m)
endif()

# ---------------------------------------------------------------------------
# External: SDL3 (static)
# ---------------------------------------------------------------------------
set(SDL_SHARED OFF CACHE BOOL "" FORCE)
set(SDL_STATIC ON CACHE BOOL "" FORCE)
set(SDL_TEST_LIBRARY OFF CACHE BOOL "" FORCE)
set(SDL_TESTS OFF CACHE BOOL "" FORCE)
set(SDL_EXAMPLES OFF CACHE BOOL "" FORCE)

FetchContent_Declare(
    SDL3
    GIT_REPOSITORY https://github.com/libsdl-org/SDL.git
    GIT_TAG        release-3.2.10
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(SDL3)

# ---------------------------------------------------------------------------
# External: Dear ImGui (docking branch, SDL3 + Vulkan backends)
# ---------------------------------------------------------------------------
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG        docking
    GIT_SHALLOW    TRUE
)
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
    "${imgui_SOURCE_DIR}/imgui.cpp"
    "${imgui_SOURCE_DIR}/imgui_draw.cpp"
    "${imgui_SOURCE_DIR}/imgui_tables.cpp"
    "${imgui_SOURCE_DIR}/imgui_widgets.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_sdl3.cpp"
    "${imgui_SOURCE_DIR}/backends/imgui_impl_vulkan.cpp"
)
target_include_directories(imgui PUBLIC
    "${imgui_SOURCE_DIR}"
    "${imgui_SOURCE_DIR}/backends"
)
target_link_libraries(imgui PUBLIC SDL3::SDL3 Vulkan::Vulkan)

# ---------------------------------------------------------------------------
# Compile Vulkan Shaders (GLSL 450 -> SPIR-V)
# ---------------------------------------------------------------------------
set(SHADER_OUT_DIR "${CMAKE_CURRENT_BINARY_DIR}/shaders")
file(MAKE_DIRECTORY "${SHADER_OUT_DIR}")

function(compile_shader SHADER_SRC SHADER_OUT)
    get_filename_component(COMPILER_NAME "${GLSL_COMPILER}" NAME)
    if(COMPILER_NAME MATCHES "glslc")
        add_custom_command(
            OUTPUT "${SHADER_OUT}"
            COMMAND "${GLSL_COMPILER}" "${SHADER_SRC}" -o "${SHADER_OUT}"
            DEPENDS "${SHADER_SRC}"
            COMMENT "Compiling shader ${SHADER_SRC} -> ${SHADER_OUT}"
            VERBATIM
        )
    else()
        add_custom_command(
            OUTPUT "${SHADER_OUT}"
            COMMAND "${GLSL_COMPILER}" -V "${SHADER_SRC}" -o "${SHADER_OUT}"
            DEPENDS "${SHADER_SRC}"
            COMMENT "Compiling shader ${SHADER_SRC} -> ${SHADER_OUT}"
            VERBATIM
        )
    endif()
endfunction()

set(QUAD_VERT_SPV "${SHADER_OUT_DIR}/quad2d.vert.spv")
set(QUAD_FRAG_SPV "${SHADER_OUT_DIR}/quad2d.frag.spv")
compile_shader("${CMAKE_CURRENT_SOURCE_DIR}/shaders/quad2d.vert" "${QUAD_VERT_SPV}")
compile_shader("${CMAKE_CURRENT_SOURCE_DIR}/shaders/quad2d.frag" "${QUAD_FRAG_SPV}")

add_custom_target(just_shaders DEPENDS "${QUAD_VERT_SPV}" "${QUAD_FRAG_SPV}")

# ---------------------------------------------------------------------------
# Engine: just_engine (Static C++20 library)
# ---------------------------------------------------------------------------
add_library(just_engine STATIC
    engine/src/core/log.cpp
    engine/src/scene/scene.cpp
    engine/src/scripting/script_engine.cpp
    engine/src/render/vulkan_context.cpp
    engine/src/render/renderer2d.cpp
)
add_dependencies(just_engine just_shaders)
target_include_directories(just_engine PUBLIC
    "${CMAKE_CURRENT_SOURCE_DIR}/engine/include"
)
target_compile_definitions(just_engine PUBLIC
    JUST_SHADER_DIR="${SHADER_OUT_DIR}"
)
target_link_libraries(just_engine PUBLIC
    justscript
    SDL3::SDL3
    Vulkan::Vulkan
    imgui
)

# ---------------------------------------------------------------------------
# Editor: JustStudio (Executable)
# ---------------------------------------------------------------------------
add_executable(JustStudio
    editor/src/main.cpp
    editor/src/editor_app.cpp
)
target_include_directories(JustStudio PRIVATE
    "${CMAKE_CURRENT_SOURCE_DIR}/editor/src"
)
target_link_libraries(JustStudio PRIVATE just_engine)

# ---------------------------------------------------------------------------
# Headless Engine / Script Smoke Test
# ---------------------------------------------------------------------------
add_executable(just_engine_test
    tests/engine_smoke_test.cpp
)
target_link_libraries(just_engine_test PRIVATE just_engine)
enable_testing()
add_test(NAME just_engine_smoke COMMAND just_engine_test)

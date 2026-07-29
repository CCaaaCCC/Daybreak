cmake_minimum_required(VERSION 3.14)
project(WeatherSystem CXX)

# Allow old cmake_minimum_required calls inside vendored deps (glad v0.1.36)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)

include(FetchContent)

# ---------- GLFW ----------
FetchContent_Declare(
    glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
)
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_MakeAvailable(glfw)

# ---------- GLM ----------
FetchContent_Declare(
    glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1
)
FetchContent_MakeAvailable(glm)

# ---------- GLAD (v1, OpenGL 3.3 Core) ----------
FetchContent_Declare(
    glad
    GIT_REPOSITORY https://github.com/Dav1dde/glad.git
    GIT_TAG v0.1.36
)
set(GLAD_PROFILE core CACHE STRING "" FORCE)
set(GLAD_API gl=3.3 CACHE STRING "" FORCE)
set(GLAD_GENERATOR c CACHE STRING "" FORCE)
FetchContent_MakeAvailable(glad)

# ---------- Dear ImGui ----------
FetchContent_Declare(
    imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.90.9
)
FetchContent_MakeAvailable(imgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp
)
target_include_directories(imgui PUBLIC
    ${imgui_SOURCE_DIR}
    ${imgui_SOURCE_DIR}/backends
)
target_link_libraries(imgui PUBLIC glfw)

# ---------- miniaudio ----------
FetchContent_Declare(
    miniaudio
    GIT_REPOSITORY https://github.com/mackron/miniaudio.git
    GIT_TAG 0.11.21
)
FetchContent_MakeAvailable(miniaudio)

# ---------- tinyobjloader ----------
FetchContent_Declare(
    tinyobjloader
    GIT_REPOSITORY https://github.com/tinyobjloader/tinyobjloader.git
    GIT_TAG v2.0.0rc9
)
FetchContent_MakeAvailable(tinyobjloader)

# ---------- tinygltf ----------
FetchContent_Declare(
    tinygltf
    GIT_REPOSITORY https://github.com/syoyo/tinygltf.git
    GIT_TAG v2.9.3
)
FetchContent_MakeAvailable(tinygltf)

# ---------- Main executable ----------
add_executable(weather_system
    src/main.cpp
    src/ParticleSystem.cpp
    src/AudioEngine.cpp
    src/ModelLoader.cpp
)

target_include_directories(weather_system PRIVATE
    ${CMAKE_SOURCE_DIR}/src
    ${glad_SOURCE_DIR}/include
    ${miniaudio_SOURCE_DIR}
    ${tinyobjloader_SOURCE_DIR}
    ${tinygltf_SOURCE_DIR}
)

target_link_libraries(weather_system PRIVATE
    glfw
    glad
    glm
    imgui
)

# miniaudio needs ole32 and winmm on Windows (WASAPI/WinMM backends)
if(WIN32)
    target_link_libraries(weather_system PRIVATE ole32 winmm)
endif()

# Shader / model directories passed as compile definitions for portable runtime path
target_compile_definitions(weather_system PRIVATE
    SHADER_DIR="${CMAKE_SOURCE_DIR}/shaders"
    MODEL_DIR="${CMAKE_SOURCE_DIR}/models"
)

# On Windows, copy the GLFW DLL next to the executable for runtime
if(WIN32)
    add_custom_command(TARGET weather_system POST_BUILD
        COMMAND ${CMAKE_COMMAND} -E copy_if_different
        $<TARGET_FILE:glfw> $<TARGET_FILE_DIR:weather_system>
    )
endif()

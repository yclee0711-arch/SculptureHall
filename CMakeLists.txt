cmake_minimum_required(VERSION 3.20)
project(SculptureHall LANGUAGES C CXX)

set(CMAKE_CXX_STANDARD 17)
set(CMAKE_CXX_STANDARD_REQUIRED ON)
set(CMAKE_POLICY_VERSION_MINIMUM 3.5)

# Visual Studio Debug 빌드에서 STL 반복자 검사가 QEM/BVH를 수십 배 느리게 만들어 끔
# (모든 타깃에 같은 값을 써야 링크 오류가 나지 않으므로 타깃을 만들기 전에 설정)
if(MSVC)
    add_compile_definitions($<$<CONFIG:Debug>:_ITERATOR_DEBUG_LEVEL=0>)
    # C++ 런타임을 exe에 포함해서, VC++ 재배포 패키지가 없는 PC에서도 exe만으로 실행되게 함
    set(CMAKE_MSVC_RUNTIME_LIBRARY "MultiThreaded$<$<CONFIG:Debug>:Debug>")
    set(USE_MSVC_RUNTIME_LIBRARY_DLL OFF CACHE BOOL "" FORCE)
endif()

include(FetchContent)

# GLFW
set(GLFW_BUILD_DOCS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_TESTS OFF CACHE BOOL "" FORCE)
set(GLFW_BUILD_EXAMPLES OFF CACHE BOOL "" FORCE)
set(GLFW_INSTALL OFF CACHE BOOL "" FORCE)
FetchContent_Declare(glfw
    GIT_REPOSITORY https://github.com/glfw/glfw.git
    GIT_TAG 3.4
    GIT_SHALLOW TRUE)

# GLM (header-only)
FetchContent_Declare(glm
    GIT_REPOSITORY https://github.com/g-truc/glm.git
    GIT_TAG 1.0.1
    GIT_SHALLOW TRUE)

# Dear ImGui (no CMakeLists, sources added below)
FetchContent_Declare(imgui
    GIT_REPOSITORY https://github.com/ocornut/imgui.git
    GIT_TAG v1.91.5
    GIT_SHALLOW TRUE)

FetchContent_MakeAvailable(glfw glm imgui)

add_library(imgui STATIC
    ${imgui_SOURCE_DIR}/imgui.cpp
    ${imgui_SOURCE_DIR}/imgui_draw.cpp
    ${imgui_SOURCE_DIR}/imgui_tables.cpp
    ${imgui_SOURCE_DIR}/imgui_widgets.cpp
    ${imgui_SOURCE_DIR}/imgui_demo.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_glfw.cpp
    ${imgui_SOURCE_DIR}/backends/imgui_impl_opengl3.cpp)
target_include_directories(imgui PUBLIC ${imgui_SOURCE_DIR} ${imgui_SOURCE_DIR}/backends)
target_link_libraries(imgui PUBLIC glfw)

# GLAD (generated for OpenGL 4.6 core, see external/glad)
add_library(glad STATIC external/glad/src/gl.c)
target_include_directories(glad PUBLIC external/glad/include)

add_executable(SculptureHall
    src/main.cpp
    src/Shader.cpp
    src/Mesh.cpp
    src/ObjLoader.cpp
    src/Texture.cpp
    src/Camera.cpp
    src/Decimate.cpp
    src/BVH.cpp
    src/Lod.cpp
    src/RenderTargets.cpp
    src/Ssao.cpp
    src/UI.cpp
    src/Assets.cpp)
target_include_directories(SculptureHall PRIVATE src external/stb)
target_link_libraries(SculptureHall PRIVATE glad glfw glm::glm imgui)
target_compile_definitions(SculptureHall PRIVATE ASSET_DIR="${CMAKE_SOURCE_DIR}/assets/")

if(MSVC)
    target_compile_options(SculptureHall PRIVATE /utf-8 /W3)
    set_property(DIRECTORY ${CMAKE_SOURCE_DIR} PROPERTY VS_STARTUP_PROJECT SculptureHall)
endif()

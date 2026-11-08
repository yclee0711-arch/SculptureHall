// The Sculpture Hall - Interactive 3D Virtual Exhibition (중간 발표 프로토타입)
// 전시홀(벽/바닥/천장), 받침대 6개, 조각상(OBJ 또는 임시 구), 방향광 + 스포트라이트, ImGui 패널
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <cmath>
#include <cstdio>
#include <ctime>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "Camera.h"
#include "Mesh.h"
#include "ObjLoader.h"
#include "Shader.h"
#include "Texture.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#ifdef _WIN32
// 노트북에서 내장 그래픽 대신 외장 GPU(NVIDIA/AMD)를 사용하도록 요청
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

// ---------------------------------------------------------------------------
// 장면 데이터
// ---------------------------------------------------------------------------
constexpr float ROOM_W = 20.0f, ROOM_D = 14.0f, ROOM_H = 6.0f;
constexpr int MAX_SPOTS = 8;

struct Material {
    glm::vec3 albedo{1.0f};
    float specular = 0.1f;
    float shininess = 16.0f;
    const Texture* texture = nullptr;
    glm::vec2 uvScale{1.0f};
    float emissive = 0.0f;
};

struct SpotLight {
    glm::vec3 position, direction;
    glm::vec3 color{1.0f, 0.95f, 0.85f};
    float intensity = 14.0f;
    float innerDeg = 14.0f, outerDeg = 24.0f;
    bool enabled = true;
};

struct Exhibit {
    std::string name;
    std::string objFile;     // assets/models/ 안의 파일 이름
    glm::vec2 floorPos;      // 받침대 위치 (x, z)
    glm::vec3 pedestalSize;  // 받침대 크기
    float height;            // 조각상 높이 (m)
    Material material;

    Mesh mesh;
    bool loaded = false;     // false면 임시 구를 표시
    size_t triangles = 0;
    float rotationDeg = 0.0f;
    bool autoRotate = false;
};

struct LightingState {
    bool night = false;
    glm::vec3 ambient{0.22f, 0.22f, 0.24f};
    bool dirEnabled = true;
    glm::vec3 dirDirection{-0.35f, -1.0f, -0.25f};
    glm::vec3 dirColor{1.0f, 0.97f, 0.92f};
    float dirIntensity = 0.55f;
    float spotMaster = 1.0f;

    void applyDay() { night = false; ambient = glm::vec3(0.22f, 0.22f, 0.24f); dirEnabled = true; }
    void applyNight() { night = true; ambient = glm::vec3(0.025f, 0.025f, 0.035f); dirEnabled = false; }
};

struct AppState {
    Camera camera;
    LightingState lighting;
    int renderMode = 0;  // 0 Lit, 1 Normals, 2 Albedo
    bool wireframe = false;
    bool showUI = true;
    bool looking = false;
    double lastX = 0, lastY = 0;
    bool screenshotRequested = false;
};

static AppState g;

// ---------------------------------------------------------------------------
// 유틸
// ---------------------------------------------------------------------------
static void GLAD_API_PTR glDebugOutput(GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* message, const void*) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;
    std::cerr << "[GL " << (type == GL_DEBUG_TYPE_ERROR ? "ERROR" : "warn") << "] " << message << "\n";
}

static bool saveScreenshot(const std::string& path, int w, int h) {
    std::vector<unsigned char> pixels((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, pixels.data());
    stbi_flip_vertically_on_write(1);
    bool ok = stbi_write_png(path.c_str(), w, h, 3, pixels.data(), w * 3) != 0;
    std::cout << (ok ? "[Screenshot] saved " : "[Screenshot] failed ") << path << "\n";
    return ok;
}

static std::string timestampName() {
    char buf[64];
    std::time_t t = std::time(nullptr);
    std::strftime(buf, sizeof(buf), "screenshot_%Y%m%d_%H%M%S.png", std::localtime(&t));
    return buf;
}

static void drawMesh(Shader& sh, const Mesh& mesh, const Material& mat, const glm::mat4& model) {
    sh.set("uModel", model);
    sh.set("uNormalMat", glm::mat3(glm::transpose(glm::inverse(model))));
    sh.set("uAlbedo", mat.albedo);
    sh.set("uSpecular", mat.specular);
    sh.set("uShininess", mat.shininess);
    sh.set("uEmissive", mat.emissive);
    sh.set("uUVScale", mat.uvScale);
    sh.set("uUseTexture", mat.texture ? 1 : 0);
    if (mat.texture) mat.texture->bind(0);
    mesh.draw();
}

// ---------------------------------------------------------------------------
// 입력
// ---------------------------------------------------------------------------
static void keyCallback(GLFWwindow* win, int key, int, int action, int) {
    if (action != GLFW_PRESS) return;
    if (key == GLFW_KEY_ESCAPE) glfwSetWindowShouldClose(win, true);
    if (key == GLFW_KEY_F1) g.showUI = !g.showUI;
    if (key == GLFW_KEY_F12) g.screenshotRequested = true;
    if (ImGui::GetIO().WantCaptureKeyboard) return;
    if (key == GLFW_KEY_N) g.lighting.night ? g.lighting.applyDay() : g.lighting.applyNight();
    if (key == GLFW_KEY_M) g.renderMode = (g.renderMode + 1) % 3;
    if (key == GLFW_KEY_P) g.wireframe = !g.wireframe;
}

static void mouseButtonCallback(GLFWwindow* win, int button, int action, int) {
    // 마우스 오른쪽 버튼을 누르고 있는 동안 시점 회전 (UI 조작과 충돌하지 않도록)
    if (button != GLFW_MOUSE_BUTTON_RIGHT) return;
    if (action == GLFW_PRESS && !ImGui::GetIO().WantCaptureMouse) {
        g.looking = true;
        glfwGetCursorPos(win, &g.lastX, &g.lastY);
        glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_DISABLED);
    } else if (action == GLFW_RELEASE) {
        g.looking = false;
        glfwSetInputMode(win, GLFW_CURSOR, GLFW_CURSOR_NORMAL);
    }
}

static void cursorCallback(GLFWwindow*, double x, double y) {
    if (!g.looking) return;
    g.camera.rotate((float)(x - g.lastX), (float)(y - g.lastY));
    g.lastX = x;
    g.lastY = y;
}

static void scrollCallback(GLFWwindow*, double, double dy) {
    if (ImGui::GetIO().WantCaptureMouse) return;
    g.camera.fov = glm::clamp(g.camera.fov - (float)dy * 2.0f, 25.0f, 90.0f);
}

// ---------------------------------------------------------------------------
// UI
// ---------------------------------------------------------------------------
static void drawUI(std::vector<std::unique_ptr<Exhibit>>& exhibits, std::vector<SpotLight>& spots) {
    ImGui::SetNextWindowPos(ImVec2(12, 12), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(340, 560), ImGuiCond_FirstUseEver);
    ImGui::Begin("Sculpture Hall");

    ImGui::Text("%.1f FPS (%.2f ms)", ImGui::GetIO().Framerate, 1000.0f / ImGui::GetIO().Framerate);
    glm::vec3 p = g.camera.position;
    ImGui::Text("Camera (%.1f, %.1f, %.1f)", p.x, p.y, p.z);

    if (ImGui::CollapsingHeader("Controls")) {
        ImGui::BulletText("WASD: walk, Shift: run");
        ImGui::BulletText("Right mouse drag: look around");
        ImGui::BulletText("Wheel: zoom (FOV)");
        ImGui::BulletText("N: day/night, M: render mode, P: wireframe");
        ImGui::BulletText("F1: toggle UI, F12: screenshot");
    }

    if (ImGui::CollapsingHeader("Lighting", ImGuiTreeNodeFlags_DefaultOpen)) {
        int mode = g.lighting.night ? 1 : 0;
        if (ImGui::RadioButton("Day", mode == 0)) g.lighting.applyDay();
        ImGui::SameLine();
        if (ImGui::RadioButton("Night (spotlights only)", mode == 1)) g.lighting.applyNight();
        ImGui::ColorEdit3("Ambient", &g.lighting.ambient.x);
        ImGui::Checkbox("Directional light", &g.lighting.dirEnabled);
        ImGui::SliderFloat("Dir intensity", &g.lighting.dirIntensity, 0.0f, 2.0f);
        ImGui::SliderFloat3("Dir direction", &g.lighting.dirDirection.x, -1.0f, 1.0f);
        ImGui::SliderFloat("Spotlight master", &g.lighting.spotMaster, 0.0f, 3.0f);
        if (ImGui::TreeNode("Spotlights")) {
            for (size_t i = 0; i < spots.size(); ++i) {
                ImGui::PushID((int)i);
                ImGui::Checkbox(exhibits[i]->name.c_str(), &spots[i].enabled);
                ImGui::SliderFloat("Intensity", &spots[i].intensity, 0.0f, 40.0f);
                ImGui::ColorEdit3("Color", &spots[i].color.x);
                ImGui::SliderFloat("Inner", &spots[i].innerDeg, 2.0f, spots[i].outerDeg);
                ImGui::SliderFloat("Outer", &spots[i].outerDeg, spots[i].innerDeg, 45.0f);
                ImGui::Separator();
                ImGui::PopID();
            }
            ImGui::TreePop();
        }
    }

    if (ImGui::CollapsingHeader("Rendering", ImGuiTreeNodeFlags_DefaultOpen)) {
        const char* modes[] = {"Lit (Blinn-Phong)", "Normals", "Albedo only"};
        ImGui::Combo("Mode", &g.renderMode, modes, 3);
        ImGui::Checkbox("Wireframe", &g.wireframe);
        ImGui::SliderFloat("Walk speed", &g.camera.speed, 1.0f, 8.0f);
        if (ImGui::Button("Screenshot (F12)")) g.screenshotRequested = true;
    }

    if (ImGui::CollapsingHeader("Exhibits", ImGuiTreeNodeFlags_DefaultOpen)) {
        for (size_t i = 0; i < exhibits.size(); ++i) {
            Exhibit& e = *exhibits[i];
            ImGui::PushID((int)i);
            if (ImGui::TreeNode(e.name.c_str())) {
                if (e.loaded) ImGui::Text("%s  |  %zu tris", e.objFile.c_str(), e.triangles);
                else ImGui::TextColored(ImVec4(1, 0.7f, 0.3f, 1), "placeholder (put %s in assets/models)", e.objFile.c_str());
                ImGui::ColorEdit3("Albedo", &e.material.albedo.x);
                ImGui::SliderFloat("Specular", &e.material.specular, 0.0f, 1.5f);
                ImGui::SliderFloat("Shininess", &e.material.shininess, 2.0f, 256.0f, "%.0f", ImGuiSliderFlags_Logarithmic);
                ImGui::SliderFloat("Rotation", &e.rotationDeg, 0.0f, 360.0f);
                ImGui::Checkbox("Auto rotate", &e.autoRotate);
                ImGui::TreePop();
            }
            ImGui::PopID();
        }
    }
    ImGui::End();
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, char** argv) {
    // 발표/보고서용: --shot out.png [x y z yaw pitch] 로 실행하면 한 장 찍고 종료
    std::string shotPath;
    if (argc >= 3 && std::string(argv[1]) == "--shot") {
        shotPath = argv[2];
        if (argc >= 8) {
            g.camera.position = glm::vec3(std::stof(argv[3]), std::stof(argv[4]), std::stof(argv[5]));
            g.camera.yaw = std::stof(argv[6]);
            g.camera.pitch = std::stof(argv[7]);
        }
        if (argc >= 9 && std::string(argv[8]) == "night") g.lighting.applyNight();
    }

    if (!glfwInit()) return 1;
#ifdef __APPLE__
    // macOS는 OpenGL 4.1이 최대 (개발 확인용). Windows에서는 4.6으로 실행.
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 1);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GL_TRUE);
#else
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 6);
    glfwWindowHint(GLFW_OPENGL_DEBUG_CONTEXT, GL_TRUE);
#endif
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_SAMPLES, 4);  // MSAA 4x

    GLFWwindow* window = glfwCreateWindow(1600, 900, "The Sculpture Hall", nullptr, nullptr);
    if (!window) {
        std::cerr << "Failed to create window (OpenGL 4.6 driver required)\n";
        glfwTerminate();
        return 1;
    }
    glfwMakeContextCurrent(window);
    glfwSwapInterval(1);
    if (!gladLoadGL(glfwGetProcAddress)) {
        std::cerr << "Failed to load OpenGL functions\n";
        return 1;
    }
    std::cout << "OpenGL " << glGetString(GL_VERSION) << " | " << glGetString(GL_RENDERER) << "\n";

    if (GLAD_GL_VERSION_4_3) {
        glEnable(GL_DEBUG_OUTPUT);
        glEnable(GL_DEBUG_OUTPUT_SYNCHRONOUS);
        glDebugMessageCallback(glDebugOutput, nullptr);
    }

    glfwSetKeyCallback(window, keyCallback);
    glfwSetMouseButtonCallback(window, mouseButtonCallback);
    glfwSetCursorPosCallback(window, cursorCallback);
    glfwSetScrollCallback(window, scrollCallback);

    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGui::StyleColorsDark();
    ImGui_ImplGlfw_InitForOpenGL(window, true);  // 위 콜백들도 ImGui로 함께 전달됨
    ImGui_ImplOpenGL3_Init("#version 410");

    {  // GL 리소스(메시, 텍스처)가 컨텍스트가 살아 있을 때 해제되도록 스코프로 감쌈
    Shader shader;
    if (!shader.load(ASSET_DIR "shaders/scene.vert", ASSET_DIR "shaders/scene.frag")) return 1;

    // --- 텍스처: assets/textures에 파일이 있으면 사용, 없으면 절차적 텍스처 ---
    Texture floorTex, wallTex, ceilTex;
    if (!floorTex.loadFile(ASSET_DIR "textures/floor.png")) floorTex.create(1024, 1024, ProceduralTex::marbleTiles(1024, 2));
    if (!wallTex.loadFile(ASSET_DIR "textures/wall.png")) wallTex.create(512, 512, ProceduralTex::plaster(512));
    if (!ceilTex.loadFile(ASSET_DIR "textures/ceiling.png")) ceilTex.create(256, 256, ProceduralTex::ceiling(256));

    // --- 전시홀: 모든 면의 normal이 방 안쪽을 향함 ---
    float hx = ROOM_W * 0.5f, hz = ROOM_D * 0.5f;
    Mesh floorMesh(Primitives::quad({-hx, 0, hz}, {ROOM_W, 0, 0}, {0, 0, -ROOM_D}));
    Mesh ceilMesh(Primitives::quad({-hx, ROOM_H, -hz}, {ROOM_W, 0, 0}, {0, 0, ROOM_D}));
    MeshData walls;
    Primitives::append(walls, Primitives::quad({-hx, 0, -hz}, {ROOM_W, 0, 0}, {0, ROOM_H, 0}));   // 뒤
    Primitives::append(walls, Primitives::quad({hx, 0, hz}, {-ROOM_W, 0, 0}, {0, ROOM_H, 0}));    // 앞(입구)
    Primitives::append(walls, Primitives::quad({-hx, 0, hz}, {0, 0, -ROOM_D}, {0, ROOM_H, 0}));   // 왼쪽
    Primitives::append(walls, Primitives::quad({hx, 0, -hz}, {0, 0, ROOM_D}, {0, ROOM_H, 0}));    // 오른쪽
    Mesh wallMesh(walls);

    // 벽 아래 걸레받이 (어두운 띠)
    MeshData skirting;
    float sk = 0.12f, th = 0.03f;
    Primitives::append(skirting, Primitives::quad({-hx, 0, -hz + th}, {ROOM_W, 0, 0}, {0, sk, 0}));
    Primitives::append(skirting, Primitives::quad({hx, 0, hz - th}, {-ROOM_W, 0, 0}, {0, sk, 0}));
    Primitives::append(skirting, Primitives::quad({-hx + th, 0, hz}, {0, 0, -ROOM_D}, {0, sk, 0}));
    Primitives::append(skirting, Primitives::quad({hx - th, 0, -hz}, {0, 0, ROOM_D}, {0, sk, 0}));
    Mesh skirtingMesh(skirting);

    Material floorMat{{1, 1, 1}, 0.35f, 64.0f, &floorTex, {0.5f, 0.5f}};  // 텍스처 1장 = 2m (타일 1m)
    Material wallMat{{1, 1, 1}, 0.02f, 8.0f, &wallTex, {0.25f, 0.25f}};
    Material ceilMat{{1, 1, 1}, 0.0f, 4.0f, &ceilTex, {0.5f, 0.5f}};
    Material skirtingMat{{0.12f, 0.11f, 0.10f}, 0.2f, 32.0f};
    Material pedestalMat{{0.88f, 0.87f, 0.85f}, 0.12f, 24.0f};
    Material fixtureMat{{1.0f, 0.95f, 0.85f}, 0.0f, 4.0f};

    // --- 전시물: 재질이 겹치지 않도록 구성 ---
    Material gold{{1.0f, 0.71f, 0.29f}, 1.0f, 128.0f};
    Material marble{{0.93f, 0.92f, 0.89f}, 0.25f, 48.0f};
    Material bronze{{0.50f, 0.32f, 0.18f}, 0.8f, 64.0f};
    Material plaster{{0.86f, 0.83f, 0.77f}, 0.04f, 8.0f};

    std::vector<std::unique_ptr<Exhibit>> exhibits;
    auto add = [&](const char* name, const char* file, glm::vec2 pos, glm::vec3 ped, float h, Material m) {
        auto e = std::make_unique<Exhibit>();
        e->name = name; e->objFile = file; e->floorPos = pos; e->pedestalSize = ped; e->height = h; e->material = m;
        exhibits.push_back(std::move(e));
    };
    add("Happy Buddha (main)", "happy_buddha.obj", {0.0f, 0.0f}, {1.4f, 0.8f, 1.4f}, 1.5f, gold);
    add("Winged Victory", "nike.obj", {-6.0f, -4.6f}, {1.0f, 1.0f, 1.0f}, 1.6f, marble);
    add("David", "david.obj", {0.0f, -4.6f}, {1.0f, 1.0f, 1.0f}, 1.6f, marble);
    add("The Thinker", "thinker.obj", {6.0f, -4.6f}, {1.0f, 1.0f, 1.0f}, 1.2f, bronze);
    add("Venus de Milo", "venus.obj", {-7.0f, 3.2f}, {1.0f, 1.0f, 1.0f}, 1.6f, marble);
    add("Lucy", "lucy.obj", {7.0f, 3.2f}, {1.0f, 1.0f, 1.0f}, 1.5f, plaster);
    exhibits[0]->autoRotate = true;

    Mesh pedestalMeshes[6];
    std::vector<AABB2D> obstacles;
    std::vector<SpotLight> spots;
    for (size_t i = 0; i < exhibits.size(); ++i) {
        Exhibit& e = *exhibits[i];
        MeshData data;
        if (loadObj(ASSET_DIR "models/" + e.objFile, data)) {
            e.loaded = true;
            std::cout << "[Exhibit] " << e.name << ": " << data.indices.size() / 3 << " triangles\n";
        } else {
            data = Primitives::sphere(0.5f);  // 모델이 없으면 임시 구
            std::cout << "[Exhibit] " << e.name << ": " << e.objFile << " not found, using placeholder\n";
        }
        normalizeToHeight(data, e.loaded ? e.height : 0.8f);
        e.mesh.upload(data);
        e.triangles = e.mesh.triangleCount();

        pedestalMeshes[i].upload(Primitives::box(e.pedestalSize));
        glm::vec2 half(e.pedestalSize.x * 0.5f, e.pedestalSize.z * 0.5f);
        obstacles.push_back({e.floorPos - half, e.floorPos + half});

        // 천장에서 조각상 중심을 비추는 스포트라이트 (관람객 쪽으로 약간 앞에서)
        SpotLight s;
        float towardViewer = e.floorPos.y < 0.0f ? 1.6f : -1.6f;
        if (i == 0) towardViewer = 1.6f;
        s.position = glm::vec3(e.floorPos.x, ROOM_H - 0.15f, e.floorPos.y + towardViewer);
        glm::vec3 target(e.floorPos.x, e.pedestalSize.y + e.height * 0.5f, e.floorPos.y);
        s.direction = glm::normalize(target - s.position);
        spots.push_back(s);
    }
    Mesh fixtureMesh(Primitives::box({0.25f, 0.12f, 0.25f}));
    AABB2D roomBounds{{-hx, -hz}, {hx, hz}};

    glEnable(GL_DEPTH_TEST);
    glEnable(GL_MULTISAMPLE);

    double lastTime = glfwGetTime();
    int frame = 0;
    while (!glfwWindowShouldClose(window)) {
        double now = glfwGetTime();
        float dt = (float)(now - lastTime);
        lastTime = now;
        glfwPollEvents();

        // --- 이동 ---
        if (!ImGui::GetIO().WantCaptureKeyboard) {
            glm::vec3 dir(0.0f);
            if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) dir.z += 1;
            if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) dir.z -= 1;
            if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) dir.x += 1;
            if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) dir.x -= 1;
            bool fast = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
            g.camera.move(dir, dt, fast, roomBounds, obstacles);
        }
        for (auto& e : exhibits)
            if (e->autoRotate) e->rotationDeg = fmodf(e->rotationDeg + 20.0f * dt, 360.0f);

        int fbw, fbh;
        glfwGetFramebufferSize(window, &fbw, &fbh);
        if (fbw == 0 || fbh == 0) continue;  // 최소화 상태
        glViewport(0, 0, fbw, fbh);
        glClearColor(0.02f, 0.02f, 0.025f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glPolygonMode(GL_FRONT_AND_BACK, g.wireframe ? GL_LINE : GL_FILL);

        // --- 공통 uniform ---
        shader.use();
        shader.set("uView", g.camera.view());
        shader.set("uProj", g.camera.projection((float)fbw / fbh));
        shader.set("uViewPos", g.camera.position);
        shader.set("uRenderMode", g.renderMode);
        shader.set("uTex", 0);
        shader.set("uAmbient", g.lighting.ambient);
        shader.set("uDirLightDir", glm::normalize(g.lighting.dirDirection));
        shader.set("uDirLightColor", g.lighting.dirEnabled ? g.lighting.dirColor * g.lighting.dirIntensity : glm::vec3(0.0f));

        int n = 0;
        for (const SpotLight& s : spots) {
            if (!s.enabled || n >= MAX_SPOTS) continue;
            std::string base = "uSpots[" + std::to_string(n) + "].";
            shader.set((base + "position").c_str(), s.position);
            shader.set((base + "direction").c_str(), s.direction);
            shader.set((base + "color").c_str(), s.color);
            shader.set((base + "intensity").c_str(), s.intensity * g.lighting.spotMaster);
            shader.set((base + "innerCos").c_str(), glm::cos(glm::radians(s.innerDeg)));
            shader.set((base + "outerCos").c_str(), glm::cos(glm::radians(s.outerDeg)));
            ++n;
        }
        shader.set("uNumSpots", n);

        // --- 그리기 ---
        glm::mat4 I(1.0f);
        drawMesh(shader, floorMesh, floorMat, I);
        drawMesh(shader, wallMesh, wallMat, I);
        drawMesh(shader, ceilMesh, ceilMat, I);
        drawMesh(shader, skirtingMesh, skirtingMat, I);

        for (size_t i = 0; i < exhibits.size(); ++i) {
            Exhibit& e = *exhibits[i];
            glm::mat4 ped = glm::translate(I, glm::vec3(e.floorPos.x, 0.0f, e.floorPos.y));
            drawMesh(shader, pedestalMeshes[i], pedestalMat, ped);

            glm::mat4 model = glm::translate(I, glm::vec3(e.floorPos.x, e.pedestalSize.y, e.floorPos.y));
            model = glm::rotate(model, glm::radians(e.rotationDeg), glm::vec3(0, 1, 0));
            drawMesh(shader, e.mesh, e.material, model);

            // 천장 조명 기구: 켜져 있으면 발광
            Material fx = fixtureMat;
            fx.emissive = spots[i].enabled ? 3.0f : 0.0f;
            fx.albedo = spots[i].enabled ? spots[i].color : glm::vec3(0.2f);
            drawMesh(shader, fixtureMesh, fx, glm::translate(I, spots[i].position - glm::vec3(0, 0.02f, 0)));
        }
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

        // --- UI ---
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        if (g.showUI && shotPath.empty()) drawUI(exhibits, spots);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (g.screenshotRequested) {
            saveScreenshot(timestampName(), fbw, fbh);
            g.screenshotRequested = false;
        }
        if (!shotPath.empty() && ++frame == 5) {
            saveScreenshot(shotPath, fbw, fbh);
            glfwSetWindowShouldClose(window, true);
        }
        glfwSwapBuffers(window);
    }
    }  // 장면 리소스 해제

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

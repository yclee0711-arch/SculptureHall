// The Sculpture Hall - Interactive 3D Virtual Exhibition
// 전시홀(벽/바닥/천장/기둥), 조각상 6점, PBR + HDR, Shadow mapping(PCF), triplanar normal 맵,
// QEM 간략화 + LOD, BVH picking, 감상(orbit) 카메라, 큐레이터 모드, ImGui 패널
#include <glad/gl.h>
#include <GLFW/glfw3.h>
#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <imgui.h>
#include <imgui_impl_glfw.h>
#include <imgui_impl_opengl3.h>

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <ctime>
#include <filesystem>
#include <iostream>
#include <memory>
#include <string>
#include <vector>

#include "Assets.h"
#include "Decimate.h"
#include "ObjLoader.h"
#include "RenderTargets.h"
#include "Scene.h"
#include "Shader.h"
#include "Ssao.h"

#define STB_IMAGE_WRITE_IMPLEMENTATION
#include <stb_image_write.h>

#ifdef _WIN32
// 노트북에서 내장 그래픽 대신 외장 GPU(NVIDIA/AMD)를 사용하도록 요청
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 1;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

static AppState g;
static ExhibitList* gExhibits = nullptr;  // 키 입력에서 선택된 작품을 조작하기 위해
static bool gShotMode = false;            // --shot 실행 중에는 키보드/마우스 입력을 무시 (창이 포커스를 가져가므로)

constexpr int SHADOW_SIZE = 2048;

glm::mat4 Exhibit::modelMatrix() const {
    glm::mat4 m = glm::translate(glm::mat4(1.0f), glm::vec3(floorPos.x, pedestalSize.y, floorPos.y));
    m = glm::rotate(m, glm::radians(rotationDeg), glm::vec3(0, 1, 0));
    return glm::scale(m, glm::vec3(scale));
}

glm::vec3 Exhibit::center() const {
    return glm::vec3(floorPos.x, pedestalSize.y + height * scale * 0.55f, floorPos.y);
}

// 움직이지 않는 물체 하나 (벽, 기둥, 받침대, 벤치, 조명 기구 ...)
struct Prop {
    const Mesh* mesh;
    const Material* mat;
    glm::mat4 model;
    bool castsShadow;
};

// 메시의 +y축이 dir을 향하도록 돌리고 pos로 옮기는 행렬 (원통형 조명 기구를 빛 방향으로 겨눌 때)
static glm::mat4 alignY(const glm::vec3& pos, const glm::vec3& dir) {
    glm::vec3 y = glm::normalize(dir);
    glm::vec3 x = glm::normalize(glm::cross(y, std::abs(y.z) < 0.9f ? glm::vec3(0, 0, 1) : glm::vec3(1, 0, 0)));
    glm::vec3 z = glm::cross(x, y);
    glm::mat4 m(1.0f);
    m[0] = glm::vec4(x, 0.0f);
    m[1] = glm::vec4(y, 0.0f);
    m[2] = glm::vec4(z, 0.0f);
    m[3] = glm::vec4(pos, 1.0f);
    return m;
}

// ---------------------------------------------------------------------------
// 유틸
// ---------------------------------------------------------------------------
static void GLAD_API_PTR glDebugOutput(GLenum, GLenum type, GLuint, GLenum severity, GLsizei, const GLchar* message, const void*) {
    if (severity == GL_DEBUG_SEVERITY_NOTIFICATION) return;
    std::cerr << "[GL " << (type == GL_DEBUG_TYPE_ERROR ? "ERROR" : "warn") << "] " << message << "\n";
}

static bool saveScreenshot(const std::string& path, const ColorTarget& target, int w, int h) {
    std::vector<unsigned char> pixels;
    target.readPixels(pixels);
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

// 재질 uniform을 설정하고 메시를 그림
static void drawMesh(Shader& sh, const Mesh& mesh, const Material& mat, const glm::mat4& model,
                     const glm::vec4& tint = glm::vec4(0.0f), const glm::vec3& highlight = glm::vec3(0.0f)) {
    sh.set("uModel", model);
    sh.set("uNormalMat", glm::mat3(glm::transpose(glm::inverse(model))));
    sh.set("uAlbedo", mat.albedo);
    sh.set("uMetallic", mat.metallic);
    sh.set("uRoughness", mat.roughness);
    sh.set("uEmissive", mat.emissive);
    sh.set("uUVScale", mat.uvScale);
    sh.set("uUseTexture", mat.texture ? 1 : 0);
    if (mat.texture) mat.texture->bind(0);
    bool tri = mat.triColor && mat.triNormal;
    sh.set("uTriplanar", tri ? 1 : 0);
    if (tri) {
        mat.triColor->bind(1);
        mat.triNormal->bind(2);
        sh.set("uTriScale", mat.triScale);
        sh.set("uNormalStrength", mat.normalStrength);
    }
    sh.set("uTint", tint);
    sh.set("uHighlight", highlight);
    mesh.draw();
    g.trianglesDrawn += mesh.triangleCount();
}

// 화면 좌표(창 기준 픽셀)에서 카메라를 지나 장면 안쪽으로 향하는 광선
static Ray screenRay(double x, double y, int winW, int winH, float aspect) {
    glm::vec2 ndc(2.0f * (float)x / winW - 1.0f, 1.0f - 2.0f * (float)y / winH);
    glm::mat4 inv = glm::inverse(g.camera.projection(aspect) * g.camera.view());
    glm::vec4 nearP = inv * glm::vec4(ndc, -1.0f, 1.0f);
    glm::vec4 farP = inv * glm::vec4(ndc, 1.0f, 1.0f);
    glm::vec3 a = glm::vec3(nearP) / nearP.w, b = glm::vec3(farP) / farP.w;
    return {a, glm::normalize(b - a)};
}

// 광선을 각 조각상의 모델 좌표로 옮겨서 BVH로 검사. 가장 가까운 작품 번호 (없으면 -1)
static int pickExhibit(const Ray& worldRay, const ExhibitList& exhibits) {
    int best = -1;
    float bestT = 1e30f;
    for (size_t i = 0; i < exhibits.size(); ++i) {
        const Exhibit& e = *exhibits[i];
        if (e.bvh.empty()) continue;
        glm::mat4 inv = glm::inverse(e.modelMatrix());
        // 방향은 정규화하지 않음: 그래야 t 값이 월드 공간과 같아서 작품끼리 비교 가능
        Ray r{glm::vec3(inv * glm::vec4(worldRay.origin, 1.0f)), glm::vec3(inv * glm::vec4(worldRay.dir, 0.0f))};
        RayHit hit;
        if (e.bvh.intersect(r, hit, bestT)) {
            bestT = hit.t;
            best = (int)i;
        }
    }
    return best;
}

static void enterViewing(int idx) {
    if (!gExhibits || idx < 0) return;
    const Exhibit& e = *(*gExhibits)[idx];
    g.selected = idx;
    g.camera.enterOrbit(e.center(), 1.4f + e.height * e.scale);
}

// ---------------------------------------------------------------------------
// 입력
// ---------------------------------------------------------------------------
static void keyCallback(GLFWwindow*, int key, int, int action, int) {
    if (gShotMode) return;
    if (action != GLFW_PRESS && action != GLFW_REPEAT) return;
    if (key == GLFW_KEY_F1 && action == GLFW_PRESS) g.showUI = !g.showUI;
    if (key == GLFW_KEY_F12 && action == GLFW_PRESS) g.screenshotRequested = true;
    if (ImGui::GetIO().WantCaptureKeyboard) return;

    // 선택한 작품 조작 (누르고 있으면 반복)
    if (g.selected >= 0 && gExhibits) {
        Exhibit& e = *(*gExhibits)[g.selected];
        if (key == GLFW_KEY_Q) e.rotationDeg = fmodf(e.rotationDeg + 355.0f, 360.0f);
        if (key == GLFW_KEY_E) e.rotationDeg = fmodf(e.rotationDeg + 5.0f, 360.0f);
        if (key == GLFW_KEY_Z) e.scale = glm::max(0.5f, e.scale - 0.05f);
        if (key == GLFW_KEY_X) e.scale = glm::min(1.6f, e.scale + 0.05f);
        if (key == GLFW_KEY_R) { e.rotationDeg = 0.0f; e.scale = 1.0f; }
        if ((key == GLFW_KEY_Z || key == GLFW_KEY_X || key == GLFW_KEY_R) && g.camera.mode == Camera::Mode::Orbit)
            g.camera.orbitTarget = e.center();
    }
    if (action != GLFW_PRESS) return;

    if (key == GLFW_KEY_ESCAPE) {
        if (g.camera.mode == Camera::Mode::Orbit) g.camera.exitOrbit();
        else g.selected = -1;
    }
    if ((key == GLFW_KEY_ENTER || key == GLFW_KEY_F) && g.selected >= 0) {
        if (g.camera.mode == Camera::Mode::Orbit) g.camera.exitOrbit();
        else enterViewing(g.selected);
    }
    if (key == GLFW_KEY_N) g.lighting.night ? g.lighting.applyDay() : g.lighting.applyNight();
    if (key == GLFW_KEY_M) g.render.viewMode = (g.render.viewMode + 1) % 4;
    if (key == GLFW_KEY_L) g.render.lightingModel = (g.render.lightingModel + 1) % 3;
    if (key == GLFW_KEY_P) g.render.wireframe = !g.render.wireframe;
    if (key == GLFW_KEY_H) g.render.shadows = !g.render.shadows;
    if (key == GLFW_KEY_T) g.render.toneMap = (g.render.toneMap + 1) % 3;
    if (key == GLFW_KEY_C) g.render.curatorMode = !g.render.curatorMode;
    if (key == GLFW_KEY_O) g.render.ssao = !g.render.ssao;
}

static void mouseButtonCallback(GLFWwindow* win, int button, int action, int) {
    if (gShotMode) return;
    if (button == GLFW_MOUSE_BUTTON_LEFT && action == GLFW_PRESS && !ImGui::GetIO().WantCaptureMouse) {
        // 클릭 → 작품 선택, 같은 작품을 빠르게 두 번 클릭 → 감상 모드
        static double lastClick = -1.0;
        double now = glfwGetTime();
        glfwGetCursorPos(win, &g.pickX, &g.pickY);
        g.pickRequested = now - lastClick < 0.35 ? 2 : 1;  // 실제 선택은 main 루프에서 처리
        lastClick = now;
    }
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
    float dx = (float)(x - g.lastX), dy = (float)(y - g.lastY);
    if (g.camera.mode == Camera::Mode::Orbit) g.camera.orbit(dx, dy);
    else g.camera.rotate(dx, dy);
    g.lastX = x;
    g.lastY = y;
}

static void scrollCallback(GLFWwindow*, double, double dy) {
    if (ImGui::GetIO().WantCaptureMouse) return;
    if (g.camera.mode == Camera::Mode::Orbit) g.camera.zoomOrbit((float)dy);
    else g.camera.fov = glm::clamp(g.camera.fov - (float)dy * 2.0f, 25.0f, 90.0f);
}

// ---------------------------------------------------------------------------
// 그림자 맵 행렬
// ---------------------------------------------------------------------------
static glm::vec3 safeUp(const glm::vec3& dir) {
    return std::abs(glm::normalize(dir).y) > 0.95f ? glm::vec3(0, 0, -1) : glm::vec3(0, 1, 0);
}

static glm::mat4 spotShadowMatrix(const SpotLight& s) {
    glm::mat4 proj = glm::perspective(glm::radians(glm::min(2.0f * s.outerDeg + 10.0f, 150.0f)), 1.0f, 0.2f, 14.0f);
    return proj * glm::lookAt(s.position, s.position + s.direction, safeUp(s.direction));
}

static glm::mat4 dirShadowMatrix(const glm::vec3& dir) {
    glm::vec3 d = glm::normalize(dir);
    glm::mat4 proj = glm::ortho(-13.0f, 13.0f, -13.0f, 13.0f, 1.0f, 45.0f);
    return proj * glm::lookAt(-d * 20.0f, glm::vec3(0.0f), safeUp(d));
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
int main(int argc, char** argv) {
    // 발표/보고서용: --shot out.png [x y z yaw pitch] [옵션...] 로 실행하면 한 장 찍고 종료
    // 옵션: night, blinn, toon, noshadow, curator, wire, normals, tonemap=0|1|2, select=N, view=N
    std::string shotPath;
    int shotView = -1;
    bool shotUI = false;
    glm::vec2 shotClick(-1.0f);  // click=0.5,0.4 → 창의 그 비율 위치를 클릭한 것처럼 (picking 확인용)
    if (argc >= 3 && std::string(argv[1]) == "--shot") {
        shotPath = argv[2];
        gShotMode = true;
        if (argc >= 8) {
            g.camera.position = glm::vec3(std::stof(argv[3]), std::stof(argv[4]), std::stof(argv[5]));
            g.camera.yaw = std::stof(argv[6]);
            g.camera.pitch = std::stof(argv[7]);
        }
        for (int i = 8; i < argc; ++i) {
            std::string a = argv[i];
            if (a == "night") g.lighting.applyNight();
            else if (a == "blinn") g.render.lightingModel = 1;
            else if (a == "toon") g.render.lightingModel = 2;
            else if (a == "noshadow") g.render.shadows = false;
            else if (a == "curator") g.render.curatorMode = true;
            else if (a == "wire") g.render.wireframe = true;
            else if (a == "normals") g.render.viewMode = 1;
            else if (a == "ao") g.render.viewMode = 3;
            else if (a == "nossao") g.render.ssao = false;
            else if (a == "nonormalmap") g.render.normalMaps = false;
            else if (a.rfind("tonemap=", 0) == 0) g.render.toneMap = std::stoi(a.substr(8));
            else if (a.rfind("select=", 0) == 0) g.selected = std::stoi(a.substr(7));
            else if (a.rfind("view=", 0) == 0) shotView = std::stoi(a.substr(5));
            else if (a.rfind("lod=", 0) == 0) g.render.forcedLod = std::stoi(a.substr(4));
            else if (a == "ui") shotUI = true;
            else if (a.rfind("click=", 0) == 0) std::sscanf(a.c_str() + 6, "%f,%f", &shotClick.x, &shotClick.y);
        }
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
    Shader shader, depthShader, postShader;
    if (!shader.load(assetPath("shaders/scene.vert"), assetPath("shaders/scene.frag"))) return 1;
    if (!depthShader.load(assetPath("shaders/depth.vert"), assetPath("shaders/depth.frag"))) return 1;
    if (!postShader.load(assetPath("shaders/post.vert"), assetPath("shaders/post.frag"))) return 1;

    // --- 텍스처: assets/textures에 파일이 있으면 사용, 없으면 절차적 텍스처 ---
    Texture floorTex, wallTex, ceilTex;
    if (!floorTex.loadFile(assetPath("textures/floor.png"))) floorTex.create(2048, 2048, ProceduralTex::woodPlanks(2048, 12));
    if (!wallTex.loadFile(assetPath("textures/wall.png"))) wallTex.create(512, 512, ProceduralTex::plaster(512));
    if (!ceilTex.loadFile(assetPath("textures/ceiling.png"))) ceilTex.create(512, 512, ProceduralTex::plaster(512));

    // 조각상 재질 텍스처 (색은 sRGB, normal 맵은 방향 데이터라 선형으로)
    Texture goldC, goldN, marbleC, marbleN, bronzeC, bronzeN, plasterC, plasterN;
    struct TexPair { Texture* color; Texture* normal; const char* name; };
    for (TexPair p : {TexPair{&goldC, &goldN, "gold"}, TexPair{&marbleC, &marbleN, "marble"},
                      TexPair{&bronzeC, &bronzeN, "bronze"}, TexPair{&plasterC, &plasterN, "plaster"}}) {
        std::string base = assetPath("textures/") + p.name;
        bool ok = p.color->loadFile(base + "_color.jpg", true) & p.normal->loadFile(base + "_normal.jpg", false);
        if (!ok) std::cerr << "[Texture] missing " << base << "_color/_normal.jpg\n";
    }

    // --- 전시홀: 모든 면의 normal이 방 안쪽을 향함 ---
    float hx = ROOM_W * 0.5f, hz = ROOM_D * 0.5f;
    const float doorHalf = 1.3f, doorH = 3.2f, corridorD = 3.0f;  // 앞쪽 벽 가운데 입구
    Mesh floorMesh(Primitives::quad({-hx, 0, hz}, {ROOM_W, 0, 0}, {0, 0, -ROOM_D}));
    Mesh ceilMesh(Primitives::quad({-hx, ROOM_H, -hz}, {ROOM_W, 0, 0}, {0, 0, ROOM_D}));
    MeshData walls;
    Primitives::append(walls, Primitives::quad({-hx, 0, -hz}, {ROOM_W, 0, 0}, {0, ROOM_H, 0}));   // 뒤
    Primitives::append(walls, Primitives::quad({-hx, 0, hz}, {0, 0, -ROOM_D}, {0, ROOM_H, 0}));   // 왼쪽
    Primitives::append(walls, Primitives::quad({hx, 0, -hz}, {0, 0, ROOM_D}, {0, ROOM_H, 0}));    // 오른쪽
    // 앞(입구) 벽: 문 구멍을 남기고 세 조각
    Primitives::append(walls, Primitives::quad({-doorHalf, 0, hz}, {-(hx - doorHalf), 0, 0}, {0, ROOM_H, 0}));
    Primitives::append(walls, Primitives::quad({hx, 0, hz}, {-(hx - doorHalf), 0, 0}, {0, ROOM_H, 0}));
    Primitives::append(walls, Primitives::quad({doorHalf, doorH, hz}, {-2 * doorHalf, 0, 0}, {0, ROOM_H - doorH, 0}));
    Mesh wallMesh(walls);
    // 중앙 뒤쪽의 짙은 색 포인트 벽 (흰 대리석 다비드와 금색 부처상이 돋보이도록)
    Mesh accentMesh(Primitives::quad({-3.4f, 0, -hz + 0.004f}, {6.8f, 0, 0}, {0, ROOM_H, 0}));

    // 입구 뒤 복도 (조명이 없어 어둡게 보임)
    MeshData corridorWalls, corridorFloor;
    float cz = hz + corridorD;
    Primitives::append(corridorFloor, Primitives::quad({-doorHalf, 0, cz}, {2 * doorHalf, 0, 0}, {0, 0, -corridorD}));
    Primitives::append(corridorWalls, Primitives::quad({-doorHalf, doorH, hz}, {2 * doorHalf, 0, 0}, {0, 0, corridorD}));
    Primitives::append(corridorWalls, Primitives::quad({-doorHalf, 0, cz}, {0, 0, -corridorD}, {0, doorH, 0}));
    Primitives::append(corridorWalls, Primitives::quad({doorHalf, 0, hz}, {0, 0, corridorD}, {0, doorH, 0}));
    Primitives::append(corridorWalls, Primitives::quad({doorHalf, 0, cz}, {-2 * doorHalf, 0, 0}, {0, doorH, 0}));
    Mesh corridorWallMesh(corridorWalls), corridorFloorMesh(corridorFloor);
    Mesh doorJamb(Primitives::box({0.14f, doorH + 0.14f, 0.24f}));
    Mesh doorLintel(Primitives::box({2 * doorHalf + 0.28f, 0.14f, 0.24f}));

    // 벽 아래 걸레받이 (어두운 띠)
    MeshData skirting;
    float sk = 0.12f, th = 0.03f;
    Primitives::append(skirting, Primitives::quad({-hx, 0, -hz + th}, {ROOM_W, 0, 0}, {0, sk, 0}));
    Primitives::append(skirting, Primitives::quad({-doorHalf, 0, hz - th}, {-(hx - doorHalf), 0, 0}, {0, sk, 0}));
    Primitives::append(skirting, Primitives::quad({hx, 0, hz - th}, {-(hx - doorHalf), 0, 0}, {0, sk, 0}));
    Primitives::append(skirting, Primitives::quad({-hx + th, 0, hz}, {0, 0, -ROOM_D}, {0, sk, 0}));
    Primitives::append(skirting, Primitives::quad({hx - th, 0, -hz}, {0, 0, ROOM_D}, {0, sk, 0}));
    Mesh skirtingMesh(skirting);

    // 기둥 4개: 원기둥 + 위아래 사각 받침
    const glm::vec2 pillarPos[4] = {{-3.4f, -2.2f}, {3.4f, -2.2f}, {-3.4f, 3.4f}, {3.4f, 3.4f}};
    Mesh pillarShaft(Primitives::cylinder(0.26f, ROOM_H));
    Mesh pillarBase(Primitives::box({0.72f, 0.22f, 0.72f}));

    // 관람용 벤치, 중앙 작품 둘레의 차단봉, 작품 명판, 천장 조명 레일
    Mesh benchSeat(Primitives::box({2.0f, 0.07f, 0.46f}));
    Mesh benchLeg(Primitives::box({0.06f, 0.4f, 0.42f}));
    Mesh postMesh(Primitives::cylinder(0.025f, 0.92f, 20, true));
    Mesh postBase(Primitives::cylinder(0.14f, 0.025f, 32, true));
    Mesh postTop(Primitives::sphere(0.045f, 20, 12));
    Mesh plaqueMesh(Primitives::box({0.34f, 0.2f, 0.012f}));
    Mesh railMesh(Primitives::box({16.5f, 0.035f, 0.06f}));
    Mesh stemMesh(Primitives::cylinder(0.012f, 1.0f, 12, true));
    Mesh canMesh(Primitives::cylinder(0.075f, 0.26f, 32, true));
    Mesh lensMesh(Primitives::cylinder(0.064f, 0.006f, 32, true));

    // 오크 마루: 판재 폭 18cm, 텍스처 한 장 = 12줄 = 2.16m
    Material floorMat{{1, 1, 1}, 0.0f, 0.38f, &floorTex, glm::vec2(1.0f / 2.16f)};
    Material wallMat{{1, 1, 1}, 0.0f, 0.9f, &wallTex, {0.25f, 0.25f}};
    Material accentMat{{0.42f, 0.1f, 0.12f}, 0.0f, 0.92f, &wallTex, {0.25f, 0.25f}};
    Material ceilMat{{1.05f, 1.05f, 1.05f}, 0.0f, 0.95f, &ceilTex, {0.25f, 0.25f}};
    Material corridorMat{{0.12f, 0.12f, 0.13f}, 0.0f, 0.9f, &wallTex, {0.25f, 0.25f}};
    Material corridorFloorMat{{0.3f, 0.3f, 0.3f}, 0.0f, 0.5f, &floorTex, glm::vec2(1.0f / 2.16f)};
    Material skirtingMat{{0.12f, 0.11f, 0.10f}, 0.0f, 0.45f};
    Material pedestalMat{{0.88f, 0.87f, 0.85f}, 0.0f, 0.6f};
    Material revealMat{{0.04f, 0.04f, 0.04f}, 0.0f, 0.8f};      // 받침대 아래 그림자 줄눈
    Material pillarMat{{0.95f, 0.94f, 0.92f}, 0.0f, 0.55f, &wallTex, {0.5f, 0.5f}};
    Material darkMetal{{0.035f, 0.035f, 0.035f}, 0.8f, 0.4f};    // 조명 기구, 레일, 벤치 다리, 문틀
    Material benchWood{{0.62f, 0.48f, 0.38f}, 0.0f, 0.45f, &floorTex, {0.9f, 0.9f}};
    Material brass{{0.95f, 0.76f, 0.42f}, 1.0f, 0.25f};
    Material velvet{{0.36f, 0.03f, 0.05f}, 0.0f, 0.95f};
    Material plaqueMat{{0.14f, 0.11f, 0.08f}, 0.6f, 0.45f};
    Material fixtureMat{{1.0f, 0.95f, 0.85f}, 0.0f, 0.9f};

    // --- 전시물 재질: 금속(금, 청동)과 비금속(대리석, 석고)이 PBR 값으로 구분됨 ---
    // 텍스처 색이 밝은 편이라 albedo로 금속 고유의 반사색 쪽으로 물들임
    Material gold{{1.0f, 0.88f, 0.6f}, 1.0f, 0.28f};
    gold.triColor = &goldC; gold.triNormal = &goldN; gold.triScale = 1.2f; gold.normalStrength = 0.6f;
    Material marble{{1.0f, 1.0f, 1.0f}, 0.0f, 0.32f};
    marble.triColor = &marbleC; marble.triNormal = &marbleN; marble.triScale = 0.6f; marble.normalStrength = 0.5f;
    Material bronze{{0.6f, 0.4f, 0.28f}, 0.9f, 0.4f};
    bronze.triColor = &bronzeC; bronze.triNormal = &bronzeN; bronze.triScale = 1.0f; bronze.normalStrength = 0.8f;
    Material plaster{{1.0f, 1.0f, 1.0f}, 0.0f, 0.85f};
    plaster.triColor = &plasterC; plaster.triNormal = &plasterN; plaster.triScale = 1.0f; plaster.normalStrength = 0.7f;

    ExhibitList exhibits;
    auto add = [&](const char* name, const char* file, glm::vec2 pos, glm::vec3 ped, float h,
                   const Material& m, const char* matName, ExhibitInfo info) {
        auto e = std::make_unique<Exhibit>();
        e->name = name; e->objFile = file; e->floorPos = pos; e->pedestalSize = ped; e->height = h;
        e->material = m; e->materialName = matName; e->info = std::move(info);
        exhibits.push_back(std::move(e));
    };
    add("Happy Buddha", "happy_buddha.obj", {0.0f, 0.0f}, {1.4f, 0.8f, 1.4f}, 1.5f, gold, "Gold (metallic 1.0)",
        {"Unknown", "-", "Stanford 3D Scanning Repository",
         "A small figurine of Budai (Hotei), the \"laughing Buddha\" of Chinese folk tradition, a symbol of contentment and good fortune. "
         "Laser-scanned at Stanford in the 1990s, it became one of the classic test models of computer graphics. "
         "The full scan has about 1.1 million triangles; this exhibit uses a 98,601-triangle version, shown in gold.",
         "Stanford Computer Graphics Laboratory"});
    add("Winged Victory of Samothrace", "nike.obj", {-6.0f, -4.6f}, {1.0f, 1.0f, 1.0f}, 1.6f, marble, "White marble (metallic 0.0)",
        {"Unknown Hellenistic sculptor", "c. 190 BC", "Louvre, Paris",
         "Parian marble statue of Nike, the Greek goddess of victory, about 2.4 m tall. "
         "She alights on the prow of a warship, probably commemorating a naval victory. "
         "Found on the island of Samothrace in 1863, she now stands at the top of the Daru staircase in the Louvre.",
         "Sketchfab (Ron), CC BY"});
    // 다비드 모델은 머리 부분만 있는 흉상이라 실제 머리 크기에 가깝게 작게, 받침대는 눈높이로
    add("David (head)", "david.obj", {0.0f, -4.6f}, {0.7f, 1.3f, 0.7f}, 0.7f, marble, "Marble (metallic 0.0)",
        {"Michelangelo", "1501-1504", "Galleria dell'Accademia, Florence",
         "Head of Michelangelo's David, carved from a single block of Carrara marble when the artist was in his twenties. "
         "The full statue is 5.17 m tall and shows the biblical hero just before his fight with Goliath. "
         "This scan was made from a full-size bronze copy in Fawick Park, Sioux Falls, and is shown here in white marble.",
         "Sketchfab (jerryfisher), CC BY"});
    add("The Thinker", "thinker.obj", {6.0f, -4.6f}, {1.0f, 1.0f, 1.0f}, 1.2f, bronze, "Bronze (metallic 0.9)",
        {"Auguste Rodin", "1880 (conceived)", "Musee Rodin, Paris (and many other casts)",
         "Conceived in 1880 as part of The Gates of Hell, where the seated figure originally represented the poet Dante "
         "contemplating his work. Enlarged and cast in bronze as an independent sculpture in 1904, "
         "it has become a universal image of philosophy and deep thought.",
         "Sketchfab (Rigsters), CC BY"});
    add("Venus de Milo", "venus.obj", {-7.0f, 3.2f}, {1.0f, 1.0f, 1.0f}, 1.6f, marble, "Marble (metallic 0.0)",
        {"Attributed to Alexandros of Antioch", "c. 150-125 BC", "Louvre, Paris",
         "Hellenistic marble statue of Aphrodite, about 2 m tall, discovered on the island of Milos in 1820. "
         "Her lost arms have made her one of the most famous and debated works in the Louvre. "
         "This model is a scan of a plaster cast (KAS434/1) in the Royal Cast Collection at SMK, Copenhagen.",
         "Sketchfab (SMK - National Gallery of Denmark), CC0"});
    add("Lucy", "lucy.obj", {7.0f, 3.2f}, {1.0f, 1.0f, 1.0f}, 1.5f, plaster, "Plaster (metallic 0.0, rough)",
        {"Unknown", "-", "Stanford 3D Scanning Repository",
         "Statuette of a winged angel scanned by the Stanford Computer Graphics Laboratory. "
         "The original scan has about 28 million triangles, making it one of the largest classic test models. "
         "Shown here in rough white plaster to contrast with the polished metals in the hall.",
         "Stanford Computer Graphics Laboratory"});
    exhibits[0]->autoRotate = true;
    gExhibits = &exhibits;

    // 조각상 로드 → 정규화 → 정점 용접 → BVH → QEM으로 LOD 생성 (결과는 assets/cache에 저장해 다음 실행부터 재사용)
    std::error_code cacheErr;  // 읽기 전용 폴더에서 실행해도 멈추지 않도록 (캐시 없이 매번 QEM)
    std::filesystem::create_directories(assetPath("cache"), cacheErr);
    Mesh plinthBody[6], plinthReveal[6];
    std::vector<AABB2D> obstacles;
    std::vector<SpotLight> spots;
    std::vector<glm::vec3> spotPivots;  // 조명 기구가 레일에 매달린 지점
    for (size_t i = 0; i < exhibits.size(); ++i) {
        Exhibit& e = *exhibits[i];
        std::string path = assetPath("models/") + e.objFile;
        MeshData data;
        if (loadObj(path, data)) {
            e.loaded = true;
            normalizeToHeight(data, e.height);
            data = weldVertices(data);
            e.bvh.build(data);
            uint64_t stamp = (uint64_t)std::filesystem::file_size(path) * 31 + (uint64_t)(e.height * 1000.0f);
            std::string cache = assetPath("cache/") + e.objFile + ".lod";
            LodLevels lods = buildLods(std::move(data), e.bvh, cache, stamp);
            for (int l = 0; l < LOD_COUNT; ++l) {
                e.lods[l].upload(lods.level[l]);
                e.lodTriangles[l] = e.lods[l].triangleCount();
            }
            e.lodBuildMs = lods.buildMs;
            e.lodFromCache = lods.fromCache;
            std::printf("[Exhibit] %-30s LOD0 %7zu  LOD1 %6zu  LOD2 %5zu tris  (%s %.0f ms)\n", e.name.c_str(),
                        e.lodTriangles[0], e.lodTriangles[1], e.lodTriangles[2], e.lodFromCache ? "cache" : "QEM", e.lodBuildMs);
        } else {
            data = Primitives::sphere(0.5f);  // 모델이 없으면 임시 구
            normalizeToHeight(data, 0.8f);
            e.bvh.build(data);
            for (int l = 0; l < LOD_COUNT; ++l) {
                e.lods[l].upload(data);
                e.lodTriangles[l] = e.lods[l].triangleCount();
            }
            std::cout << "[Exhibit] " << e.name << ": " << e.objFile << " not found, using placeholder\n";
        }

        // 받침대: 본체가 바닥에서 6cm 떠 있고 그 아래는 안쪽으로 들어간 어두운 띠 (미술관 플린스 형태)
        glm::vec3 ps = e.pedestalSize;
        plinthBody[i].upload(Primitives::box({ps.x, ps.y - 0.06f, ps.z}));
        plinthReveal[i].upload(Primitives::box({ps.x - 0.08f, 0.06f, ps.z - 0.08f}));
        glm::vec2 half(ps.x * 0.5f, ps.z * 0.5f);
        if (i == 0) half = glm::vec2(1.35f);  // 중앙 작품은 차단봉 둘레까지 못 들어감
        obstacles.push_back({e.floorPos - half, e.floorPos + half});

        // 천장 레일에 달린 스포트라이트가 조각상 중심을 비춤 (관람객 쪽으로 약간 앞에서)
        SpotLight s;
        float towardViewer = e.floorPos.y < 0.0f ? 1.6f : -1.6f;
        if (i == 0) towardViewer = 1.6f;
        glm::vec3 pivot(e.floorPos.x, ROOM_H - 0.38f, e.floorPos.y + towardViewer);
        glm::vec3 target(e.floorPos.x, ps.y + e.height * 0.5f, e.floorPos.y);
        s.direction = glm::normalize(target - pivot);
        s.position = pivot + s.direction * 0.21f;  // 원통 앞쪽 렌즈 위치
        spots.push_back(s);
        spotPivots.push_back(pivot);
    }
    for (const glm::vec2& p : pillarPos) obstacles.push_back({p - glm::vec2(0.36f), p + glm::vec2(0.36f)});

    // 천장 점광원 4개 (낮 모드의 전체 조명, 천창처럼 보이는 발광 패널)
    std::vector<PointLight> points;
    for (glm::vec2 p : {glm::vec2(-5.0f, -1.0f), glm::vec2(5.0f, -1.0f), glm::vec2(-5.0f, 4.5f), glm::vec2(5.0f, 4.5f)})
        points.push_back({glm::vec3(p.x, ROOM_H - 0.3f, p.y)});
    Mesh panelMesh(Primitives::box({2.4f, 0.04f, 1.0f}));

    // 차단봉 4개와 그 사이에 처진 로프 (포물선으로 근사)
    const float postR = 1.3f, ropeY = 0.86f, sag = 0.12f;
    const glm::vec2 postPos[4] = {{-postR, -postR}, {postR, -postR}, {postR, postR}, {-postR, postR}};
    MeshData ropes;
    for (int k = 0; k < 4; ++k) {
        glm::vec3 a(postPos[k].x, ropeY, postPos[k].y), b(postPos[(k + 1) % 4].x, ropeY, postPos[(k + 1) % 4].y);
        std::vector<glm::vec3> path;
        for (int s = 0; s <= 16; ++s) {
            float t = s / 16.0f;
            path.push_back(glm::mix(a, b, t) - glm::vec3(0, sag * 4.0f * t * (1.0f - t), 0));
        }
        Primitives::append(ropes, Primitives::tube(path, 0.018f));
    }
    Mesh ropeMesh(ropes);

    // 벤치 2개: 중앙 작품 앞, 다비드 앞
    const glm::vec2 benchPos[2] = {{0.0f, 3.0f}, {0.0f, -2.6f}};
    for (const glm::vec2& b : benchPos) obstacles.push_back({b - glm::vec2(1.0f, 0.23f), b + glm::vec2(1.0f, 0.23f)});

    // --- 정적인 물체 목록: 그림자 패스, SSAO 패스, 장면 패스가 같은 목록을 사용 ---
    std::vector<Prop> props;
    auto at = [](float x, float y, float z) { return glm::translate(glm::mat4(1.0f), glm::vec3(x, y, z)); };
    glm::mat4 I(1.0f);
    props.push_back({&floorMesh, &floorMat, I, false});
    props.push_back({&wallMesh, &wallMat, I, false});
    props.push_back({&accentMesh, &accentMat, I, false});
    // 전시 타이틀 패널: 입구에서 정면으로 보이는 포인트 벽 위쪽
    Mesh titleMesh(Primitives::box({4.8f, 1.0f, 0.05f}));
    Texture titleTex;
    Material titleMat{{0.2f, 0.18f, 0.18f}, 0.0f, 0.8f};
    {
        std::vector<uint8_t> px = ProceduralTex::titlePanel("THE SCULPTURE HALL", "SIX MASTERPIECES IN GOLD, BRONZE, MARBLE AND PLASTER", 2400, 500);
        if (!px.empty()) {
            titleTex.create(2400, 500, px);
            titleMat = Material{{1.0f, 1.0f, 1.0f}, 0.3f, 0.45f, &titleTex, {1.0f / 4.8f, 1.0f / 1.0f}};
            titleMat.emissive = 0.35f;   // 뒤에서 은은하게 비추는 사인처럼 밤에도 읽히게
        }
    }
    props.push_back({&titleMesh, &titleMat, at(0.0f, 3.75f, -hz + 0.03f), false});
    props.push_back({&ceilMesh, &ceilMat, I, false});
    props.push_back({&skirtingMesh, &skirtingMat, I, false});
    props.push_back({&corridorWallMesh, &corridorMat, I, false});
    props.push_back({&corridorFloorMesh, &corridorFloorMat, I, false});
    props.push_back({&doorJamb, &darkMetal, at(-doorHalf - 0.07f, 0, hz), false});
    props.push_back({&doorJamb, &darkMetal, at(doorHalf + 0.07f, 0, hz), false});
    props.push_back({&doorLintel, &darkMetal, at(0, doorH, hz), false});
    for (const glm::vec2& p : pillarPos) {
        props.push_back({&pillarShaft, &pillarMat, at(p.x, 0, p.y), true});
        props.push_back({&pillarBase, &pedestalMat, at(p.x, 0, p.y), true});
        props.push_back({&pillarBase, &pedestalMat, at(p.x, ROOM_H - 0.22f, p.y), true});
    }
    // 명판 글자: 작품명(e.name)으로 텍스처를 코드에서 만들어 명판 앞면에 입힘 (글꼴이 없으면 빈 청동판)
    std::vector<std::unique_ptr<Texture>> plaqueTex;
    std::vector<Material> plaqueTextMat(exhibits.size(), plaqueMat);
    for (size_t i = 0; i < exhibits.size(); ++i) {
        std::vector<uint8_t> px = ProceduralTex::plaqueText(exhibits[i]->name, 1024, 600);
        if (px.empty()) continue;
        plaqueTex.push_back(std::make_unique<Texture>());
        plaqueTex.back()->create(1024, 600, px);
        // 명판 크기 0.34 m x 0.2 m -> 앞면 UV(미터 단위)를 0~1로 맞춤
        plaqueTextMat[i] = Material{{1.0f, 1.0f, 1.0f}, 0.5f, 0.4f, plaqueTex.back().get(), {1.0f / 0.34f, 1.0f / 0.2f}};
    }
    for (size_t i = 0; i < exhibits.size(); ++i) {
        const Exhibit& e = *exhibits[i];
        glm::vec3 ps = e.pedestalSize;
        props.push_back({&plinthBody[i], &pedestalMat, at(e.floorPos.x, 0.06f, e.floorPos.y), true});
        props.push_back({&plinthReveal[i], &revealMat, at(e.floorPos.x, 0.0f, e.floorPos.y), false});
        // 명판: 입구 쪽(+z) 면. 입구에서 들어오면서 모든 작품의 명판이 보이도록
        float side = 1.0f;
        glm::mat4 plaque = at(e.floorPos.x, ps.y - 0.34f, e.floorPos.y + side * (ps.z * 0.5f + 0.006f));
        props.push_back({&plaqueMesh, &plaqueTextMat[i], plaque, false});
    }
    for (const glm::vec2& b : benchPos) {
        props.push_back({&benchSeat, &benchWood, at(b.x, 0.4f, b.y), true});
        props.push_back({&benchLeg, &darkMetal, at(b.x - 0.85f, 0, b.y), true});
        props.push_back({&benchLeg, &darkMetal, at(b.x + 0.85f, 0, b.y), true});
    }
    for (const glm::vec2& p : postPos) {
        props.push_back({&postBase, &brass, at(p.x, 0, p.y), true});
        props.push_back({&postMesh, &brass, at(p.x, 0, p.y), true});
        props.push_back({&postTop, &brass, at(p.x, 0.92f, p.y), true});
    }
    props.push_back({&ropeMesh, &velvet, I, true});
    for (float z : {-3.0f, 1.6f}) props.push_back({&railMesh, &darkMetal, at(0, ROOM_H - 0.035f, z), false});
    for (size_t i = 0; i < spots.size(); ++i) {
        glm::vec3 pv = spotPivots[i];
        glm::mat4 stem = glm::scale(at(pv.x, pv.y, pv.z), glm::vec3(1.0f, ROOM_H - 0.035f - pv.y, 1.0f));
        props.push_back({&stemMesh, &darkMetal, stem, false});
        props.push_back({&canMesh, &darkMetal, alignY(pv - spots[i].direction * 0.06f, spots[i].direction), false});
    }

    AABB2D roomBounds{{-hx, -hz}, {hx, hz}};

    ShadowMaps shadowMaps;
    // layer 0~5 = 스포트라이트, 마지막 layer = 방향광
    const int dirShadowLayer = (int)spots.size();
    shadowMaps.create(SHADOW_SIZE, dirShadowLayer + 1);
    HdrTarget hdr;
    ColorTarget ldr;
    Ssao ssao;
    if (!ssao.init()) return 1;
    GLuint emptyVao;  // 화면 전체 삼각형용 (정점 데이터 없음, 코어 프로필은 VAO가 필요)
    glGenVertexArrays(1, &emptyVao);

    if (!shotPath.empty() && shotView >= 0) enterViewing(shotView);
    if (shotClick.x >= 0.0f) {
        int w, h;
        glfwGetWindowSize(window, &w, &h);
        g.pickX = shotClick.x * w;
        g.pickY = shotClick.y * h;
        g.pickRequested = 1;
    }

    glEnable(GL_DEPTH_TEST);

    double lastTime = glfwGetTime();
    int frame = 0;
    while (!glfwWindowShouldClose(window)) {
        double now = glfwGetTime();
        float dt = (float)(now - lastTime);
        lastTime = now;
        glfwPollEvents();
        g.trianglesDrawn = 0;

        int fbw, fbh, winW, winH;
        glfwGetFramebufferSize(window, &fbw, &fbh);
        glfwGetWindowSize(window, &winW, &winH);
        if (fbw == 0 || fbh == 0) continue;  // 최소화 상태
        float aspect = (float)fbw / fbh;

        // --- 이동 ---
        if (g.camera.mode == Camera::Mode::Walk) {
            if (!ImGui::GetIO().WantCaptureKeyboard && !gShotMode) {
                glm::vec3 dir(0.0f);
                if (glfwGetKey(window, GLFW_KEY_W) == GLFW_PRESS) dir.z += 1;
                if (glfwGetKey(window, GLFW_KEY_S) == GLFW_PRESS) dir.z -= 1;
                if (glfwGetKey(window, GLFW_KEY_D) == GLFW_PRESS) dir.x += 1;
                if (glfwGetKey(window, GLFW_KEY_A) == GLFW_PRESS) dir.x -= 1;
                bool fast = glfwGetKey(window, GLFW_KEY_LEFT_SHIFT) == GLFW_PRESS;
                g.camera.move(dir, dt, fast, roomBounds, obstacles);
            }
        } else {
            if (g.selected >= 0) g.camera.orbitTarget = exhibits[g.selected]->center();
            g.camera.updateOrbit(roomBounds, !shotPath.empty() ? 1.0f : dt);
        }
        for (auto& e : exhibits)
            if (e->autoRotate) e->rotationDeg = fmodf(e->rotationDeg + 20.0f * dt, 360.0f);

        // --- picking (BVH) ---
        if (g.pickRequested) {
            int hit = pickExhibit(screenRay(g.pickX, g.pickY, winW, winH, aspect), exhibits);
            bool doubleClick = g.pickRequested == 2;
            g.pickRequested = 0;
            if (hit >= 0) {
                if (doubleClick && hit == g.selected && g.camera.mode == Camera::Mode::Walk) enterViewing(hit);
                else if (hit != g.selected && g.camera.mode == Camera::Mode::Orbit) enterViewing(hit);
                g.selected = hit;
            } else if (g.camera.mode == Camera::Mode::Walk) {
                g.selected = -1;
            }
        }

        // --- LOD 선택: 카메라와의 거리에 따라 (감상 중인 작품은 항상 원본) ---
        for (size_t i = 0; i < exhibits.size(); ++i) {
            Exhibit& e = *exhibits[i];
            float d = glm::length(g.camera.position - e.center());
            int lod = d < g.render.lodDistance1 ? 0 : d < g.render.lodDistance2 ? 1 : 2;
            if (g.camera.mode == Camera::Mode::Orbit && (int)i == g.selected) lod = 0;
            if (g.render.forcedLod >= 0) lod = g.render.forcedLod;
            e.currentLod = lod;
        }

        // --- 1) 그림자 패스: 조명마다 빛의 시점에서 깊이 맵을 그림 ---
        std::vector<glm::mat4> spotMats(spots.size());
        glm::vec3 dirDir = glm::normalize(g.lighting.dirDirection);
        glm::mat4 dirMat = dirShadowMatrix(dirDir);
        bool dirOn = g.lighting.dirEnabled && g.lighting.dirIntensity > 0.0f;
        if (g.render.shadows) {
            depthShader.use();
            glEnable(GL_POLYGON_OFFSET_FILL);
            glPolygonOffset(2.0f, 4.0f);  // 깊이를 조금 뒤로 밀어 shadow acne 줄임
            auto drawCasters = [&](const glm::mat4& lightMat) {
                depthShader.set("uLightMat", lightMat);
                for (const Prop& p : props) {
                    if (!p.castsShadow) continue;  // 벽, 바닥처럼 그림자를 받기만 하는 면은 제외
                    depthShader.set("uModel", p.model);
                    p.mesh->draw();
                }
                for (const auto& e : exhibits) {
                    depthShader.set("uModel", e->modelMatrix());
                    e->lods[std::max(e->currentLod, 1)].draw();  // 그림자는 LOD1로도 충분 (성능)
                }
            };
            for (size_t i = 0; i < spots.size(); ++i) {
                spotMats[i] = spotShadowMatrix(spots[i]);
                if (!spots[i].enabled) continue;
                shadowMaps.beginLayer((int)i);
                drawCasters(spotMats[i]);
            }
            if (dirOn) {
                shadowMaps.beginLayer(dirShadowLayer);
                drawCasters(dirMat);
            }
            glDisable(GL_POLYGON_OFFSET_FILL);
        }

        // --- 2) SSAO 패스: view 공간 normal/깊이를 그리고 주변 차폐를 계산 ---
        glm::mat4 view = g.camera.view(), proj = g.camera.projection(aspect);
        if (g.render.ssao) {
            ssao.resize(fbw, fbh);
            Shader& gs = ssao.beginGeometry(view, proj);
            auto drawGeom = [&](const Mesh& mesh, const glm::mat4& model) {
                gs.set("uModel", model);
                gs.set("uNormalMat", glm::mat3(glm::transpose(glm::inverse(view * model))));
                mesh.draw();
            };
            for (const Prop& p : props) drawGeom(*p.mesh, p.model);
            for (const auto& e : exhibits) drawGeom(e->lods[e->currentLod], e->modelMatrix());
            ssao.compute(proj, g.render.ssaoRadius, 0.025f, g.render.ssaoPower);
        }

        // --- 3) 장면 패스: HDR 버퍼에 그림 ---
        hdr.resize(fbw, fbh, 4);
        hdr.bindForScene();
        glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
        glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
        glPolygonMode(GL_FRONT_AND_BACK, g.render.wireframe ? GL_LINE : GL_FILL);

        shader.use();
        shader.set("uView", view);
        shader.set("uProj", proj);
        shader.set("uAO", 4);
        ssao.bindResult(4);
        shader.set("uUseAO", g.render.ssao ? 1 : 0);
        shader.set("uAOStrength", g.render.ssaoStrength);
        shader.set("uScreenSize", glm::vec2((float)fbw, (float)fbh));
        shader.set("uViewPos", g.camera.position);
        shader.set("uRenderMode", g.render.viewMode);
        shader.set("uLightingModel", g.render.lightingModel);
        shader.set("uTex", 0);
        shader.set("uTriColor", 1);
        shader.set("uTriNormal", 2);
        shader.set("uShadowMap", 3);
        shadowMaps.bind(3);
        floorTex.bind(0);  // 텍스처를 안 쓰는 물체를 그릴 때도 각 sampler에 유효한 텍스처가 묶여 있도록
        goldC.bind(1);
        goldN.bind(2);
        shader.set("uShadowsOn", g.render.shadows ? 1 : 0);
        shader.set("uPcfRadius", g.render.pcfRadius);
        shader.set("uUseNormalMap", g.render.normalMaps ? 1 : 0);
        shader.set("uFlatColor", glm::vec4(0.0f));
        shader.set("uAmbient", g.lighting.ambient);
        shader.set("uDirLightDir", dirDir);
        shader.set("uDirLightColor", dirOn ? g.lighting.dirColor * g.lighting.dirIntensity : glm::vec3(0.0f));
        shader.set("uDirShadowLayer", dirOn ? dirShadowLayer : -1);
        shader.set("uDirShadowMat", dirMat);

        int n = 0;
        for (size_t i = 0; i < spots.size(); ++i) {
            const SpotLight& s = spots[i];
            if (!s.enabled || n >= MAX_SPOTS) continue;
            std::string base = "uSpots[" + std::to_string(n) + "].";
            shader.set((base + "position").c_str(), s.position);
            shader.set((base + "direction").c_str(), s.direction);
            shader.set((base + "color").c_str(), s.color);
            shader.set((base + "intensity").c_str(), s.intensity * g.lighting.spotMaster);
            shader.set((base + "innerCos").c_str(), glm::cos(glm::radians(s.innerDeg)));
            shader.set((base + "outerCos").c_str(), glm::cos(glm::radians(s.outerDeg)));
            shader.set((base + "shadowLayer").c_str(), (int)i);
            shader.set(("uSpotShadowMat[" + std::to_string(n) + "]").c_str(), spotMats[i]);
            ++n;
        }
        shader.set("uNumSpots", n);

        int np = 0;
        if (g.lighting.pointsEnabled) {
            for (const PointLight& p : points) {
                std::string base = "uPoints[" + std::to_string(np) + "].";
                shader.set((base + "position").c_str(), p.position);
                shader.set((base + "color").c_str(), p.color);
                shader.set((base + "intensity").c_str(), g.lighting.pointIntensity);
                if (++np >= MAX_POINTS) break;
            }
        }
        shader.set("uNumPoints", np);

        for (const Prop& p : props) drawMesh(shader, *p.mesh, *p.mat, p.model);

        const glm::vec3 lodColors[LOD_COUNT] = {{0.2f, 0.75f, 0.3f}, {0.95f, 0.75f, 0.15f}, {0.9f, 0.25f, 0.2f}};
        for (size_t i = 0; i < exhibits.size(); ++i) {
            Exhibit& e = *exhibits[i];
            glm::vec4 tint = g.render.curatorMode ? glm::vec4(lodColors[e.currentLod], 0.55f) : glm::vec4(0.0f);
            // 선택 표시는 걸어 다닐 때만 (감상 중에는 원래 재질을 그대로 보여줌)
            bool glow = (int)i == g.selected && g.camera.mode == Camera::Mode::Walk;
            glm::vec3 highlight = glow ? glm::vec3(0.35f, 0.25f, 0.06f) : glm::vec3(0.0f);
            drawMesh(shader, e.lods[e.currentLod], e.material, e.modelMatrix(), tint, highlight);

            // 스포트라이트 렌즈: 켜져 있으면 발광
            Material fx = fixtureMat;
            fx.emissive = spots[i].enabled ? 12.0f : 0.0f;
            fx.albedo = spots[i].enabled ? spots[i].color : glm::vec3(0.1f);
            drawMesh(shader, lensMesh, fx, alignY(spotPivots[i] + spots[i].direction * 0.2f, spots[i].direction));
        }
        for (const PointLight& p : points) {
            Material fx = fixtureMat;
            fx.emissive = g.lighting.pointsEnabled ? 3.0f : 0.0f;
            fx.albedo = g.lighting.pointsEnabled ? p.color : glm::vec3(0.2f);
            drawMesh(shader, panelMesh, fx, glm::translate(glm::mat4(1.0f), glm::vec3(p.position.x, ROOM_H - 0.04f, p.position.z)));
        }

        // 큐레이터 모드: 조각상 위에 삼각형 뼈대를 겹쳐 그림
        if (g.render.curatorMode && !g.render.wireframe) {
            glPolygonMode(GL_FRONT_AND_BACK, GL_LINE);
            glEnable(GL_POLYGON_OFFSET_LINE);
            glPolygonOffset(-1.0f, -1.0f);
            for (auto& e : exhibits) {
                shader.set("uFlatColor", glm::vec4(lodColors[e->currentLod] * 0.6f, 1.0f));  // 선 색 = LOD 단계
                shader.set("uModel", e->modelMatrix());
                e->lods[e->currentLod].draw();
            }
            shader.set("uFlatColor", glm::vec4(0.0f));
            glDisable(GL_POLYGON_OFFSET_LINE);
        }
        glPolygonMode(GL_FRONT_AND_BACK, GL_FILL);

        // --- 4) 톤 매핑 패스: HDR → 8비트 화면 버퍼 ---
        hdr.resolve();
        ldr.resize(fbw, fbh);
        ldr.bind();
        glDisable(GL_DEPTH_TEST);
        postShader.use();
        postShader.set("uHdr", 0);
        postShader.set("uExposure", g.render.exposure);
        postShader.set("uToneMap", g.render.toneMap);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, hdr.colorTexture());
        glBindVertexArray(emptyVao);
        glDrawArrays(GL_TRIANGLES, 0, 3);
        glBindVertexArray(0);
        glEnable(GL_DEPTH_TEST);

        // --- UI ---
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        bool uiVisible = g.showUI && (shotPath.empty() || shotUI);
        if (shotPath.empty() || shotUI) drawLabels(g, exhibits, proj * view);
        if (uiVisible) drawMainPanel(g, exhibits, spots);
        if (uiVisible) drawArtworkPanel(g, exhibits);
        if (uiVisible && g.render.curatorMode) drawCuratorPanel(g, exhibits);
        ImGui::Render();
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        if (g.screenshotRequested) {
            saveScreenshot(timestampName(), ldr, fbw, fbh);
            g.screenshotRequested = false;
        }
        if (!shotPath.empty() && ++frame == 8) {
            saveScreenshot(shotPath, ldr, fbw, fbh);
            glfwSetWindowShouldClose(window, true);
        }
        ldr.blitToScreen();
        glfwSwapBuffers(window);
    }
    glDeleteVertexArrays(1, &emptyVao);
    }  // 장면 리소스 해제

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

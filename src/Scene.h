#pragma once
// 장면 데이터: 재질, 조명, 전시물, 앱 상태 (main.cpp와 UI.cpp가 함께 사용)
#include <glm/glm.hpp>
#include <memory>
#include <string>
#include <vector>

#include "BVH.h"
#include "Camera.h"
#include "Lod.h"
#include "Mesh.h"
#include "Texture.h"

constexpr float ROOM_W = 20.0f, ROOM_D = 14.0f, ROOM_H = 6.0f;
constexpr int MAX_SPOTS = 8;
constexpr int MAX_POINTS = 4;

// PBR 재질: metallic(금속인가) + roughness(거친가) 두 값으로 표면을 표현
struct Material {
    glm::vec3 albedo{1.0f};
    float metallic = 0.0f;
    float roughness = 0.5f;
    const Texture* texture = nullptr;   // 전시홀 표면용 UV 텍스처
    glm::vec2 uvScale{1.0f};
    float emissive = 0.0f;
    const Texture* triColor = nullptr;  // 조각상용 triplanar 색 텍스처
    const Texture* triNormal = nullptr; // 조각상용 triplanar normal 맵
    float triScale = 1.0f;              // 1m에 텍스처가 몇 번 반복되는지
    float normalStrength = 1.0f;
};

struct SpotLight {
    glm::vec3 position, direction;
    glm::vec3 color{1.0f, 0.86f, 0.7f};  // 3000K 정도의 따뜻한 할로겐 빛
    float intensity = 420.0f;
    float innerDeg = 14.0f, outerDeg = 24.0f;
    bool enabled = true;
};

struct PointLight {
    glm::vec3 position;
    glm::vec3 color{1.0f, 0.95f, 0.88f};
    float intensity = 40.0f;
};

struct ExhibitInfo {
    std::string artist, year, origin, description, scanSource;
};

struct Exhibit {
    std::string name;
    std::string objFile;     // assets/models/ 안의 파일 이름
    glm::vec2 floorPos;      // 받침대 위치 (x, z)
    glm::vec3 pedestalSize;  // 받침대 크기
    float height;            // 조각상 높이 (m)
    Material material;
    std::string materialName;
    ExhibitInfo info;

    Mesh lods[LOD_COUNT];
    size_t lodTriangles[LOD_COUNT] = {0, 0, 0};
    double lodBuildMs = 0.0;
    bool lodFromCache = false;
    BVH bvh;                 // picking용 (원본 메시)
    bool loaded = false;     // false면 임시 구를 표시
    int currentLod = 0;

    float rotationDeg = 0.0f;
    float scale = 1.0f;
    bool autoRotate = false;

    glm::mat4 modelMatrix() const;
    glm::vec3 center() const;  // 감상 모드에서 카메라가 바라볼 점
};

struct LightingState {
    bool night = false;
    glm::vec3 ambient{0.16f, 0.16f, 0.18f};
    bool dirEnabled = true;
    glm::vec3 dirDirection{-0.35f, -1.0f, -0.25f};
    glm::vec3 dirColor{1.0f, 0.97f, 0.92f};
    float dirIntensity = 1.2f;
    bool pointsEnabled = true;
    float pointIntensity = 22.0f;
    float spotMaster = 1.0f;

    void applyDay() { night = false; ambient = glm::vec3(0.16f, 0.16f, 0.18f); dirEnabled = true; pointsEnabled = true; }
    void applyNight() { night = true; ambient = glm::vec3(0.03f, 0.03f, 0.04f); dirEnabled = false; pointsEnabled = false; }
};

struct RenderSettings {
    int lightingModel = 0;   // 0 PBR, 1 Blinn-Phong, 2 Toon
    int viewMode = 0;        // 0 Lit, 1 Normals, 2 Albedo, 3 AO only
    bool wireframe = false;
    bool shadows = true;
    int pcfRadius = 2;
    bool normalMaps = true;
    int toneMap = 2;         // 0 None, 1 Reinhard, 2 ACES
    float exposure = 1.0f;
    // LOD: -1이면 거리에 따라 자동, 0~2면 고정
    int forcedLod = -1;
    float lodDistance1 = 7.0f, lodDistance2 = 13.0f;
    bool curatorMode = false;  // 와이어프레임 + LOD 색 + 폴리곤 통계
    bool ssao = true;
    float ssaoRadius = 0.6f;   // m
    float ssaoPower = 3.0f;
    float ssaoStrength = 1.0f;
    bool labels = true;        // 가까이 가면 작품 이름표 표시
};

struct AppState {
    Camera camera;
    LightingState lighting;
    RenderSettings render;
    bool showUI = true;
    bool looking = false;          // 오른쪽 버튼으로 시점 회전 중
    double lastX = 0, lastY = 0;
    bool screenshotRequested = false;
    int selected = -1;             // 선택된 전시물 번호
    int pickRequested = 0;         // 1: 클릭, 2: 더블클릭
    double pickX = 0, pickY = 0;
    size_t trianglesDrawn = 0;
};

using ExhibitList = std::vector<std::unique_ptr<Exhibit>>;

// UI.cpp
void drawMainPanel(AppState& app, ExhibitList& exhibits, std::vector<SpotLight>& spots);
void drawArtworkPanel(AppState& app, ExhibitList& exhibits);
void drawCuratorPanel(AppState& app, ExhibitList& exhibits);
void drawLabels(AppState& app, ExhibitList& exhibits, const glm::mat4& viewProj);

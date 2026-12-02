#pragma once
#include <glm/glm.hpp>
#include <vector>

struct AABB2D {  // 바닥 평면(xz)에서의 충돌 박스
    glm::vec2 min, max;
};

// 관람객 카메라
// - Walk: 1인칭. WASD 이동, 마우스로 시점 회전, 벽/받침대 충돌
// - Orbit: 감상 모드. 선택한 작품을 중심에 두고 주위를 돌며 확대/축소
class Camera {
public:
    enum class Mode { Walk, Orbit };

    glm::vec3 position{0.0f, 1.7f, 6.0f};
    float yaw = -90.0f;   // -z 방향을 바라봄
    float pitch = -5.0f;
    float fov = 60.0f;
    float speed = 3.0f;
    float sensitivity = 0.12f;
    float radius = 0.3f;  // 관람객 몸 반경

    Mode mode = Mode::Walk;
    glm::vec3 orbitTarget{0.0f};
    float orbitYaw = 90.0f, orbitPitch = 15.0f, orbitDistance = 3.0f;

    glm::vec3 front() const;
    glm::vec3 right() const;
    glm::mat4 view() const;
    glm::mat4 projection(float aspect) const;

    void rotate(float dx, float dy);
    // dir: x=좌우, y=상하(사용 안 함), z=앞뒤 입력. 이동 후 방/장애물과 충돌 처리.
    void move(const glm::vec3& dir, float dt, bool fast,
              const AABB2D& room, const std::vector<AABB2D>& obstacles);

    // 감상 모드: 지금 서 있는 방향에서 target을 바라보며 시작. 나가면 원래 자리로 돌아감
    void enterOrbit(const glm::vec3& target, float distance);
    void exitOrbit();
    void orbit(float dx, float dy);
    void zoomOrbit(float amount);
    void updateOrbit(const AABB2D& room, float dt);  // 위치를 부드럽게 따라가게 함

private:
    glm::vec3 savedPosition_{0.0f};
    float savedYaw_ = 0.0f, savedPitch_ = 0.0f;
    float targetDistance_ = 3.0f;
};

#include "Camera.h"
#include <glm/gtc/matrix_transform.hpp>
#include <algorithm>
#include <cmath>

glm::vec3 Camera::front() const {
    float y = glm::radians(yaw), p = glm::radians(pitch);
    return glm::normalize(glm::vec3(std::cos(y) * std::cos(p), std::sin(p), std::sin(y) * std::cos(p)));
}

glm::vec3 Camera::right() const {
    return glm::normalize(glm::cross(front(), glm::vec3(0, 1, 0)));
}

glm::mat4 Camera::view() const {
    return glm::lookAt(position, position + front(), glm::vec3(0, 1, 0));
}

glm::mat4 Camera::projection(float aspect) const {
    return glm::perspective(glm::radians(fov), aspect, 0.05f, 100.0f);
}

void Camera::rotate(float dx, float dy) {
    yaw += dx * sensitivity;
    pitch = std::clamp(pitch - dy * sensitivity, -89.0f, 89.0f);
}

void Camera::move(const glm::vec3& dir, float dt, bool fast,
                  const AABB2D& room, const std::vector<AABB2D>& obstacles) {
    // 걷는 느낌을 위해 수평면에서만 이동
    glm::vec3 f = front();
    glm::vec3 flat = glm::normalize(glm::vec3(f.x, 0.0f, f.z));
    glm::vec3 r = right();
    glm::vec3 delta = flat * dir.z + r * dir.x;
    if (glm::length(delta) > 0.0f) delta = glm::normalize(delta);
    position += delta * speed * (fast ? 2.5f : 1.0f) * dt;

    // 받침대 충돌: 반경만큼 키운 박스 밖으로 가장 짧은 축 방향으로 밀어냄
    for (const AABB2D& b : obstacles) {
        float minX = b.min.x - radius, maxX = b.max.x + radius;
        float minZ = b.min.y - radius, maxZ = b.max.y + radius;
        if (position.x > minX && position.x < maxX && position.z > minZ && position.z < maxZ) {
            float pushL = position.x - minX, pushR = maxX - position.x;
            float pushB = position.z - minZ, pushF = maxZ - position.z;
            float m = std::min({pushL, pushR, pushB, pushF});
            if (m == pushL) position.x = minX;
            else if (m == pushR) position.x = maxX;
            else if (m == pushB) position.z = minZ;
            else position.z = maxZ;
        }
    }

    // 벽 충돌: 방 안쪽으로 제한
    position.x = std::clamp(position.x, room.min.x + radius, room.max.x - radius);
    position.z = std::clamp(position.z, room.min.y + radius, room.max.y - radius);
}

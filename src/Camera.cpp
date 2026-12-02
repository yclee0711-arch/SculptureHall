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

void Camera::enterOrbit(const glm::vec3& target, float distance) {
    if (mode == Mode::Walk) {
        savedPosition_ = position;
        savedYaw_ = yaw;
        savedPitch_ = pitch;
    }
    mode = Mode::Orbit;
    orbitTarget = target;
    // 관람객이 서 있던 쪽에서 바라보도록 현재 위치의 방향각으로 시작
    glm::vec3 offset = position - target;
    orbitYaw = glm::degrees(std::atan2(offset.z, offset.x));
    orbitPitch = 12.0f;
    orbitDistance = glm::clamp(glm::length(glm::vec2(offset.x, offset.z)), 1.0f, 8.0f);
    targetDistance_ = distance;
}

void Camera::exitOrbit() {
    if (mode != Mode::Orbit) return;
    mode = Mode::Walk;
    position = savedPosition_;
    yaw = savedYaw_;
    pitch = savedPitch_;
}

void Camera::orbit(float dx, float dy) {
    orbitYaw += dx * sensitivity * 2.0f;
    orbitPitch = std::clamp(orbitPitch + dy * sensitivity, -10.0f, 75.0f);
}

void Camera::zoomOrbit(float amount) {
    targetDistance_ = std::clamp(targetDistance_ - amount * 0.25f, 0.8f, 7.0f);
}

void Camera::updateOrbit(const AABB2D& room, float dt) {
    // 거리를 목표값으로 서서히 이동 (진입할 때 다가가는 연출)
    orbitDistance += (targetDistance_ - orbitDistance) * std::min(1.0f, dt * 4.0f);
    float y = glm::radians(orbitYaw), p = glm::radians(orbitPitch);
    glm::vec3 offset(std::cos(y) * std::cos(p), std::sin(p), std::sin(y) * std::cos(p));
    position = orbitTarget + offset * orbitDistance;
    position.x = std::clamp(position.x, room.min.x + radius, room.max.x - radius);
    position.z = std::clamp(position.z, room.min.y + radius, room.max.y - radius);
    position.y = std::clamp(position.y, 0.2f, 5.8f);
    // 카메라가 항상 target을 바라보도록 yaw/pitch를 맞춤
    glm::vec3 look = glm::normalize(orbitTarget - position);
    yaw = glm::degrees(std::atan2(look.z, look.x));
    pitch = glm::degrees(std::asin(glm::clamp(look.y, -1.0f, 1.0f)));
}

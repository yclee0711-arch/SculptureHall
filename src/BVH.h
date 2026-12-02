#pragma once
#include "Mesh.h"
#include <glm/glm.hpp>
#include <vector>

struct Ray {
    glm::vec3 origin, dir;
};

struct RayHit {
    float t = 0.0f;        // origin + dir * t 가 교차점
    uint32_t triangle = 0;
    float u = 0, v = 0;    // 무게중심 좌표 (교차점 = (1-u-v)*A + u*B + v*C)
};

// 삼각형을 감싸는 상자(AABB)를 트리로 쌓은 가속 구조 (Bounding Volume Hierarchy)
// 광선이 상자에 맞지 않으면 그 안의 삼각형은 검사하지 않으므로, 수십만 개 삼각형도 빠르게 교차 검사 가능.
class BVH {
public:
    void build(const MeshData& mesh);
    bool intersect(const Ray& ray, RayHit& hit, float tMax = 1e30f) const;
    bool empty() const { return nodes_.empty(); }
    size_t nodeCount() const { return nodes_.size(); }
    glm::vec3 boundsMin() const { return nodes_.empty() ? glm::vec3(0) : nodes_[0].bmin; }
    glm::vec3 boundsMax() const { return nodes_.empty() ? glm::vec3(0) : nodes_[0].bmax; }

    // 교차점에서 정점 normal을 보간한 값
    glm::vec3 interpolatedNormal(const RayHit& hit) const;

private:
    struct Node {
        glm::vec3 bmin, bmax;
        uint32_t first = 0;   // 잎: 첫 삼각형 위치, 내부 노드: 왼쪽 자식 번호 (오른쪽 = 왼쪽 + 1)
        uint32_t count = 0;   // 잎이면 삼각형 개수, 내부 노드면 0
    };
    void subdivide(uint32_t nodeIdx);
    void updateBounds(uint32_t nodeIdx);

    std::vector<Node> nodes_;
    std::vector<uint32_t> triOrder_;       // 노드가 가리키는 삼각형 번호 (정렬됨)
    std::vector<glm::vec3> pos_, nrm_;
    std::vector<uint32_t> idx_;
    std::vector<glm::vec3> centroid_;
};

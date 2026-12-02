#include "BVH.h"
#include <algorithm>
#include <cfloat>
#include <cmath>

namespace {
constexpr uint32_t LEAF_SIZE = 4;

// 광선과 상자의 교차 (slab 방법). 맞으면 들어가는 거리, 안 맞으면 FLT_MAX
float rayBox(const Ray& r, const glm::vec3& invDir, const glm::vec3& bmin, const glm::vec3& bmax, float tMax) {
    glm::vec3 t0 = (bmin - r.origin) * invDir;
    glm::vec3 t1 = (bmax - r.origin) * invDir;
    glm::vec3 tmin = glm::min(t0, t1), tmax = glm::max(t0, t1);
    float enter = std::max({tmin.x, tmin.y, tmin.z, 0.0f});
    float exit = std::min({tmax.x, tmax.y, tmax.z, tMax});
    return enter <= exit ? enter : FLT_MAX;
}

// 광선과 삼각형의 교차 (Möller–Trumbore)
bool rayTriangle(const Ray& r, const glm::vec3& a, const glm::vec3& b, const glm::vec3& c, float& t, float& u, float& v) {
    glm::vec3 e1 = b - a, e2 = c - a;
    glm::vec3 p = glm::cross(r.dir, e2);
    float det = glm::dot(e1, p);
    if (std::abs(det) < 1e-12f) return false;  // 평행
    float inv = 1.0f / det;
    glm::vec3 s = r.origin - a;
    u = glm::dot(s, p) * inv;
    if (u < 0.0f || u > 1.0f) return false;
    glm::vec3 q = glm::cross(s, e1);
    v = glm::dot(r.dir, q) * inv;
    if (v < 0.0f || u + v > 1.0f) return false;
    t = glm::dot(e2, q) * inv;
    return t > 1e-6f;
}
}  // namespace

void BVH::build(const MeshData& mesh) {
    pos_.clear(); nrm_.clear();
    for (const Vertex& v : mesh.vertices) {
        pos_.push_back(v.position);
        nrm_.push_back(v.normal);
    }
    idx_ = mesh.indices;
    size_t triCount = idx_.size() / 3;
    triOrder_.resize(triCount);
    centroid_.resize(triCount);
    for (uint32_t i = 0; i < triCount; ++i) {
        triOrder_[i] = i;
        centroid_[i] = (pos_[idx_[i * 3]] + pos_[idx_[i * 3 + 1]] + pos_[idx_[i * 3 + 2]]) / 3.0f;
    }
    nodes_.clear();
    nodes_.reserve(triCount * 2 / LEAF_SIZE + 1);
    nodes_.push_back({});
    nodes_[0].first = 0;
    nodes_[0].count = (uint32_t)triCount;
    updateBounds(0);
    subdivide(0);
    centroid_.clear();
    centroid_.shrink_to_fit();
}

void BVH::updateBounds(uint32_t nodeIdx) {
    Node& n = nodes_[nodeIdx];
    n.bmin = glm::vec3(FLT_MAX);
    n.bmax = glm::vec3(-FLT_MAX);
    for (uint32_t i = 0; i < n.count; ++i) {
        uint32_t t = triOrder_[n.first + i];
        for (int k = 0; k < 3; ++k) {
            n.bmin = glm::min(n.bmin, pos_[idx_[t * 3 + k]]);
            n.bmax = glm::max(n.bmax, pos_[idx_[t * 3 + k]]);
        }
    }
}

void BVH::subdivide(uint32_t nodeIdx) {
    // 재귀 대신 스택: 깊은 트리에서도 스택 오버플로가 나지 않도록
    std::vector<uint32_t> stack{nodeIdx};
    while (!stack.empty()) {
        uint32_t ni = stack.back();
        stack.pop_back();
        if (nodes_[ni].count <= LEAF_SIZE) continue;

        // 가장 긴 축을 기준으로 삼각형 중심의 중앙값에서 반으로 나눔
        glm::vec3 ext = nodes_[ni].bmax - nodes_[ni].bmin;
        int axis = ext.y > ext.x ? 1 : 0;
        if (ext.z > ext[axis]) axis = 2;
        uint32_t first = nodes_[ni].first, count = nodes_[ni].count, mid = count / 2;
        std::nth_element(triOrder_.begin() + first, triOrder_.begin() + first + mid, triOrder_.begin() + first + count,
                         [&](uint32_t a, uint32_t b) { return centroid_[a][axis] < centroid_[b][axis]; });

        uint32_t left = (uint32_t)nodes_.size();
        nodes_.push_back({});
        nodes_.push_back({});
        nodes_[left].first = first;
        nodes_[left].count = mid;
        nodes_[left + 1].first = first + mid;
        nodes_[left + 1].count = count - mid;
        nodes_[ni].first = left;
        nodes_[ni].count = 0;
        updateBounds(left);
        updateBounds(left + 1);
        stack.push_back(left);
        stack.push_back(left + 1);
    }
}

bool BVH::intersect(const Ray& ray, RayHit& hit, float tMax) const {
    if (nodes_.empty()) return false;
    glm::vec3 invDir = 1.0f / ray.dir;
    bool found = false;
    float best = tMax;
    uint32_t stack[64];
    int sp = 0;
    stack[sp++] = 0;
    while (sp > 0) {
        const Node& n = nodes_[stack[--sp]];
        if (rayBox(ray, invDir, n.bmin, n.bmax, best) == FLT_MAX) continue;
        if (n.count > 0) {  // 잎: 삼각형 직접 검사
            for (uint32_t i = 0; i < n.count; ++i) {
                uint32_t t = triOrder_[n.first + i];
                float d, u, v;
                if (rayTriangle(ray, pos_[idx_[t * 3]], pos_[idx_[t * 3 + 1]], pos_[idx_[t * 3 + 2]], d, u, v) && d < best) {
                    best = d;
                    hit = {d, t, u, v};
                    found = true;
                }
            }
        } else {  // 가까운 자식을 나중에 넣어 먼저 꺼내도록 (더 빨리 best가 줄어듦)
            uint32_t l = n.first, r = n.first + 1;
            float dl = rayBox(ray, invDir, nodes_[l].bmin, nodes_[l].bmax, best);
            float dr = rayBox(ray, invDir, nodes_[r].bmin, nodes_[r].bmax, best);
            if (dl > dr) std::swap(l, r), std::swap(dl, dr);
            if (dr != FLT_MAX && sp < 63) stack[sp++] = r;
            if (dl != FLT_MAX && sp < 63) stack[sp++] = l;
        }
    }
    return found;
}

glm::vec3 BVH::interpolatedNormal(const RayHit& hit) const {
    uint32_t t = hit.triangle;
    glm::vec3 n = nrm_[idx_[t * 3]] * (1.0f - hit.u - hit.v) + nrm_[idx_[t * 3 + 1]] * hit.u + nrm_[idx_[t * 3 + 2]] * hit.v;
    return glm::normalize(n);
}

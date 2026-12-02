#include "Decimate.h"
#include <algorithm>
#include <array>
#include <cmath>
#include <cstring>
#include <queue>
#include <unordered_map>

namespace {

// 대칭 4x4 행렬을 위쪽 삼각형 10개 값으로 저장
// [a2 ab ac ad]
// [   b2 bc bd]
// [      c2 cd]
// [         d2]
struct Quadric {
    double m[10] = {0};

    static Quadric fromPlane(double a, double b, double c, double d, double w) {
        Quadric q;
        q.m[0] = a * a * w; q.m[1] = a * b * w; q.m[2] = a * c * w; q.m[3] = a * d * w;
        q.m[4] = b * b * w; q.m[5] = b * c * w; q.m[6] = b * d * w;
        q.m[7] = c * c * w; q.m[8] = c * d * w;
        q.m[9] = d * d * w;
        return q;
    }
    Quadric& operator+=(const Quadric& o) {
        for (int i = 0; i < 10; ++i) m[i] += o.m[i];
        return *this;
    }
    // v^T Q v : 점 v에서 이 quadric에 모인 평면들까지 거리 제곱의 합
    double error(const glm::dvec3& v) const {
        double x = v.x, y = v.y, z = v.z;
        return m[0] * x * x + 2 * m[1] * x * y + 2 * m[2] * x * z + 2 * m[3] * x
             + m[4] * y * y + 2 * m[5] * y * z + 2 * m[6] * y
             + m[7] * z * z + 2 * m[8] * z + m[9];
    }
    // 오차가 최소인 점: 3x3 선형 시스템을 크래머 공식으로 풂. 행렬이 특이하면 false.
    bool optimal(glm::dvec3& out) const {
        double a = m[0], b = m[1], c = m[2], e = m[4], f = m[5], h = m[7];
        double det = a * (e * h - f * f) - b * (b * h - f * c) + c * (b * f - e * c);
        if (std::abs(det) < 1e-12) return false;
        double r0 = -m[3], r1 = -m[6], r2 = -m[8];
        out.x = (r0 * (e * h - f * f) - b * (r1 * h - f * r2) + c * (r1 * f - e * r2)) / det;
        out.y = (a * (r1 * h - f * r2) - r0 * (b * h - f * c) + c * (b * r2 - r1 * c)) / det;
        out.z = (a * (e * r2 - r1 * f) - b * (b * r2 - r1 * c) + r0 * (b * f - e * c)) / det;
        return true;
    }
};

struct Candidate {
    double cost;
    uint32_t a, b;          // 접을 모서리 (b를 a로 합침)
    uint32_t verA, verB;    // 후보를 만들 때의 정점 버전. 그 뒤 정점이 바뀌었으면 이 후보는 무효
    glm::dvec3 target;      // 합친 정점이 놓일 위치
    bool operator>(const Candidate& o) const { return cost > o.cost; }
};

struct Simplifier {
    std::vector<glm::dvec3> pos;
    std::vector<std::array<uint32_t, 3>> tris;
    std::vector<char> triDead, vertDead;
    std::vector<std::vector<uint32_t>> vertTris;  // 정점 → 그 정점을 쓰는 삼각형들
    std::vector<Quadric> quadric;
    std::vector<uint32_t> version;
    std::priority_queue<Candidate, std::vector<Candidate>, std::greater<Candidate>> heap;
    size_t liveTris = 0;

    glm::dvec3 faceNormal(const std::array<uint32_t, 3>& t, double* area = nullptr) const {
        glm::dvec3 n = glm::cross(pos[t[1]] - pos[t[0]], pos[t[2]] - pos[t[0]]);
        double len = glm::length(n);
        if (area) *area = len * 0.5;
        return len > 0 ? n / len : glm::dvec3(0);
    }

    void build(const MeshData& in) {
        pos.reserve(in.vertices.size());
        for (const Vertex& v : in.vertices) pos.emplace_back(v.position);
        for (size_t i = 0; i + 2 < in.indices.size(); i += 3)
            tris.push_back({in.indices[i], in.indices[i + 1], in.indices[i + 2]});

        triDead.assign(tris.size(), 0);
        vertDead.assign(pos.size(), 0);
        vertTris.assign(pos.size(), {});
        quadric.assign(pos.size(), {});
        version.assign(pos.size(), 0);
        liveTris = tris.size();

        // 1) 면마다 평면 quadric을 만들어 세 꼭짓점에 더함 (면적 가중치)
        for (uint32_t t = 0; t < tris.size(); ++t) {
            double area;
            glm::dvec3 n = faceNormal(tris[t], &area);
            double d = -glm::dot(n, pos[tris[t][0]]);
            Quadric q = Quadric::fromPlane(n.x, n.y, n.z, d, area);
            for (uint32_t v : tris[t]) {
                quadric[v] += q;
                vertTris[v].push_back(t);
            }
        }

        // 2) 모서리 목록. 한 삼각형에만 속한 모서리는 경계(스캔의 구멍 가장자리)
        std::unordered_map<uint64_t, std::pair<uint32_t, int>> edges;  // key → (삼각형, 개수)
        edges.reserve(tris.size() * 2);
        auto key = [](uint32_t a, uint32_t b) { return a < b ? ((uint64_t)a << 32) | b : ((uint64_t)b << 32) | a; };
        for (uint32_t t = 0; t < tris.size(); ++t)
            for (int k = 0; k < 3; ++k) {
                auto& e = edges[key(tris[t][k], tris[t][(k + 1) % 3])];
                e.first = t;
                e.second++;
            }

        // 경계 모서리에는 모서리를 지나고 면에 수직인 평면을 큰 가중치로 더해 경계 모양이 무너지지 않게 함
        for (auto& [k, e] : edges) {
            if (e.second != 1) continue;
            uint32_t a = (uint32_t)(k >> 32), b = (uint32_t)(k & 0xffffffffu);
            glm::dvec3 dir = pos[b] - pos[a];
            glm::dvec3 n = glm::cross(dir, faceNormal(tris[e.first]));
            double len = glm::length(n);
            if (len <= 0) continue;
            n /= len;
            Quadric q = Quadric::fromPlane(n.x, n.y, n.z, -glm::dot(n, pos[a]), 1000.0 * glm::dot(dir, dir));
            quadric[a] += q;
            quadric[b] += q;
        }

        for (auto& [k, e] : edges) push((uint32_t)(k >> 32), (uint32_t)(k & 0xffffffffu));
    }

    void push(uint32_t a, uint32_t b) {
        Quadric q = quadric[a];
        q += quadric[b];
        glm::dvec3 p;
        double cost;
        if (q.optimal(p)) {
            cost = q.error(p);
        } else {  // 최적점을 못 구하면 양 끝점과 중점 중 가장 좋은 곳
            glm::dvec3 cands[3] = {pos[a], pos[b], (pos[a] + pos[b]) * 0.5};
            p = cands[0];
            cost = q.error(p);
            for (int i = 1; i < 3; ++i) {
                double c = q.error(cands[i]);
                if (c < cost) { cost = c; p = cands[i]; }
            }
        }
        heap.push({std::max(cost, 0.0), a, b, version[a], version[b], p});
    }

    void collectNeighbors(uint32_t v, std::vector<uint32_t>& out) const {
        out.clear();
        for (uint32_t t : vertTris[v]) {
            if (triDead[t]) continue;
            for (uint32_t u : tris[t])
                if (u != v) out.push_back(u);
        }
        std::sort(out.begin(), out.end());
        out.erase(std::unique(out.begin(), out.end()), out.end());
    }

    // 접어도 되는지 검사: (1) 메시가 꼬이지 않는지(link condition) (2) 면이 뒤집히지 않는지
    bool canCollapse(uint32_t a, uint32_t b, const glm::dvec3& p, std::vector<uint32_t>& na, std::vector<uint32_t>& nb) const {
        collectNeighbors(a, na);
        collectNeighbors(b, nb);
        if (!std::binary_search(na.begin(), na.end(), b)) return false;  // 더 이상 이웃이 아님
        size_t common = 0;
        for (uint32_t u : na)
            if (std::binary_search(nb.begin(), nb.end(), u)) ++common;
        if (common > 2) return false;

        for (uint32_t v : {a, b}) {
            for (uint32_t t : vertTris[v]) {
                if (triDead[t]) continue;
                const auto& tri = tris[t];
                if ((tri[0] == a || tri[1] == a || tri[2] == a) && (tri[0] == b || tri[1] == b || tri[2] == b))
                    continue;  // 이 모서리를 공유하는 면은 어차피 사라짐
                glm::dvec3 oldN = faceNormal(tri);
                std::array<glm::dvec3, 3> q = {pos[tri[0]], pos[tri[1]], pos[tri[2]]};
                for (int k = 0; k < 3; ++k)
                    if (tri[k] == v) q[k] = p;
                glm::dvec3 n = glm::cross(q[1] - q[0], q[2] - q[0]);
                double len = glm::length(n);
                if (len < 1e-14) return false;
                if (glm::dot(oldN, n / len) < 0.2) return false;
            }
        }
        return true;
    }

    void collapse(uint32_t a, uint32_t b, const glm::dvec3& p) {
        pos[a] = p;
        quadric[a] += quadric[b];
        for (uint32_t t : vertTris[b]) {
            if (triDead[t]) continue;
            auto& tri = tris[t];
            if (tri[0] == a || tri[1] == a || tri[2] == a) {
                triDead[t] = 1;
                --liveTris;
            } else {
                for (uint32_t& v : tri)
                    if (v == b) v = a;
                vertTris[a].push_back(t);
            }
        }
        vertDead[b] = 1;
        vertTris[b].clear();
        auto& list = vertTris[a];
        list.erase(std::remove_if(list.begin(), list.end(), [&](uint32_t t) { return triDead[t] != 0; }), list.end());
        ++version[a];
        ++version[b];
    }

    void run(size_t target) {
        std::vector<uint32_t> na, nb;
        while (liveTris > target && !heap.empty()) {
            Candidate c = heap.top();
            heap.pop();
            if (vertDead[c.a] || vertDead[c.b]) continue;
            if (version[c.a] != c.verA || version[c.b] != c.verB) continue;  // 오래된 후보
            if (!canCollapse(c.a, c.b, c.target, na, nb)) continue;
            collapse(c.a, c.b, c.target);
            collectNeighbors(c.a, na);
            for (uint32_t u : na) push(c.a, u);  // 바뀐 정점 주변 모서리의 비용을 다시 계산
        }
    }

    MeshData result() const {
        MeshData out;
        std::vector<uint32_t> remap(pos.size(), UINT32_MAX);
        for (size_t t = 0; t < tris.size(); ++t) {
            if (triDead[t]) continue;
            for (uint32_t v : tris[t]) {
                if (remap[v] == UINT32_MAX) {
                    remap[v] = (uint32_t)out.vertices.size();
                    out.vertices.push_back({glm::vec3(pos[v]), glm::vec3(0), glm::vec2(0)});
                }
                out.indices.push_back(remap[v]);
            }
        }
        out.computeNormals();
        return out;
    }
};

}  // namespace

MeshData weldVertices(const MeshData& in) {
    struct PosHash {
        size_t operator()(const glm::vec3& p) const {
            uint32_t h[3];
            std::memcpy(h, &p, sizeof(h));
            return (size_t)h[0] * 73856093u ^ (size_t)h[1] * 19349663u ^ (size_t)h[2] * 83492791u;
        }
    };
    MeshData out;
    std::unordered_map<glm::vec3, uint32_t, PosHash> lookup;
    lookup.reserve(in.vertices.size());
    std::vector<uint32_t> remap(in.vertices.size());
    for (size_t i = 0; i < in.vertices.size(); ++i) {
        auto [it, inserted] = lookup.emplace(in.vertices[i].position, (uint32_t)out.vertices.size());
        if (inserted) out.vertices.push_back({in.vertices[i].position, glm::vec3(0), glm::vec2(0)});
        remap[i] = it->second;
    }
    for (size_t i = 0; i + 2 < in.indices.size(); i += 3) {
        uint32_t a = remap[in.indices[i]], b = remap[in.indices[i + 1]], c = remap[in.indices[i + 2]];
        if (a == b || b == c || a == c) continue;  // 합치면서 퇴화된 삼각형 제거
        out.indices.insert(out.indices.end(), {a, b, c});
    }
    out.computeNormals();
    return out;
}

MeshData decimateQEM(const MeshData& in, size_t targetTriangles) {
    Simplifier s;
    s.build(in);
    s.run(targetTriangles);
    return s.result();
}

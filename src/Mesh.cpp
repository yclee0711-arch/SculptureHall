#include "Mesh.h"
#include <glm/gtc/constants.hpp>
#include <algorithm>
#include <cfloat>
#include <cmath>
#include <utility>

void MeshData::computeNormals() {
    for (Vertex& v : vertices) v.normal = glm::vec3(0.0f);
    for (size_t i = 0; i + 2 < indices.size(); i += 3) {
        Vertex& a = vertices[indices[i]];
        Vertex& b = vertices[indices[i + 1]];
        Vertex& c = vertices[indices[i + 2]];
        // 외적의 크기가 면적에 비례하므로 큰 면이 더 큰 가중치를 가짐
        glm::vec3 n = glm::cross(b.position - a.position, c.position - a.position);
        a.normal += n;
        b.normal += n;
        c.normal += n;
    }
    for (Vertex& v : vertices) {
        float len = glm::length(v.normal);
        v.normal = len > 0.0f ? v.normal / len : glm::vec3(0, 1, 0);
    }
}

void MeshData::bounds(glm::vec3& mn, glm::vec3& mx) const {
    mn = glm::vec3(FLT_MAX);
    mx = glm::vec3(-FLT_MAX);
    for (const Vertex& v : vertices) {
        mn = glm::min(mn, v.position);
        mx = glm::max(mx, v.position);
    }
}

Mesh::~Mesh() { release(); }

Mesh::Mesh(Mesh&& o) noexcept { *this = std::move(o); }

Mesh& Mesh::operator=(Mesh&& o) noexcept {
    if (this != &o) {
        release();
        vao_ = std::exchange(o.vao_, 0);
        vbo_ = std::exchange(o.vbo_, 0);
        ebo_ = std::exchange(o.ebo_, 0);
        indexCount_ = std::exchange(o.indexCount_, 0);
    }
    return *this;
}

void Mesh::release() {
    if (ebo_) glDeleteBuffers(1, &ebo_);
    if (vbo_) glDeleteBuffers(1, &vbo_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    vao_ = vbo_ = ebo_ = 0;
    indexCount_ = 0;
}

void Mesh::upload(const MeshData& data) {
    release();
    glGenVertexArrays(1, &vao_);
    glGenBuffers(1, &vbo_);
    glGenBuffers(1, &ebo_);

    glBindVertexArray(vao_);
    glBindBuffer(GL_ARRAY_BUFFER, vbo_);
    glBufferData(GL_ARRAY_BUFFER, data.vertices.size() * sizeof(Vertex), data.vertices.data(), GL_STATIC_DRAW);
    glBindBuffer(GL_ELEMENT_ARRAY_BUFFER, ebo_);
    glBufferData(GL_ELEMENT_ARRAY_BUFFER, data.indices.size() * sizeof(uint32_t), data.indices.data(), GL_STATIC_DRAW);

    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, position));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, normal));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 2, GL_FLOAT, GL_FALSE, sizeof(Vertex), (void*)offsetof(Vertex, uv));
    glBindVertexArray(0);

    indexCount_ = (GLsizei)data.indices.size();
}

void Mesh::draw() const {
    if (!vao_) return;
    glBindVertexArray(vao_);
    // 스캔 모델은 정점이 65535개를 넘으므로 32비트 인덱스 사용
    glDrawElements(GL_TRIANGLES, indexCount_, GL_UNSIGNED_INT, nullptr);
    glBindVertexArray(0);
}

namespace Primitives {

MeshData quad(const glm::vec3& origin, const glm::vec3& u, const glm::vec3& v) {
    MeshData m;
    glm::vec3 n = glm::normalize(glm::cross(u, v));
    float lu = glm::length(u), lv = glm::length(v);
    m.vertices = {
        {origin, n, {0, 0}},
        {origin + u, n, {lu, 0}},
        {origin + u + v, n, {lu, lv}},
        {origin + v, n, {0, lv}},
    };
    m.indices = {0, 1, 2, 0, 2, 3};
    return m;
}

void append(MeshData& dst, const MeshData& src) {
    uint32_t base = (uint32_t)dst.vertices.size();
    dst.vertices.insert(dst.vertices.end(), src.vertices.begin(), src.vertices.end());
    for (uint32_t i : src.indices) dst.indices.push_back(base + i);
}

MeshData box(const glm::vec3& size) {
    float x = size.x * 0.5f, y = size.y, z = size.z * 0.5f;
    MeshData m;
    append(m, quad({-x, y, z}, {2 * x, 0, 0}, {0, 0, -2 * z}));   // top
    append(m, quad({-x, 0, -z}, {2 * x, 0, 0}, {0, 0, 2 * z}));   // bottom
    append(m, quad({-x, 0, z}, {2 * x, 0, 0}, {0, y, 0}));        // front (+z)
    append(m, quad({x, 0, -z}, {-2 * x, 0, 0}, {0, y, 0}));       // back (-z)
    append(m, quad({x, 0, z}, {0, 0, -2 * z}, {0, y, 0}));        // right (+x)
    append(m, quad({-x, 0, -z}, {0, 0, 2 * z}, {0, y, 0}));       // left (-x)
    return m;
}

MeshData sphere(float radius, int slices, int stacks) {
    MeshData m;
    for (int i = 0; i <= stacks; ++i) {
        float phi = glm::pi<float>() * i / stacks;
        for (int j = 0; j <= slices; ++j) {
            float theta = glm::two_pi<float>() * j / slices;
            glm::vec3 n(std::sin(phi) * std::cos(theta), std::cos(phi), std::sin(phi) * std::sin(theta));
            m.vertices.push_back({n * radius, n, {(float)j / slices, (float)i / stacks}});
        }
    }
    for (int i = 0; i < stacks; ++i) {
        for (int j = 0; j < slices; ++j) {
            uint32_t a = i * (slices + 1) + j, b = a + slices + 1;
            m.indices.insert(m.indices.end(), {a, a + 1, b, a + 1, b + 1, b});
        }
    }
    return m;
}

MeshData disk(float radius, float y, bool up, int slices) {
    MeshData m;
    glm::vec3 n(0, up ? 1.0f : -1.0f, 0);
    m.vertices.push_back({glm::vec3(0, y, 0), n, {0.0f, 0.0f}});
    for (int j = 0; j <= slices; ++j) {
        float theta = glm::two_pi<float>() * j / slices;
        glm::vec3 p(std::cos(theta) * radius, y, -std::sin(theta) * radius);
        m.vertices.push_back({p, n, {p.x, p.z}});
    }
    for (uint32_t j = 1; j <= (uint32_t)slices; ++j) {
        if (up) m.indices.insert(m.indices.end(), {0u, j, j + 1});
        else m.indices.insert(m.indices.end(), {0u, j + 1, j});
    }
    return m;
}

MeshData tube(const std::vector<glm::vec3>& path, float radius, int sides) {
    MeshData m;
    for (size_t i = 0; i < path.size(); ++i) {
        glm::vec3 t = glm::normalize(path[std::min(i + 1, path.size() - 1)] - path[i > 0 ? i - 1 : 0]);
        glm::vec3 a = glm::normalize(glm::cross(t, std::abs(t.y) > 0.9f ? glm::vec3(1, 0, 0) : glm::vec3(0, 1, 0)));
        glm::vec3 b = glm::cross(t, a);
        for (int j = 0; j <= sides; ++j) {
            float theta = glm::two_pi<float>() * j / sides;
            glm::vec3 n = a * std::cos(theta) + b * std::sin(theta);
            m.vertices.push_back({path[i] + n * radius, n, {(float)j / sides, (float)i}});
        }
    }
    for (uint32_t i = 0; i + 1 < (uint32_t)path.size(); ++i) {
        for (uint32_t j = 0; j < (uint32_t)sides; ++j) {
            uint32_t p = i * (sides + 1) + j, q = p + sides + 1;
            m.indices.insert(m.indices.end(), {p, p + 1, q + 1, p, q + 1, q});
        }
    }
    return m;
}

MeshData cylinder(float radius, float height, int slices, bool caps) {
    MeshData m;
    if (caps) {
        append(m, disk(radius, 0.0f, false, slices));
        append(m, disk(radius, height, true, slices));
    }
    MeshData side;
    float circumference = glm::two_pi<float>() * radius;
    for (int j = 0; j <= slices; ++j) {
        float theta = glm::two_pi<float>() * j / slices;
        glm::vec3 n(std::cos(theta), 0.0f, -std::sin(theta));
        float u = circumference * j / slices;  // UV는 미터 단위 (quad와 같은 규칙)
        side.vertices.push_back({n * radius, n, {u, 0.0f}});
        side.vertices.push_back({n * radius + glm::vec3(0, height, 0), n, {u, height}});
    }
    for (int j = 0; j < slices; ++j) {
        uint32_t a = j * 2, b = a + 2;
        side.indices.insert(side.indices.end(), {a, b, b + 1, a, b + 1, a + 1});
    }
    append(m, side);
    return m;
}

}  // namespace Primitives

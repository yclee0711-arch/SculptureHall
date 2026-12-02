#pragma once
#include <glad/gl.h>
#include <glm/glm.hpp>
#include <cstdint>
#include <vector>

struct Vertex {
    glm::vec3 position;
    glm::vec3 normal;
    glm::vec2 uv;
};

// CPU 쪽 메시 데이터 (로더/프리미티브 생성기가 채움)
struct MeshData {
    std::vector<Vertex> vertices;
    std::vector<uint32_t> indices;

    void computeNormals();             // 면 normal 평균으로 정점 normal 계산
    void bounds(glm::vec3& mn, glm::vec3& mx) const;
};

// GPU 쪽 메시 (VAO/VBO/EBO)
class Mesh {
public:
    Mesh() = default;
    explicit Mesh(const MeshData& data) { upload(data); }
    ~Mesh();
    Mesh(const Mesh&) = delete;
    Mesh& operator=(const Mesh&) = delete;
    Mesh(Mesh&& o) noexcept;
    Mesh& operator=(Mesh&& o) noexcept;

    void upload(const MeshData& data);
    void draw() const;
    size_t triangleCount() const { return indexCount_ / 3; }

private:
    void release();
    GLuint vao_ = 0, vbo_ = 0, ebo_ = 0;
    GLsizei indexCount_ = 0;
};

namespace Primitives {
// 사각형 한 장. origin에서 u, v 방향으로 펼쳐지고 normal = normalize(cross(u, v)).
// UV는 미터 단위라서 텍스처 반복은 재질의 uvScale로 조절.
MeshData quad(const glm::vec3& origin, const glm::vec3& u, const glm::vec3& v);
MeshData box(const glm::vec3& size);  // 바닥 중앙이 원점
MeshData sphere(float radius, int slices = 48, int stacks = 32);
MeshData cylinder(float radius, float height, int slices = 40, bool caps = false);  // 바닥 중앙이 원점
MeshData disk(float radius, float y, bool up, int slices = 40);                     // 수평 원판
MeshData tube(const std::vector<glm::vec3>& path, float radius, int sides = 10);    // 경로를 따라가는 관 (로프)
void append(MeshData& dst, const MeshData& src);
}

#include "ObjLoader.h"
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <iostream>
#include <unordered_map>

namespace {

struct Key {
    int v, vt, vn;
    bool operator==(const Key& o) const { return v == o.v && vt == o.vt && vn == o.vn; }
};

struct KeyHash {
    size_t operator()(const Key& k) const {
        return ((size_t)k.v * 73856093u) ^ ((size_t)(k.vt + 1) * 19349663u) ^ ((size_t)(k.vn + 1) * 83492791u);
    }
};

// OBJ 인덱스는 1부터 시작하고 음수면 끝에서부터 셈. 0-based로 변환, 없으면 -1.
int fixIndex(long idx, size_t count) {
    if (idx > 0) return (int)idx - 1;
    if (idx < 0) return (int)count + (int)idx;
    return -1;
}

// "12/5/7", "12//7", "12/5", "12" 형태의 꼭짓점 하나를 파싱
const char* parseCorner(const char* p, long& v, long& vt, long& vn) {
    char* end;
    v = std::strtol(p, &end, 10);
    vt = vn = 0;
    p = end;
    if (*p == '/') {
        ++p;
        if (*p != '/') {
            vt = std::strtol(p, &end, 10);
            p = end;
        }
        if (*p == '/') {
            ++p;
            vn = std::strtol(p, &end, 10);
            p = end;
        }
    }
    return p;
}

}  // namespace

bool loadObj(const std::string& path, MeshData& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;

    std::vector<glm::vec3> positions, normals;
    std::vector<glm::vec2> uvs;
    std::unordered_map<Key, uint32_t, KeyHash> lookup;
    out.vertices.clear();
    out.indices.clear();

    std::vector<uint32_t> face;
    char line[1024];
    while (std::fgets(line, sizeof(line), f)) {
        const char* p = line;
        while (*p == ' ' || *p == '\t') ++p;

        if (p[0] == 'v' && p[1] == ' ') {
            glm::vec3 v;
            std::sscanf(p + 2, "%f %f %f", &v.x, &v.y, &v.z);
            positions.push_back(v);
        } else if (p[0] == 'v' && p[1] == 't') {
            glm::vec2 t(0.0f);
            std::sscanf(p + 3, "%f %f", &t.x, &t.y);
            uvs.push_back(t);
        } else if (p[0] == 'v' && p[1] == 'n') {
            glm::vec3 n;
            std::sscanf(p + 3, "%f %f %f", &n.x, &n.y, &n.z);
            normals.push_back(n);
        } else if (p[0] == 'f' && p[1] == ' ') {
            face.clear();
            p += 2;
            while (*p) {
                while (*p == ' ' || *p == '\t') ++p;
                if (*p == '\0' || *p == '\n' || *p == '\r') break;
                long v, vt, vn;
                p = parseCorner(p, v, vt, vn);
                Key k{fixIndex(v, positions.size()), fixIndex(vt, uvs.size()), fixIndex(vn, normals.size())};
                if (k.v < 0 || k.v >= (int)positions.size()) continue;

                auto it = lookup.find(k);
                if (it == lookup.end()) {
                    Vertex vert;
                    vert.position = positions[k.v];
                    vert.uv = (k.vt >= 0 && k.vt < (int)uvs.size()) ? uvs[k.vt] : glm::vec2(0.0f);
                    vert.normal = (k.vn >= 0 && k.vn < (int)normals.size()) ? normals[k.vn] : glm::vec3(0.0f);
                    uint32_t id = (uint32_t)out.vertices.size();
                    out.vertices.push_back(vert);
                    it = lookup.emplace(k, id).first;
                }
                face.push_back(it->second);
            }
            // 다각형을 fan 방식으로 삼각형 분할
            for (size_t i = 1; i + 1 < face.size(); ++i) {
                out.indices.insert(out.indices.end(), {face[0], face[i], face[i + 1]});
            }
        }
    }
    std::fclose(f);

    if (out.indices.empty()) {
        std::cerr << "[OBJ] no faces in " << path << "\n";
        return false;
    }
    if (normals.empty()) out.computeNormals();
    return true;
}

void normalizeToHeight(MeshData& mesh, float targetHeight) {
    glm::vec3 mn, mx;
    mesh.bounds(mn, mx);
    float h = mx.y - mn.y;
    if (h <= 0.0f) return;
    float s = targetHeight / h;
    glm::vec3 offset((mn.x + mx.x) * 0.5f, mn.y, (mn.z + mx.z) * 0.5f);
    for (Vertex& v : mesh.vertices) v.position = (v.position - offset) * s;
}

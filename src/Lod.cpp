#include "Lod.h"
#include "Decimate.h"
#include <chrono>
#include <cstdio>
#include <iostream>

namespace {

constexpr uint32_t CACHE_MAGIC = 0x444F4C53;  // "SLOD"
constexpr uint32_t CACHE_VERSION = 1;

bool readCache(const std::string& path, uint64_t stamp, LodLevels& out) {
    FILE* f = std::fopen(path.c_str(), "rb");
    if (!f) return false;
    uint32_t magic = 0, version = 0;
    uint64_t fileStamp = 0;
    bool ok = std::fread(&magic, 4, 1, f) == 1 && std::fread(&version, 4, 1, f) == 1 && std::fread(&fileStamp, 8, 1, f) == 1 &&
              magic == CACHE_MAGIC && version == CACHE_VERSION && fileStamp == stamp;
    for (int l = 1; ok && l < LOD_COUNT; ++l) {
        uint32_t nv = 0, ni = 0;
        ok = std::fread(&nv, 4, 1, f) == 1 && std::fread(&ni, 4, 1, f) == 1;
        if (!ok) break;
        out.level[l].vertices.resize(nv);
        out.level[l].indices.resize(ni);
        ok = std::fread(out.level[l].vertices.data(), sizeof(Vertex), nv, f) == nv &&
             std::fread(out.level[l].indices.data(), sizeof(uint32_t), ni, f) == ni;
    }
    std::fclose(f);
    return ok;
}

void writeCache(const std::string& path, uint64_t stamp, const LodLevels& lods) {
    FILE* f = std::fopen(path.c_str(), "wb");
    if (!f) return;
    std::fwrite(&CACHE_MAGIC, 4, 1, f);
    std::fwrite(&CACHE_VERSION, 4, 1, f);
    std::fwrite(&stamp, 8, 1, f);
    for (int l = 1; l < LOD_COUNT; ++l) {
        uint32_t nv = (uint32_t)lods.level[l].vertices.size(), ni = (uint32_t)lods.level[l].indices.size();
        std::fwrite(&nv, 4, 1, f);
        std::fwrite(&ni, 4, 1, f);
        std::fwrite(lods.level[l].vertices.data(), sizeof(Vertex), nv, f);
        std::fwrite(lods.level[l].indices.data(), sizeof(uint32_t), ni, f);
    }
    std::fclose(f);
}

}  // namespace

void transferNormals(MeshData& low, const BVH& high, float searchDist) {
    for (Vertex& v : low.vertices) {
        // 앞뒤 두 방향으로 쏴서 더 가까운 원본 표면을 고름
        RayHit fwd, back;
        bool hf = high.intersect({v.position, v.normal}, fwd, searchDist);
        bool hb = high.intersect({v.position, -v.normal}, back, searchDist);
        if (!hf && !hb) continue;  // 근처에 원본 표면이 없으면 기존 normal 유지
        const RayHit& h = (hf && (!hb || fwd.t <= back.t)) ? fwd : back;
        glm::vec3 n = high.interpolatedNormal(h);
        if (glm::dot(n, v.normal) > 0.0f) v.normal = n;  // 반대쪽 면을 잘못 잡은 경우는 버림
    }
}

LodLevels buildLods(MeshData original, const BVH& highBvh, const std::string& cacheFile, uint64_t sourceStamp) {
    LodLevels lods;
    auto t0 = std::chrono::steady_clock::now();
    size_t baseTris = original.indices.size() / 3;
    lods.level[0] = std::move(original);

    if (!cacheFile.empty() && readCache(cacheFile, sourceStamp, lods)) {
        lods.fromCache = true;
    } else {
        for (int l = 1; l < LOD_COUNT; ++l) {
            // 바로 위 단계에서 이어서 줄이면 처음부터 줄이는 것보다 빠름
            lods.level[l] = decimateQEM(lods.level[l - 1], (size_t)(baseTris * LOD_RATIO[l]));
            transferNormals(lods.level[l], highBvh, 0.03f);
        }
        if (!cacheFile.empty()) writeCache(cacheFile, sourceStamp, lods);
    }
    lods.buildMs = std::chrono::duration<double, std::milli>(std::chrono::steady_clock::now() - t0).count();
    return lods;
}

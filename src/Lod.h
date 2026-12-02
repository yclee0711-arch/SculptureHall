#pragma once
#include "BVH.h"
#include "Mesh.h"
#include <string>

constexpr int LOD_COUNT = 3;
constexpr float LOD_RATIO[LOD_COUNT] = {1.0f, 0.25f, 0.05f};  // 원본 대비 삼각형 비율

struct LodLevels {
    MeshData level[LOD_COUNT];  // 0: 원본, 1: 25%, 2: 5%
    double buildMs = 0.0;       // QEM + normal 전송에 걸린 시간
    bool fromCache = false;
};

// 저폴리 메시의 각 정점에서 normal 방향으로 광선을 쏴서 원본(고폴리) 표면의 normal을 가져옴.
// 정점 단위의 normal baking: 줄어든 메시도 원본의 굴곡에 가까운 음영을 갖게 됨.
void transferNormals(MeshData& low, const BVH& high, float searchDist);

// original(정점 용접된 원본)으로부터 LOD 1, 2를 QEM으로 만들고 normal을 전송.
// cacheFile이 있고 sourceStamp가 같으면 다시 계산하지 않고 읽어 옴.
LodLevels buildLods(MeshData original, const BVH& highBvh, const std::string& cacheFile, uint64_t sourceStamp);

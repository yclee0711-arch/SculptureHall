#pragma once
#include "Mesh.h"
#include <string>

// 직접 구현한 Wavefront OBJ 로더 (외부 라이브러리 미사용)
// 지원: v, vt, vn, f (v, v/vt, v//vn, v/vt/vn, 음수 인덱스, 다각형은 fan 삼각분할)
// normal이 없는 모델은 면 normal 평균으로 계산.
bool loadObj(const std::string& path, MeshData& out);

// 모델을 받침대 위에 올리기 좋게 정규화: xz 중심과 바닥(y=0)을 원점에 맞추고 높이를 targetHeight로 맞춤
void normalizeToHeight(MeshData& mesh, float targetHeight);

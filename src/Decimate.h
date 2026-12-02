#pragma once
#include "Mesh.h"

// QEM(Quadric Error Metrics) 기반 메시 간략화 (Garland & Heckbert, 1997)
// 각 정점에 "주변 면까지의 거리 제곱 합"을 나타내는 4x4 행렬(quadric)을 두고,
// 합쳤을 때 오차가 가장 작은 모서리부터 하나씩 접어서(edge collapse) 삼각형 수를 줄인다.

// 같은 위치의 정점을 하나로 합친다. (UV 경계에서 갈라진 정점 때문에 간략화 중 틈이 생기지 않도록)
MeshData weldVertices(const MeshData& in);

// 삼각형 수가 targetTriangles 이하가 될 때까지 간략화. 결과의 normal은 다시 계산되어 있음.
MeshData decimateQEM(const MeshData& in, size_t targetTriangles);

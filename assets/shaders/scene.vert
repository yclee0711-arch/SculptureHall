#version 410 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec2 aUV;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProj;
uniform mat3 uNormalMat;

out vec3 vWorldPos;
out vec3 vNormal;
out vec2 vUV;
out vec3 vObjPos;     // 조각상 텍스처를 물체에 고정하기 위한 모델 좌표 (triplanar)
out vec3 vObjNormal;

void main() {
    vec4 world = uModel * vec4(aPos, 1.0);
    vWorldPos = world.xyz;
    vNormal = uNormalMat * aNormal;
    vUV = aUV;
    vObjPos = aPos;
    vObjNormal = aNormal;
    gl_Position = uProj * uView * world;
}

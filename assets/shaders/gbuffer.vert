#version 410 core
// SSAO용 geometry 패스: view 공간 normal과 깊이
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;

uniform mat4 uModel;
uniform mat4 uView;
uniform mat4 uProj;
uniform mat3 uNormalMat;   // view * model의 normal 행렬

out vec3 vViewNormal;
out float vDepth;

void main() {
    vec4 viewPos = uView * uModel * vec4(aPos, 1.0);
    vViewNormal = uNormalMat * aNormal;
    vDepth = -viewPos.z;   // 카메라는 -z를 보므로 부호를 바꿔 양수 거리로
    gl_Position = uProj * viewPos;
}

#version 410 core
// 그림자 맵 패스: 빛의 시점에서 깊이만 기록
layout(location = 0) in vec3 aPos;

uniform mat4 uLightMat;   // 빛의 projection * view
uniform mat4 uModel;

void main() {
    gl_Position = uLightMat * uModel * vec4(aPos, 1.0);
}

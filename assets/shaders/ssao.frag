#version 410 core
// SSAO: 픽셀의 normal 쪽 반구에서 16개 점을 뽑아, 다른 표면보다 뒤에 있는(가려진) 점의 비율을 셈
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uGeom;      // xyz = view normal, w = 깊이
uniform mat4 uProj;
uniform mat4 uInvProj;
uniform vec3 uKernel[16];
uniform float uRadius;        // 검사할 반구의 크기 (m)
uniform float uBias;
uniform float uPower;         // 클수록 진하게

// 화면 좌표와 깊이로부터 view 공간 위치 복원
vec3 viewPosition(vec2 uv, float depth) {
    vec4 r = uInvProj * vec4(uv * 2.0 - 1.0, -1.0, 1.0);
    r.xyz /= r.w;
    return r.xyz * (depth / -r.z);
}

void main() {
    vec4 g = texture(uGeom, vUV);
    if (g.w > 1000.0) {  // 배경
        FragColor = vec4(1.0);
        return;
    }
    vec3 P = viewPosition(vUV, g.w);
    vec3 N = normalize(g.xyz);

    // 픽셀마다 샘플 방향을 무작위로 돌려 줄무늬 대신 노이즈가 되게 함 (blur로 지움)
    float a = fract(sin(dot(gl_FragCoord.xy, vec2(12.9898, 78.233))) * 43758.5453) * 6.2831853;
    vec3 randomVec = vec3(cos(a), sin(a), 0.0);
    vec3 T = normalize(randomVec - N * dot(randomVec, N));
    vec3 B = cross(N, T);
    mat3 TBN = mat3(T, B, N);

    float occlusion = 0.0;
    for (int i = 0; i < 16; ++i) {
        vec3 S = P + TBN * uKernel[i] * uRadius;
        vec4 clip = uProj * vec4(S, 1.0);
        vec2 uv = clip.xy / clip.w * 0.5 + 0.5;
        float sceneDepth = texture(uGeom, uv).w;
        // 샘플 점보다 카메라에 더 가까운 표면이 있으면 가려진 것. 너무 먼 물체는 무시 (range check)
        float range = smoothstep(0.0, 1.0, uRadius / abs(g.w - sceneDepth));
        occlusion += (sceneDepth <= -S.z - uBias ? 1.0 : 0.0) * range;
    }
    float ao = pow(1.0 - occlusion / 16.0, uPower);
    FragColor = vec4(ao, ao, ao, 1.0);
}

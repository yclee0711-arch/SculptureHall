#version 410 core
// HDR → 화면: 노출 조절, 톤 매핑, 감마 보정
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uHdr;
uniform float uExposure;
uniform int uToneMap;   // 0: 없음(1.0에서 잘림), 1: Reinhard, 2: ACES

// ACES filmic 근사 (Krzysztof Narkowicz)
vec3 aces(vec3 x) {
    const float a = 2.51, b = 0.03, c = 2.43, d = 0.59, e = 0.14;
    return clamp((x * (a * x + b)) / (x * (c * x + d) + e), 0.0, 1.0);
}

void main() {
    vec3 hdr = texture(uHdr, vUV).rgb * uExposure;
    vec3 mapped;
    if (uToneMap == 1) mapped = hdr / (hdr + vec3(1.0));
    else if (uToneMap == 2) mapped = aces(hdr);
    else mapped = clamp(hdr, 0.0, 1.0);  // 비교용: 밝은 부분이 하얗게 날아감
    FragColor = vec4(pow(mapped, vec3(1.0 / 2.2)), 1.0);
}

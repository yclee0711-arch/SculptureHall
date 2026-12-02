#version 410 core
// SSAO 노이즈 제거: 주변 4x4를 평균하되, 깊이 차이가 큰 픽셀은 덜 섞어 물체 경계가 번지지 않게 함
in vec2 vUV;
out vec4 FragColor;

uniform sampler2D uAO;
uniform sampler2D uGeom;

void main() {
    vec2 texel = 1.0 / vec2(textureSize(uAO, 0));
    float centerDepth = texture(uGeom, vUV).w;
    float sum = 0.0, weight = 0.0;
    for (int x = -2; x < 2; ++x)
        for (int y = -2; y < 2; ++y) {
            vec2 uv = vUV + (vec2(x, y) + 0.5) * texel;
            float w = 1.0 / (1.0 + abs(texture(uGeom, uv).w - centerDepth) * 10.0);
            sum += texture(uAO, uv).r * w;
            weight += w;
        }
    FragColor = vec4(vec3(sum / weight), 1.0);
}

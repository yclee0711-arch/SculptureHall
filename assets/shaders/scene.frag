#version 410 core
// Blinn-Phong 조명: 방향광 1개 + 스포트라이트 여러 개, 선형 공간에서 계산 후 감마 보정
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
out vec4 FragColor;

struct SpotLight {
    vec3 position;
    vec3 direction;
    vec3 color;
    float intensity;
    float innerCos;   // 이 각도 안은 최대 밝기
    float outerCos;   // 이 각도 밖은 0, 사이는 부드럽게 감소
};

#define MAX_SPOTS 8
uniform int uNumSpots;
uniform SpotLight uSpots[MAX_SPOTS];

uniform vec3 uViewPos;
uniform vec3 uAmbient;
uniform vec3 uDirLightDir;      // 빛이 향하는 방향
uniform vec3 uDirLightColor;    // 색 * 세기

// 재질
uniform vec3 uAlbedo;
uniform int uUseTexture;
uniform sampler2D uTex;
uniform vec2 uUVScale;
uniform float uSpecular;
uniform float uShininess;
uniform float uEmissive;        // 천장 조명 패널처럼 스스로 빛나는 면

uniform int uRenderMode;        // 0: 조명, 1: normal 시각화, 2: albedo만

vec3 blinnPhong(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo) {
    float diff = max(dot(N, L), 0.0);
    vec3 H = normalize(L + V);
    float spec = diff > 0.0 ? pow(max(dot(N, H), 0.0), uShininess) : 0.0;
    // 광택이 높을수록 하이라이트가 좁고 밝아지도록 정규화 계수 적용
    float norm = (uShininess + 8.0) / 25.13;
    return radiance * (albedo * diff + vec3(uSpecular * norm * spec));
}

void main() {
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;  // 스캔 모델의 뒤집힌 면도 밝게 보이도록

    if (uRenderMode == 1) {
        FragColor = vec4(N * 0.5 + 0.5, 1.0);
        return;
    }

    vec3 albedo = uAlbedo;
    if (uUseTexture == 1) albedo *= texture(uTex, vUV * uUVScale).rgb;  // sRGB 텍스처 → 자동으로 선형 값

    vec3 color;
    if (uRenderMode == 2) {
        color = albedo;
    } else {
        vec3 V = normalize(uViewPos - vWorldPos);
        color = uAmbient * albedo;
        color += blinnPhong(N, V, normalize(-uDirLightDir), uDirLightColor, albedo);

        for (int i = 0; i < uNumSpots; ++i) {
            vec3 toLight = uSpots[i].position - vWorldPos;
            float dist = length(toLight);
            vec3 L = toLight / dist;
            float theta = dot(-L, normalize(uSpots[i].direction));
            float cone = clamp((theta - uSpots[i].outerCos) / (uSpots[i].innerCos - uSpots[i].outerCos), 0.0, 1.0);
            cone = cone * cone;
            float atten = 1.0 / (1.0 + 0.09 * dist + 0.032 * dist * dist);
            vec3 radiance = uSpots[i].color * uSpots[i].intensity * cone * atten;
            color += blinnPhong(N, V, L, radiance, albedo);
        }
        color += albedo * uEmissive;
    }

    // 간단한 톤 매핑(Reinhard) 후 감마 보정
    color = color / (color + vec3(1.0));
    color = pow(color, vec3(1.0 / 2.2));
    FragColor = vec4(color, 1.0);
}

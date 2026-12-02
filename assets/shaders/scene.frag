#version 410 core
// 장면 셰이더: PBR(Cook-Torrance) / Blinn-Phong / Toon 조명, 그림자(PCF), triplanar 텍스처와 normal 맵
// 결과는 HDR(선형, 1.0 이상 가능)로 출력하고, 톤 매핑과 감마 보정은 post.frag에서 함
in vec3 vWorldPos;
in vec3 vNormal;
in vec2 vUV;
in vec3 vObjPos;
in vec3 vObjNormal;
out vec4 FragColor;

const float PI = 3.14159265;

// ---------------- 조명 ----------------
struct SpotLight {
    vec3 position;
    vec3 direction;
    vec3 color;
    float intensity;
    float innerCos;    // 이 각도 안은 최대 밝기
    float outerCos;    // 이 각도 밖은 0, 사이는 부드럽게 감소
    int shadowLayer;   // 그림자 맵 배열의 layer (-1이면 그림자 없음)
};
struct PointLight {
    vec3 position;
    vec3 color;
    float intensity;
};

#define MAX_SPOTS 8
#define MAX_POINTS 4
uniform int uNumSpots;
uniform SpotLight uSpots[MAX_SPOTS];
uniform mat4 uSpotShadowMat[MAX_SPOTS];
uniform int uNumPoints;
uniform PointLight uPoints[MAX_POINTS];

uniform vec3 uViewPos;
uniform vec3 uAmbient;
uniform vec3 uDirLightDir;       // 빛이 향하는 방향
uniform vec3 uDirLightColor;     // 색 * 세기
uniform int uDirShadowLayer;
uniform mat4 uDirShadowMat;

uniform sampler2DArrayShadow uShadowMap;
uniform int uShadowsOn;
uniform int uPcfRadius;          // PCF 커널 반경 (1 → 3x3, 2 → 5x5)

uniform sampler2D uAO;           // SSAO 결과 (1 = 트여 있음, 0 = 완전히 가려짐)
uniform int uUseAO;
uniform float uAOStrength;
uniform vec2 uScreenSize;

// ---------------- 재질 ----------------
uniform vec3 uAlbedo;
uniform float uMetallic;
uniform float uRoughness;
uniform float uEmissive;         // 조명 기구처럼 스스로 빛나는 면

uniform int uUseTexture;         // 전시홀 표면: UV 텍스처
uniform sampler2D uTex;
uniform vec2 uUVScale;

uniform int uTriplanar;          // 조각상: UV가 없는 스캔 모델이라 세 축 투영으로 텍스처를 입힘
uniform sampler2D uTriColor;
uniform sampler2D uTriNormal;
uniform int uUseNormalMap;
uniform float uTriScale;
uniform float uNormalStrength;

uniform vec4 uTint;              // rgb로 albedo를 덮어씀 (a = 섞는 비율). 큐레이터 모드의 LOD 색
uniform vec3 uHighlight;         // 선택된 조각상 테두리 빛
uniform vec4 uFlatColor;         // a > 0이면 조명 없이 이 색으로 (와이어프레임 겹쳐 그리기)

uniform int uLightingModel;      // 0: PBR, 1: Blinn-Phong, 2: Toon
uniform int uRenderMode;         // 0: 조명, 1: normal 시각화, 2: albedo만, 3: SSAO만
uniform mat3 uNormalMat;

// ---------------- PBR (Cook-Torrance) ----------------
// D: 미세면이 H 방향을 향하는 비율 (GGX / Trowbridge-Reitz)
float distributionGGX(float NdotH, float a) {
    float a2 = a * a;
    float d = NdotH * NdotH * (a2 - 1.0) + 1.0;
    return a2 / (PI * d * d);
}
// G: 미세면끼리 가려서 빛이 막히는 비율 (Smith + Schlick-GGX)
float geometrySmith(float NdotV, float NdotL, float roughness) {
    float k = (roughness + 1.0) * (roughness + 1.0) / 8.0;
    float gv = NdotV / (NdotV * (1.0 - k) + k);
    float gl = NdotL / (NdotL * (1.0 - k) + k);
    return gv * gl;
}
// F: 보는 각도가 비스듬할수록 반사가 강해짐 (Fresnel-Schlick)
vec3 fresnelSchlick(float cosTheta, vec3 F0) {
    return F0 + (1.0 - F0) * pow(1.0 - cosTheta, 5.0);
}

vec3 shadePBR(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic, float roughness) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    vec3 H = normalize(V + L);
    float NdotV = max(dot(N, V), 1e-4);
    float NdotH = max(dot(N, H), 0.0);
    float HdotV = max(dot(H, V), 0.0);

    float a = max(roughness * roughness, 0.002);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);  // 비금속은 4% 반사, 금속은 자기 색으로 반사
    vec3 F = fresnelSchlick(HdotV, F0);
    vec3 specular = distributionGGX(NdotH, a) * geometrySmith(NdotV, NdotL, roughness) * F / (4.0 * NdotV * NdotL + 1e-4);
    vec3 kd = (1.0 - F) * (1.0 - metallic);       // 반사되지 않은 빛만 확산, 금속은 확산 없음
    return (kd * albedo / PI + specular) * radiance * NdotL;
}

// ---------------- Blinn-Phong (비교용, 같은 재질 값에서 변환) ----------------
vec3 shadeBlinnPhong(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic, float roughness) {
    float NdotL = max(dot(N, L), 0.0);
    if (NdotL <= 0.0) return vec3(0.0);
    vec3 H = normalize(L + V);
    float a = max(roughness * roughness, 0.002);
    float shininess = clamp(2.0 / (a * a) - 2.0, 2.0, 2048.0);
    vec3 specColor = mix(vec3(0.04), albedo, metallic);
    float spec = (shininess + 8.0) / (8.0 * PI) * pow(max(dot(N, H), 0.0), shininess);
    return (albedo * (1.0 - metallic) / PI + specColor * spec) * radiance * NdotL;
}

// ---------------- Toon (만화 느낌: 밝기를 몇 단계로 끊음) ----------------
vec3 shadeToon(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic, float roughness) {
    float NdotL = max(dot(N, L), 0.0);
    float band = NdotL > 0.6 ? 1.0 : NdotL > 0.3 ? 0.6 : NdotL > 0.02 ? 0.25 : 0.0;
    vec3 H = normalize(L + V);
    float spec = step(0.96 - 0.1 * roughness, max(dot(N, H), 0.0)) * (NdotL > 0.0 ? 1.0 : 0.0);
    vec3 specColor = mix(vec3(0.2), albedo, metallic);
    return (albedo / PI * band + specColor * spec * 0.15) * radiance;
}

vec3 shade(vec3 N, vec3 V, vec3 L, vec3 radiance, vec3 albedo, float metallic, float roughness) {
    if (uLightingModel == 1) return shadeBlinnPhong(N, V, L, radiance, albedo, metallic, roughness);
    if (uLightingModel == 2) return shadeToon(N, V, L, radiance, albedo, metallic, roughness);
    return shadePBR(N, V, L, radiance, albedo, metallic, roughness);
}

// ---------------- 그림자 (Shadow mapping + PCF) ----------------
float shadowFactor(int layer, mat4 lightMat, vec3 N, vec3 L) {
    if (uShadowsOn == 0 || layer < 0) return 1.0;
    // normal 방향으로 조금 밀어서 비교: 표면이 자기 자신을 가리는 shadow acne 방지
    float NdotL = clamp(dot(N, L), 0.0, 1.0);
    vec3 p = vWorldPos + N * (0.004 + 0.02 * (1.0 - NdotL));
    vec4 lp = lightMat * vec4(p, 1.0);
    if (lp.w <= 0.0) return 1.0;
    vec3 c = lp.xyz / lp.w * 0.5 + 0.5;  // 빛 시점의 화면 좌표(0~1)와 깊이
    if (c.z >= 1.0) return 1.0;

    // PCF: 주변 깊이값 여러 개와 비교한 결과를 평균 → 그림자 경계가 부드러움
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0).xy);
    float sum = 0.0, count = 0.0;
    for (int x = -uPcfRadius; x <= uPcfRadius; ++x)
        for (int y = -uPcfRadius; y <= uPcfRadius; ++y) {
            sum += texture(uShadowMap, vec4(c.xy + vec2(x, y) * texel * 1.5, float(layer), c.z - 0.0004));
            count += 1.0;
        }
    return sum / count;
}

// ---------------- Triplanar 텍스처 ----------------
vec3 triplanarWeights(vec3 n) {
    vec3 w = pow(abs(n), vec3(4.0));
    return w / (w.x + w.y + w.z);
}

vec3 triplanarColor(vec3 p, vec3 w) {
    return texture(uTriColor, p.zy * uTriScale).rgb * w.x
         + texture(uTriColor, p.xz * uTriScale).rgb * w.y
         + texture(uTriColor, p.xy * uTriScale).rgb * w.z;
}

// 세 방향 normal 맵을 표면 normal과 섞음 (whiteout blend). 결과는 모델 좌표의 normal
vec3 triplanarNormal(vec3 p, vec3 n, vec3 w) {
    vec3 tx = texture(uTriNormal, p.zy * uTriScale).xyz * 2.0 - 1.0;
    vec3 ty = texture(uTriNormal, p.xz * uTriScale).xyz * 2.0 - 1.0;
    vec3 tz = texture(uTriNormal, p.xy * uTriScale).xyz * 2.0 - 1.0;
    tx.xy *= uNormalStrength;
    ty.xy *= uNormalStrength;
    tz.xy *= uNormalStrength;
    tx = vec3(tx.xy + n.zy, abs(tx.z) * n.x);
    ty = vec3(ty.xy + n.xz, abs(ty.z) * n.y);
    tz = vec3(tz.xy + n.xy, abs(tz.z) * n.z);
    return normalize(tx.zyx * w.x + ty.xzy * w.y + tz.xyz * w.z);
}

void main() {
    if (uFlatColor.a > 0.0) {
        FragColor = vec4(uFlatColor.rgb, 1.0);
        return;
    }

    vec3 N = normalize(vNormal);
    vec3 albedo = uAlbedo;

    if (uTriplanar == 1) {
        vec3 objN = normalize(vObjNormal);
        if (!gl_FrontFacing) objN = -objN;
        vec3 w = triplanarWeights(objN);
        albedo *= triplanarColor(vObjPos, w);  // sRGB 텍스처 → 자동으로 선형 값
        if (uUseNormalMap == 1) objN = triplanarNormal(vObjPos, objN, w);
        N = normalize(uNormalMat * objN);
    } else {
        if (!gl_FrontFacing) N = -N;  // 스캔 모델의 뒤집힌 면도 밝게 보이도록
        if (uUseTexture == 1) albedo *= texture(uTex, vUV * uUVScale).rgb;
    }
    albedo = mix(albedo, uTint.rgb, uTint.a);

    if (uRenderMode == 1) {
        FragColor = vec4(pow(N * 0.5 + 0.5, vec3(2.2)), 1.0);  // 톤 매핑 후에 원래 색이 나오도록 선형으로
        return;
    }
    if (uRenderMode == 2) {
        FragColor = vec4(albedo, 1.0);
        return;
    }

    float ao = uUseAO == 1 ? mix(1.0, texture(uAO, gl_FragCoord.xy / uScreenSize).r, uAOStrength) : 1.0;
    if (uRenderMode == 3) {
        FragColor = vec4(vec3(ao * 0.8), 1.0);
        return;
    }

    vec3 V = normalize(uViewPos - vWorldPos);
    float metallic = uMetallic, roughness = clamp(uRoughness, 0.04, 1.0);

    // 간접광 근사: 위쪽은 밝고 아래쪽은 어두운 환경을 가정. 금속은 이 환경을 반사함
    float NdotV = max(dot(N, V), 1e-4);
    vec3 F0 = mix(vec3(0.04), albedo, metallic);
    vec3 Fa = F0 + (max(vec3(1.0 - roughness), F0) - F0) * pow(1.0 - NdotV, 5.0);
    vec3 R = reflect(-V, N);
    float envUp = mix(0.5, 1.4, clamp(R.y * 0.5 + 0.5, 0.0, 1.0));
    vec3 color = uAmbient * ((1.0 - Fa) * (1.0 - metallic) * albedo + Fa * envUp);
    if (uLightingModel == 2) color = uAmbient * albedo;
    color *= ao;  // 간접광은 구석이나 틈에 덜 들어감

    // 방향광
    vec3 Ld = normalize(-uDirLightDir);
    color += shade(N, V, Ld, uDirLightColor * shadowFactor(uDirShadowLayer, uDirShadowMat, N, Ld), albedo, metallic, roughness);

    // 스포트라이트
    for (int i = 0; i < uNumSpots; ++i) {
        vec3 toLight = uSpots[i].position - vWorldPos;
        float dist = length(toLight);
        vec3 L = toLight / dist;
        float theta = dot(-L, normalize(uSpots[i].direction));
        float cone = clamp((theta - uSpots[i].outerCos) / (uSpots[i].innerCos - uSpots[i].outerCos), 0.0, 1.0);
        if (cone <= 0.0) continue;
        float atten = 1.0 / (dist * dist + 1.0);  // 거리 제곱에 반비례 (가까울 때 무한대가 되지 않도록 +1)
        float shadow = shadowFactor(uSpots[i].shadowLayer, uSpotShadowMat[i], N, L);
        vec3 radiance = uSpots[i].color * uSpots[i].intensity * cone * cone * atten * shadow;
        color += shade(N, V, L, radiance, albedo, metallic, roughness);
    }

    // 천장 점광원 (그림자 맵이 없어서 대신 SSAO로 구석을 어둡게: 넓게 퍼지는 보조광이라 근사가 자연스러움)
    for (int i = 0; i < uNumPoints; ++i) {
        vec3 toLight = uPoints[i].position - vWorldPos;
        float dist = length(toLight);
        vec3 radiance = uPoints[i].color * uPoints[i].intensity / (dist * dist + 1.0) * ao;
        color += shade(N, V, toLight / dist, radiance, albedo, metallic, roughness);
    }

    color += albedo * uEmissive;

    if (uLightingModel == 2) {
        // 툰: 전체 밝기를 4단계로 끊고, 윤곽선 근처를 어둡게
        float lum = dot(color, vec3(0.2126, 0.7152, 0.0722));
        float level = min(ceil(lum * 4.0) / 4.0, 1.5);
        color *= lum > 1e-4 ? level / lum : 0.0;
        if (dot(N, V) < 0.25) color *= 0.1;
    }

    // 선택 표시: 가장자리가 빛나는 림 라이트
    float rimGlow = pow(1.0 - NdotV, 2.5);
    color += uHighlight * (0.05 + 2.0 * rimGlow);

    FragColor = vec4(color, 1.0);
}

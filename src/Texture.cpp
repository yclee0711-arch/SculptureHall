#include "Texture.h"
#include <algorithm>
#include <cmath>
#include <iostream>

#define STB_IMAGE_IMPLEMENTATION
#include <stb_image.h>

// 명판 글자용 글꼴 래스터라이저: Dear ImGui에 들어 있는 stb_truetype을 사용
// (imgui_draw.cpp도 STBTT_STATIC으로 쓰므로 이 파일 안에서만 보이게 static으로 구현)
#define STBTT_STATIC
#define STB_TRUETYPE_IMPLEMENTATION
#include <imstb_truetype.h>
#include <cctype>
#include <cstdlib>
#include <fstream>
#include <iterator>

Texture::~Texture() {
    if (id_) glDeleteTextures(1, &id_);
}

void Texture::create(int w, int h, const std::vector<uint8_t>& rgba, bool srgb) {
    if (!id_) glGenTextures(1, &id_);
    glBindTexture(GL_TEXTURE_2D, id_);
    glTexImage2D(GL_TEXTURE_2D, 0, srgb ? GL_SRGB8_ALPHA8 : GL_RGBA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, rgba.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    // 비스듬히 보이는 바닥이 뭉개지지 않도록 비등방성 필터링 (OpenGL 4.6 코어 기능)
    if (GLAD_GL_VERSION_4_6) {
        float maxAniso = 1.0f;
        glGetFloatv(GL_MAX_TEXTURE_MAX_ANISOTROPY, &maxAniso);
        glTexParameterf(GL_TEXTURE_2D, GL_TEXTURE_MAX_ANISOTROPY, std::min(8.0f, maxAniso));
    }
    glBindTexture(GL_TEXTURE_2D, 0);
}

bool Texture::loadFile(const std::string& path, bool srgb) {
    int w, h, n;
    stbi_set_flip_vertically_on_load(true);
    unsigned char* data = stbi_load(path.c_str(), &w, &h, &n, 4);
    if (!data) return false;
    std::vector<uint8_t> rgba(data, data + (size_t)w * h * 4);
    stbi_image_free(data);
    create(w, h, rgba, srgb);
    return true;
}

void Texture::bind(int unit) const {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, id_);
}

namespace {

// 정수 격자 해시 기반 value noise (타일링되도록 period로 감쌈)
float hash(int x, int y, int seed) {
    uint32_t h = (uint32_t)x * 374761393u + (uint32_t)y * 668265263u + (uint32_t)seed * 2147483647u;
    h = (h ^ (h >> 13)) * 1274126177u;
    return (float)((h ^ (h >> 16)) & 0xffffff) / (float)0xffffff;
}

float valueNoise(float x, float y, int period, int seed) {
    int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    float fx = x - x0, fy = y - y0;
    auto w = [](int a, int p) { return ((a % p) + p) % p; };
    float a = hash(w(x0, period), w(y0, period), seed);
    float b = hash(w(x0 + 1, period), w(y0, period), seed);
    float c = hash(w(x0, period), w(y0 + 1, period), seed);
    float d = hash(w(x0 + 1, period), w(y0 + 1, period), seed);
    float ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
    return (a * (1 - ux) + b * ux) * (1 - uy) + (c * (1 - ux) + d * ux) * uy;
}

// 여러 옥타브를 합친 fractal noise, 결과 0~1
float fbm(float u, float v, int baseFreq, int octaves, int seed) {
    float sum = 0.0f, amp = 0.5f, norm = 0.0f;
    int freq = baseFreq;
    for (int i = 0; i < octaves; ++i) {
        sum += amp * valueNoise(u * freq, v * freq, freq, seed + i);
        norm += amp;
        amp *= 0.5f;
        freq *= 2;
    }
    return sum / norm;
}

// x, y 방향 주기가 다른 value noise (나뭇결처럼 한쪽으로 길게 늘어난 무늬용)
float noise2(float x, float y, int px, int py, int seed) {
    int x0 = (int)std::floor(x), y0 = (int)std::floor(y);
    float fx = x - x0, fy = y - y0;
    auto w = [](int a, int p) { return ((a % p) + p) % p; };
    float a = hash(w(x0, px), w(y0, py), seed);
    float b = hash(w(x0 + 1, px), w(y0, py), seed);
    float c = hash(w(x0, px), w(y0 + 1, py), seed);
    float d = hash(w(x0 + 1, px), w(y0 + 1, py), seed);
    float ux = fx * fx * (3 - 2 * fx), uy = fy * fy * (3 - 2 * fy);
    return (a * (1 - ux) + b * ux) * (1 - uy) + (c * (1 - ux) + d * ux) * uy;
}

void put(std::vector<uint8_t>& img, int i, float r, float g, float b) {
    img[i * 4 + 0] = (uint8_t)std::clamp(r * 255.0f, 0.0f, 255.0f);
    img[i * 4 + 1] = (uint8_t)std::clamp(g * 255.0f, 0.0f, 255.0f);
    img[i * 4 + 2] = (uint8_t)std::clamp(b * 255.0f, 0.0f, 255.0f);
    img[i * 4 + 3] = 255;
}

}  // namespace

namespace ProceduralTex {

std::vector<uint8_t> marbleTiles(int size, int tilesPerSide) {
    std::vector<uint8_t> img((size_t)size * size * 4);
    float grout = 0.012f;  // 줄눈 두께 (텍스처 비율)
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float u = (float)x / size, v = (float)y / size;
            float tu = u * tilesPerSide, tv = v * tilesPerSide;
            int tx = (int)tu, ty = (int)tv;
            float lu = tu - tx, lv = tv - ty;

            // 대리석 결: sin 무늬를 노이즈로 비틀어 만듦. 타일마다 결 방향을 다르게.
            float turb = fbm(u, v, 4, 5, 7);
            float angle = hash(tx, ty, 3) * 3.14159f;
            float dir = std::cos(angle) * u + std::sin(angle) * v;
            float vein = std::abs(std::sin((dir * 6.0f + turb * 4.0f) * 3.14159f));
            vein = std::pow(vein, 0.25f);  // 얇고 진한 결

            bool dark = ((tx + ty) % 2) == 1;  // 체크무늬로 두 가지 톤
            float base = dark ? 0.78f : 0.92f;
            float c = base * (0.82f + 0.18f * vein) - 0.05f * fbm(u, v, 16, 3, 11);
            float r = c, g = c * 0.985f, b = c * 0.96f;

            if (lu < grout || lv < grout || lu > 1 - grout || lv > 1 - grout) r = g = b = 0.35f;
            put(img, y * size + x, r, g, b);
        }
    }
    return img;
}

std::vector<uint8_t> plaster(int size) {
    std::vector<uint8_t> img((size_t)size * size * 4);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float u = (float)x / size, v = (float)y / size;
            float n = fbm(u, v, 8, 5, 21);
            float c = 0.80f + 0.08f * (n - 0.5f);
            put(img, y * size + x, c * 1.0f, c * 0.97f, c * 0.92f);  // 따뜻한 미색
        }
    }
    return img;
}

std::vector<uint8_t> woodPlanks(int size, int rows) {
    std::vector<uint8_t> img((size_t)size * size * 4);
    for (int y = 0; y < size; ++y) {
        float v = (float)y / size;
        float rowF = v * rows;
        int row = (int)rowF;
        float across = rowF - row;               // 판재 폭 방향 0~1
        float joint = hash(row, 0, 41);           // 줄마다 이음매 위치를 엇갈리게
        for (int x = 0; x < size; ++x) {
            float u = (float)x / size;
            float along = u - joint;
            if (along < 0) along += 1.0f;
            int plank = row;  // 한 줄에 판재 하나 (텍스처가 반복되면 이음매에서 다음 판재와 만남)

            // 판재마다 색과 결 위상을 조금씩 다르게
            float tone = 0.86f + 0.22f * hash(plank, 7, 43);
            float phase = hash(plank, 3, 47) * 10.0f;
            // 나뭇결: 판재 길이 방향으로 길게 늘어난 노이즈로 sin 무늬를 비틂
            float warp = 2.5f * noise2(u * 6.0f, v * rows * 2.0f, 6, rows * 2, 51)
                       + 0.6f * noise2(u * 24.0f, v * rows * 6.0f, 24, rows * 6, 53);
            float grain = 0.5f + 0.5f * std::sin((across * 7.0f + warp + phase) * 6.2831853f);
            grain = std::pow(grain, 3.0f);
            float fine = noise2(u * 256.0f, v * rows * 24.0f, 256, rows * 24, 57);
            float c = tone * (1.0f - 0.16f * grain) * (0.95f + 0.1f * fine);

            // 판재 사이 틈과 모서리
            float edge = std::min(across, 1.0f - across);
            float jointDist = std::min(along, 1.0f - along) * size;
            if (edge < 0.025f || jointDist < 1.5f) c *= 0.35f;
            else if (edge < 0.06f) c *= 0.9f;
            put(img, y * size + x, c * 0.66f, c * 0.47f, c * 0.31f);  // 밝은 오크색
        }
    }
    return img;
}

std::vector<uint8_t> ceiling(int size) {
    std::vector<uint8_t> img((size_t)size * size * 4);
    for (int y = 0; y < size; ++y) {
        for (int x = 0; x < size; ++x) {
            float u = (float)x / size, v = (float)y / size;
            float c = 0.88f + 0.03f * (fbm(u, v, 8, 3, 31) - 0.5f);
            bool seam = u < 0.01f || v < 0.01f;  // 천장 패널 이음새
            if (seam) c = 0.6f;
            put(img, y * size + x, c, c, c);
        }
    }
    return img;
}

}  // namespace ProceduralTex

// ---------------------------------------------------------------------------
// 명판 텍스처: 작품명을 코드로 그려서 이미지 파일 없이 만든다
// ---------------------------------------------------------------------------
namespace {
std::vector<unsigned char> loadSystemFont() {
    const char* candidates[] = {
        "C:/Windows/Fonts/georgiab.ttf", "C:/Windows/Fonts/georgia.ttf",
        "C:/Windows/Fonts/timesbd.ttf", "C:/Windows/Fonts/times.ttf",
        "/System/Library/Fonts/Supplemental/Georgia Bold.ttf",
        "/System/Library/Fonts/Supplemental/Times New Roman Bold.ttf",
        "/usr/share/fonts/truetype/dejavu/DejaVuSerif-Bold.ttf",
    };
    for (const char* path : candidates) {
        std::ifstream f(path, std::ios::binary);
        if (f) return std::vector<unsigned char>(std::istreambuf_iterator<char>(f), {});
    }
    return {};
}

// 한 줄의 폭(픽셀)
float lineWidth(const stbtt_fontinfo& font, const std::string& s, float scale) {
    float w = 0.0f;
    for (size_t i = 0; i < s.size(); ++i) {
        int adv, lsb;
        stbtt_GetCodepointHMetrics(&font, (unsigned char)s[i], &adv, &lsb);
        w += adv * scale;
        if (i + 1 < s.size()) w += stbtt_GetCodepointKernAdvance(&font, (unsigned char)s[i], (unsigned char)s[i + 1]) * scale;
    }
    return w;
}
}  // namespace

std::vector<uint8_t> ProceduralTex::plaqueText(const std::string& title, int w, int h) {
    static std::vector<unsigned char> fontData = loadSystemFont();
    if (fontData.empty()) return {};
    stbtt_fontinfo font;
    if (!stbtt_InitFont(&font, fontData.data(), stbtt_GetFontOffsetForIndex(fontData.data(), 0))) return {};

    // 괄호 부분은 빼고 대문자로: "David (head)" -> "DAVID"
    std::string text = title.substr(0, title.find(" ("));
    for (char& c : text) c = (char)std::toupper((unsigned char)c);

    // 바탕: 어두운 청동 + 가로 헤어라인(브러시드 메탈)
    std::vector<uint8_t> img((size_t)w * h * 4);
    auto put = [&](int x, int y, float r, float g, float b, float a) {
        size_t i = ((size_t)(h - 1 - y) * w + x) * 4;   // 텍스처는 아래쪽 행부터 저장
        img[i + 0] = (uint8_t)std::clamp(img[i + 0] * (1 - a) + r * a, 0.0f, 255.0f);
        img[i + 1] = (uint8_t)std::clamp(img[i + 1] * (1 - a) + g * a, 0.0f, 255.0f);
        img[i + 2] = (uint8_t)std::clamp(img[i + 2] * (1 - a) + b * a, 0.0f, 255.0f);
        img[i + 3] = 255;
    };
    for (int y = 0; y < h; ++y) {
        float n = (float)((y * 2654435761u >> 16) % 13) - 6.0f;
        for (int x = 0; x < w; ++x) put(x, y, 52 + n, 38 + n, 24 + n, 1.0f);
    }
    // 금색 테두리 2줄
    auto rect = [&](int m, int t, float r, float g, float b) {
        for (int y = m; y < h - m; ++y)
            for (int x = m; x < w - m; ++x)
                if (x < m + t || x >= w - m - t || y < m + t || y >= h - m - t) put(x, y, r, g, b, 1.0f);
    };
    rect(h / 33, h / 100 + 3, 214, 178, 110);
    rect(h / 17, 2, 150, 118, 70);

    // 글자 크기: 폭에 맞게 줄이되, 한 줄로는 너무 작아지면 가운데 공백에서 두 줄로 나눔
    float maxW = w * 0.86f;
    auto fitScale = [&](const std::vector<std::string>& ls, float maxPx) {
        float s = stbtt_ScaleForPixelHeight(&font, maxPx);
        for (const std::string& l : ls) s = std::min(s, s * maxW / std::max(1.0f, lineWidth(font, l, s)));
        return s;
    };
    std::vector<std::string> lines{text};
    float scale = fitScale(lines, h * 0.26f);
    if (scale < stbtt_ScaleForPixelHeight(&font, h * 0.15f)) {
        size_t best = std::string::npos;
        for (size_t i = text.find(' '); i != std::string::npos; i = text.find(' ', i + 1))
            if (best == std::string::npos || std::abs((int)i - (int)text.size() / 2) < std::abs((int)best - (int)text.size() / 2)) best = i;
        if (best != std::string::npos) {
            lines = {text.substr(0, best), text.substr(best + 1)};
            scale = fitScale(lines, h * 0.2f);
        }
    }

    int ascent, descent, gap;
    stbtt_GetFontVMetrics(&font, &ascent, &descent, &gap);
    float lineH = (ascent - descent) * scale * 1.1f;
    float y0 = h * 0.5f - lineH * lines.size() * 0.5f + ascent * scale;   // 첫 줄 기준선

    for (size_t li = 0; li < lines.size(); ++li) {
        const std::string& l = lines[li];
        float x = (w - lineWidth(font, l, scale)) * 0.5f;
        float base = y0 + li * lineH;
        for (size_t i = 0; i < l.size(); ++i) {
            int c = (unsigned char)l[i], gw, gh, xo, yo;
            unsigned char* bmp = stbtt_GetCodepointBitmap(&font, scale, scale, c, &gw, &gh, &xo, &yo);
            for (int by = 0; by < gh; ++by)
                for (int bx = 0; bx < gw; ++bx) {
                    int X = (int)x + xo + bx, Y = (int)base + yo + by;
                    if (X >= 0 && X < w && Y >= 0 && Y < h && bmp[by * gw + bx])
                        put(X, Y, 222, 186, 116, bmp[by * gw + bx] / 255.0f);
                }
            stbtt_FreeBitmap(bmp, nullptr);
            int adv, lsb;
            stbtt_GetCodepointHMetrics(&font, c, &adv, &lsb);
            x += adv * scale;
            if (i + 1 < l.size()) x += stbtt_GetCodepointKernAdvance(&font, c, (unsigned char)l[i + 1]) * scale;
        }
    }
    return img;
}

std::vector<uint8_t> ProceduralTex::titlePanel(const std::string& title, const std::string& subtitle, int w, int h) {
    static std::vector<unsigned char> fontData = loadSystemFont();
    if (fontData.empty()) return {};
    stbtt_fontinfo font;
    if (!stbtt_InitFont(&font, fontData.data(), stbtt_GetFontOffsetForIndex(fontData.data(), 0))) return {};

    std::vector<uint8_t> img((size_t)w * h * 4);
    auto put = [&](int x, int y, float r, float g, float b, float a) {
        size_t i = ((size_t)(h - 1 - y) * w + x) * 4;
        img[i + 0] = (uint8_t)std::clamp(img[i + 0] * (1 - a) + r * a, 0.0f, 255.0f);
        img[i + 1] = (uint8_t)std::clamp(img[i + 1] * (1 - a) + g * a, 0.0f, 255.0f);
        img[i + 2] = (uint8_t)std::clamp(img[i + 2] * (1 - a) + b * a, 0.0f, 255.0f);
        img[i + 3] = 255;
    };
    for (int y = 0; y < h; ++y)
        for (int x = 0; x < w; ++x) put(x, y, 34, 30, 32, 1.0f);   // 짙은 차콜 바탕

    // 글자 한 줄을 자간(tracking)을 주어 가운데 정렬로 그림
    auto drawLine = [&](const std::string& s, float px, float baseY, float tracking, float r, float g, float b) {
        auto measure = [&](float sc, float tr) {
            float wd = 0;
            for (size_t i = 0; i < s.size(); ++i) {
                int adv, lsb; stbtt_GetCodepointHMetrics(&font, (unsigned char)s[i], &adv, &lsb);
                wd += adv * sc + (i + 1 < s.size() ? tr : 0);
            }
            return wd;
        };
        float scale = stbtt_ScaleForPixelHeight(&font, px);
        float width = measure(scale, tracking);
        if (width > w * 0.9f) {   // 패널 폭의 90%를 넘으면 글자와 자간을 함께 줄임
            float k = w * 0.9f / width;
            scale *= k; tracking *= k; width = measure(scale, tracking);
        }
        float x = (w - width) * 0.5f;
        for (size_t i = 0; i < s.size(); ++i) {
            int c = (unsigned char)s[i], gw, gh, xo, yo;
            unsigned char* bmp = stbtt_GetCodepointBitmap(&font, scale, scale, c, &gw, &gh, &xo, &yo);
            for (int by = 0; by < gh; ++by)
                for (int bx = 0; bx < gw; ++bx) {
                    int X = (int)x + xo + bx, Y = (int)baseY + yo + by;
                    if (X >= 0 && X < w && Y >= 0 && Y < h && bmp[by * gw + bx]) put(X, Y, r, g, b, bmp[by * gw + bx] / 255.0f);
                }
            stbtt_FreeBitmap(bmp, nullptr);
            int adv, lsb; stbtt_GetCodepointHMetrics(&font, c, &adv, &lsb);
            x += adv * scale + tracking;
        }
        return width;
    };
    float tw = drawLine(title, h * 0.42f, h * 0.56f, h * 0.06f, 226, 190, 120);
    // 제목 아래 금색 가는 선
    for (int y = (int)(h * 0.66f); y < (int)(h * 0.66f) + 3; ++y)
        for (int x = (int)((w - tw * 0.55f) * 0.5f); x < (int)((w + tw * 0.55f) * 0.5f); ++x) put(x, y, 170, 136, 82, 1.0f);
    drawLine(subtitle, h * 0.15f, h * 0.84f, h * 0.025f, 200, 186, 160);
    return img;
}

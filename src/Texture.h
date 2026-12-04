#pragma once
#include <glad/gl.h>
#include <cstdint>
#include <string>
#include <vector>

class Texture {
public:
    Texture() = default;
    ~Texture();
    Texture(const Texture&) = delete;
    Texture& operator=(const Texture&) = delete;

    // 이미지 파일 로드 (stb_image). 색상 텍스처는 sRGB로 올려 감마를 올바르게 처리.
    bool loadFile(const std::string& path, bool srgb = true);
    // RGBA8 픽셀 배열로부터 생성
    void create(int w, int h, const std::vector<uint8_t>& rgba, bool srgb = true);
    void bind(int unit) const;
    GLuint id() const { return id_; }

private:
    GLuint id_ = 0;
};

// 실제 텍스처 파일이 없을 때 쓰는 절차적(procedural) 텍스처
namespace ProceduralTex {
std::vector<uint8_t> marbleTiles(int size, int tilesPerSide);  // 바닥: 대리석 타일 + 줄눈
std::vector<uint8_t> plaster(int size);                        // 벽: 회벽
std::vector<uint8_t> woodPlanks(int size, int rows);           // 바닥: 원목 마루 (rows = 텍스처 한 장의 판재 줄 수)
std::vector<uint8_t> ceiling(int size);                        // 천장: 밝은 패널
// 명판: 청동 바탕 + 금색 테두리 + 작품명(영문). 시스템 글꼴(.ttf)을 못 찾으면 빈 벡터를 돌려줌
std::vector<uint8_t> plaqueText(const std::string& title, int w, int h);
// 전시 타이틀 패널: 큰 제목 + 작은 부제
std::vector<uint8_t> titlePanel(const std::string& title, const std::string& subtitle, int w, int h);
}

#pragma once
#include <glad/gl.h>
#include <vector>

// 조명마다 하나씩 깊이 맵을 담는 2D 텍스처 배열 (Shadow mapping)
// layer i = i번째 스포트라이트, 마지막 layer = 방향광
class ShadowMaps {
public:
    ~ShadowMaps();
    bool create(int size, int layers);
    void beginLayer(int layer);  // 이 layer의 깊이 맵에 그리기 시작
    void bind(int unit) const;
    int size() const { return size_; }
    int layers() const { return layers_; }

private:
    GLuint tex_ = 0, fbo_ = 0;
    int size_ = 0, layers_ = 0;
};

// HDR 렌더 타깃: 밝기를 1.0에서 자르지 않도록 16비트 float 색으로 그리고,
// 4x MSAA 버퍼를 일반 텍스처로 resolve한 다음 톤 매핑 패스에서 읽음
class HdrTarget {
public:
    ~HdrTarget();
    void resize(int w, int h, int samples);
    void bindForScene() const;    // 장면을 여기에 그림
    void resolve() const;         // MSAA → 일반 텍스처
    GLuint colorTexture() const { return resolveTex_; }
    int width() const { return w_; }
    int height() const { return h_; }

private:
    void release();
    GLuint msFbo_ = 0, msColor_ = 0, msDepth_ = 0;
    GLuint resolveFbo_ = 0, resolveTex_ = 0;
    int w_ = 0, h_ = 0, samples_ = 0;
};

// 최종 화면(톤 매핑 + UI)을 그리는 8비트 버퍼. 스크린샷은 여기서 읽고, 화면에는 복사해서 보여줌
// (창이 가려져 있어도 스크린샷이 정확하도록)
class ColorTarget {
public:
    ~ColorTarget();
    void resize(int w, int h);
    void bind() const;
    void blitToScreen() const;
    void readPixels(std::vector<unsigned char>& rgb) const;

private:
    GLuint fbo_ = 0, tex_ = 0;
    int w_ = 0, h_ = 0;
};

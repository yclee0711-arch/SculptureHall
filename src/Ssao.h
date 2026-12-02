#pragma once
#include <glad/gl.h>
#include <glm/glm.hpp>
#include <vector>
#include "Shader.h"

// SSAO (Screen-Space Ambient Occlusion)
// 1) 장면의 view 공간 normal과 깊이를 텍스처에 그림 (geometry 패스)
// 2) 픽셀마다 normal 쪽 반구 안의 점들을 뽑아, 그 점이 다른 표면 뒤에 숨어 있는지 깊이로 검사 → 가려진 비율 = 주변 차폐
// 3) 노이즈를 없애려고 흐림
// 계산은 화면 절반 해상도에서 함 (성능)
class Ssao {
public:
    ~Ssao();
    bool init();
    void resize(int fullW, int fullH);

    // geometry 패스 시작: 이 셰이더로 uModel, uNormalMat을 설정하며 그리면 됨
    Shader& beginGeometry(const glm::mat4& view, const glm::mat4& proj);
    void compute(const glm::mat4& proj, float radius, float bias, float power);
    void bindResult(int unit) const;

    int width() const { return w_; }
    int height() const { return h_; }

private:
    void release();
    Shader geomShader_, ssaoShader_, blurShader_;
    GLuint geomFbo_ = 0, geomTex_ = 0, geomDepth_ = 0;
    GLuint aoFbo_ = 0, aoTex_ = 0;
    GLuint blurFbo_ = 0, blurTex_ = 0;
    GLuint emptyVao_ = 0;
    std::vector<glm::vec3> kernel_;
    int w_ = 0, h_ = 0;
};

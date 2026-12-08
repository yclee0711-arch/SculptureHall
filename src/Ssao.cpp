#include "Ssao.h"
#include "Assets.h"
#include <algorithm>
#include <cmath>
#include <iostream>
#include <random>
#include <string>

namespace {
constexpr int KERNEL_SIZE = 16;

GLuint makeTexture(int w, int h, GLenum internalFormat, GLenum format) {
    GLuint t;
    glGenTextures(1, &t);
    glBindTexture(GL_TEXTURE_2D, t);
    glTexImage2D(GL_TEXTURE_2D, 0, internalFormat, w, h, 0, format, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    return t;
}

GLuint makeFbo(GLuint colorTex, GLuint depthRb = 0) {
    GLuint f;
    glGenFramebuffers(1, &f);
    glBindFramebuffer(GL_FRAMEBUFFER, f);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, colorTex, 0);
    if (depthRb) glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, depthRb);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) std::cerr << "[SSAO] framebuffer incomplete\n";
    return f;
}
}  // namespace

Ssao::~Ssao() {
    release();
    if (emptyVao_) glDeleteVertexArrays(1, &emptyVao_);
}

bool Ssao::init() {
    bool ok = geomShader_.load(assetPath("shaders/gbuffer.vert"), assetPath("shaders/gbuffer.frag")) &&
              ssaoShader_.load(assetPath("shaders/post.vert"), assetPath("shaders/ssao.frag")) &&
              blurShader_.load(assetPath("shaders/post.vert"), assetPath("shaders/blur.frag"));
    glGenVertexArrays(1, &emptyVao_);

    // 반구 안의 샘플 점: 중심 근처에 더 많이 모이도록 (가까운 차폐가 더 중요)
    std::mt19937 rng(1234);
    std::uniform_real_distribution<float> rnd(0.0f, 1.0f);
    for (int i = 0; i < KERNEL_SIZE; ++i) {
        glm::vec3 s(rnd(rng) * 2.0f - 1.0f, rnd(rng) * 2.0f - 1.0f, rnd(rng));
        s = glm::normalize(s) * rnd(rng);
        float scale = (float)i / KERNEL_SIZE;
        s *= 0.1f + 0.9f * scale * scale;
        kernel_.push_back(s);
    }
    return ok;
}

void Ssao::release() {
    GLuint fbos[] = {geomFbo_, aoFbo_, blurFbo_};
    GLuint texs[] = {geomTex_, aoTex_, blurTex_};
    for (GLuint f : fbos) if (f) glDeleteFramebuffers(1, &f);
    for (GLuint t : texs) if (t) glDeleteTextures(1, &t);
    if (geomDepth_) glDeleteRenderbuffers(1, &geomDepth_);
    geomFbo_ = aoFbo_ = blurFbo_ = geomTex_ = aoTex_ = blurTex_ = geomDepth_ = 0;
}

void Ssao::resize(int fullW, int fullH) {
    int w = std::max(1, fullW / 2), h = std::max(1, fullH / 2);
    if (w == w_ && h == h_ && geomFbo_) return;
    release();
    w_ = w;
    h_ = h;
    geomTex_ = makeTexture(w, h, GL_RGBA16F, GL_RGBA);  // xyz = view normal, w = 깊이(카메라에서의 거리)
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glGenRenderbuffers(1, &geomDepth_);
    glBindRenderbuffer(GL_RENDERBUFFER, geomDepth_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    geomFbo_ = makeFbo(geomTex_, geomDepth_);
    aoTex_ = makeTexture(w, h, GL_R16F, GL_RED);
    aoFbo_ = makeFbo(aoTex_);
    blurTex_ = makeTexture(w, h, GL_R16F, GL_RED);
    blurFbo_ = makeFbo(blurTex_);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
}

Shader& Ssao::beginGeometry(const glm::mat4& view, const glm::mat4& proj) {
    glBindFramebuffer(GL_FRAMEBUFFER, geomFbo_);
    glViewport(0, 0, w_, h_);
    glClearColor(0.0f, 0.0f, 0.0f, 1e4f);  // 아무것도 없는 곳 = 아주 멀리
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    geomShader_.use();
    geomShader_.set("uView", view);
    geomShader_.set("uProj", proj);
    return geomShader_;
}

void Ssao::compute(const glm::mat4& proj, float radius, float bias, float power) {
    glDisable(GL_DEPTH_TEST);
    glBindVertexArray(emptyVao_);

    glBindFramebuffer(GL_FRAMEBUFFER, aoFbo_);
    glViewport(0, 0, w_, h_);
    ssaoShader_.use();
    ssaoShader_.set("uGeom", 0);
    ssaoShader_.set("uProj", proj);
    ssaoShader_.set("uInvProj", glm::inverse(proj));
    ssaoShader_.set("uRadius", radius);
    ssaoShader_.set("uBias", bias);
    ssaoShader_.set("uPower", power);
    for (int i = 0; i < KERNEL_SIZE; ++i) ssaoShader_.set(("uKernel[" + std::to_string(i) + "]").c_str(), kernel_[i]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, geomTex_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindFramebuffer(GL_FRAMEBUFFER, blurFbo_);
    blurShader_.use();
    blurShader_.set("uAO", 0);
    blurShader_.set("uGeom", 1);
    glBindTexture(GL_TEXTURE_2D, aoTex_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, geomTex_);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glBindVertexArray(0);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glEnable(GL_DEPTH_TEST);
}

void Ssao::bindResult(int unit) const {
    glActiveTexture(GL_TEXTURE0 + unit);
    glBindTexture(GL_TEXTURE_2D, blurTex_);
}

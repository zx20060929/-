// HDR render target + bloom + ACES tonemapping post-processing pipeline.
#pragma once

#include <glad/gl.h>
#include <string>

class PostFX {
public:
    bool init(std::string& err);
    void shutdown();

    // Call once per frame with the framebuffer size; recreates targets on resize.
    void ensureSize(int w, int h);

    // Binds the HDR target, sets viewport and clears color/depth. Scene is drawn into it.
    void beginScene();

    // Bright-pass + separable blur + composite (bloom + exposure + ACES + gamma + vignette)
    // to the default framebuffer (FBO 0).
    void endScene();

    GLuint hdrFbo() const { return hdrFbo_; }
    int width() const { return w_; }
    int height() const { return h_; }

    // Tunables (also editable from the ImGui panel).
    float exposure = 1.0f;
    float bloomIntensity = 0.55f;
    float bloomThreshold = 0.90f;
    float vignette = 0.45f;
    bool bloomEnabled = true;

private:
    bool createTargets(int w, int h);
    void destroyTargets();
    void bindFullscreenTarget(GLuint fbo, int w, int h);

    GLuint progBright_ = 0, progBlur_ = 0, progComposite_ = 0, vao_ = 0;
    GLint uBrightScene_ = -1, uBrightThreshold_ = -1;
    GLint uBlurTex_ = -1, uBlurDir_ = -1;
    GLint uCompScene_ = -1, uCompBloom_ = -1, uCompExposure_ = -1, uCompBloomIntensity_ = -1,
          uCompVignette_ = -1, uCompUseBloom_ = -1;
    GLuint hdrFbo_ = 0, hdrColor_ = 0, hdrDepthRbo_ = 0;
    GLuint bloomFbo_[2] = {0, 0}, bloomTex_[2] = {0, 0};
    int w_ = 0, h_ = 0, bw_ = 0, bh_ = 0;
};

// HDR render target + bloom + ACES tonemapping post-processing pipeline.
#pragma once

#include <glad/gl.h>
#include <string>

class PostFX {
public:
    bool init(std::string& err);
    void shutdown();

    // Call once per frame with the framebuffer size; existing targets survive failed resizes.
    bool ensureSize(int w, int h, std::string& error);

    // Binds the HDR target, sets viewport and clears color/depth. Scene is drawn into it.
    void beginScene();

    // Bright-pass + separable blur + composite (bloom + exposure + ACES + gamma + vignette)
    // to the default framebuffer (FBO 0).
    void endScene();

    GLuint hdrFbo() const { return targets_.hdrFbo; }
    int width() const { return targets_.width; }
    int height() const { return targets_.height; }

    // Tunables (also editable from the ImGui panel).
    float exposure = 1.0f;
    float bloomIntensity = 0.55f;
    float bloomThreshold = 0.90f;
    float vignette = 0.45f;
    bool bloomEnabled = true;

private:
    struct Targets {
        GLuint hdrFbo = 0, hdrColor = 0, hdrDepthRbo = 0;
        GLuint bloomFbo[2] = {0, 0}, bloomTex[2] = {0, 0};
        int width = 0, height = 0, bloomWidth = 0, bloomHeight = 0;
    };

    bool createTargets(int w, int h, Targets& targets, std::string& error);
    static void destroyTargets(Targets& targets);
    void bindFullscreenTarget(GLuint fbo, int w, int h);

    GLuint progBright_ = 0, progBlur_ = 0, progComposite_ = 0, vao_ = 0;
    GLint uBrightScene_ = -1, uBrightThreshold_ = -1;
    GLint uBlurTex_ = -1, uBlurDir_ = -1;
    GLint uCompScene_ = -1, uCompBloom_ = -1, uCompExposure_ = -1, uCompBloomIntensity_ = -1,
          uCompVignette_ = -1, uCompUseBloom_ = -1;
    Targets targets_;
};

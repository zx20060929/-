#include "post.h"

#include <cstdio>

static const char* kFullscreenVS = R"(#version 450 core
out vec2 vUV;
void main()
{
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vUV = p;
    gl_Position = vec4(p * 2.0 - 1.0, 0.0, 1.0);
}
)";

static const char* kBrightFS = R"(#version 450 core
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uScene;
uniform float uThreshold;
void main()
{
    vec3 c = texture(uScene, vUV).rgb;
    float l = dot(c, vec3(0.2126, 0.7152, 0.0722));
    float soft = clamp((l - uThreshold) / max(l, 1e-4), 0.0, 1.0);
    fragColor = vec4(c * soft, 1.0);
}
)";

static const char* kBlurFS = R"(#version 450 core
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uTex;
uniform vec2 uDir;     // texel-space step (already multiplied by 1/resolution)
void main()
{
    const float w[5] = float[](0.227027, 0.1945946, 0.1216216, 0.054054, 0.016216);
    vec3 sum = texture(uTex, vUV).rgb * w[0];
    for (int i = 1; i < 5; ++i) {
        vec2 o = uDir * float(i) * 1.6;
        sum += texture(uTex, vUV + o).rgb * w[i];
        sum += texture(uTex, vUV - o).rgb * w[i];
    }
    fragColor = vec4(sum, 1.0);
}
)";

static const char* kCompositeFS = R"(#version 450 core
in vec2 vUV;
out vec4 fragColor;
uniform sampler2D uScene;
uniform sampler2D uBloom;
uniform float uExposure;
uniform float uBloomIntensity;
uniform float uVignette;
uniform int uUseBloom;

vec3 aces(vec3 x)
{
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main()
{
    vec3 hdr = texture(uScene, vUV).rgb;
    if (uUseBloom == 1)
        hdr += texture(uBloom, vUV).rgb * uBloomIntensity;

    vec3 c = aces(hdr * uExposure);
    c = pow(c, vec3(1.0 / 2.2));

    // gentle filmic vignette
    vec2 q = vUV - 0.5;
    float vig = smoothstep(0.12, 0.72, dot(q, q));
    c *= 1.0 - uVignette * vig;

    fragColor = vec4(c, 1.0);
}
)";

static GLuint compileShader(GLenum type, const char* src, std::string& err)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        err = std::string("post shader compile error: ") + log;
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint linkProgram(const char* vs, const char* fs, std::string& err)
{
    GLuint v = compileShader(GL_VERTEX_SHADER, vs, err);
    if (!v) return 0;
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs, err);
    if (!f) { glDeleteShader(v); return 0; }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        err = std::string("post program link error: ") + log;
        glDeleteProgram(p);
        p = 0;
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

bool PostFX::init(std::string& err)
{
    progBright_ = linkProgram(kFullscreenVS, kBrightFS, err);
    if (!progBright_) return false;
    progBlur_ = linkProgram(kFullscreenVS, kBlurFS, err);
    if (!progBlur_) return false;
    progComposite_ = linkProgram(kFullscreenVS, kCompositeFS, err);
    if (!progComposite_) return false;
    glGenVertexArrays(1, &vao_);

    uBrightScene_ = glGetUniformLocation(progBright_, "uScene");
    uBrightThreshold_ = glGetUniformLocation(progBright_, "uThreshold");
    uBlurTex_ = glGetUniformLocation(progBlur_, "uTex");
    uBlurDir_ = glGetUniformLocation(progBlur_, "uDir");
    uCompScene_ = glGetUniformLocation(progComposite_, "uScene");
    uCompBloom_ = glGetUniformLocation(progComposite_, "uBloom");
    uCompExposure_ = glGetUniformLocation(progComposite_, "uExposure");
    uCompBloomIntensity_ = glGetUniformLocation(progComposite_, "uBloomIntensity");
    uCompVignette_ = glGetUniformLocation(progComposite_, "uVignette");
    uCompUseBloom_ = glGetUniformLocation(progComposite_, "uUseBloom");
    glProgramUniform1i(progBright_, uBrightScene_, 0);
    glProgramUniform1i(progBlur_, uBlurTex_, 0);
    glProgramUniform1i(progComposite_, uCompScene_, 0);
    glProgramUniform1i(progComposite_, uCompBloom_, 1);
    return true;
}

void PostFX::shutdown()
{
    destroyTargets();
    if (vao_) glDeleteVertexArrays(1, &vao_);
    vao_ = 0;
    for (GLuint p : {progBright_, progBlur_, progComposite_}) if (p) glDeleteProgram(p);
    progBright_ = progBlur_ = progComposite_ = 0;
}

void PostFX::destroyTargets()
{
    if (hdrFbo_) glDeleteFramebuffers(1, &hdrFbo_);
    if (hdrColor_) glDeleteTextures(1, &hdrColor_);
    if (hdrDepthRbo_) glDeleteRenderbuffers(1, &hdrDepthRbo_);
    for (int i = 0; i < 2; ++i) {
        if (bloomFbo_[i]) glDeleteFramebuffers(1, &bloomFbo_[i]);
        if (bloomTex_[i]) glDeleteTextures(1, &bloomTex_[i]);
        bloomFbo_[i] = 0;
        bloomTex_[i] = 0;
    }
    hdrFbo_ = hdrColor_ = hdrDepthRbo_ = 0;
}

bool PostFX::createTargets(int w, int h)
{
    destroyTargets();
    w_ = w; h_ = h;
    bw_ = w / 2 > 0 ? w / 2 : 1;
    bh_ = h / 2 > 0 ? h / 2 : 1;

    // --- HDR color + depth ---
    glGenFramebuffers(1, &hdrFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_);

    glGenTextures(1, &hdrColor_);
    glBindTexture(GL_TEXTURE_2D, hdrColor_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, hdrColor_, 0);

    glGenRenderbuffers(1, &hdrDepthRbo_);
    glBindRenderbuffer(GL_RENDERBUFFER, hdrDepthRbo_);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, hdrDepthRbo_);
    if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;

    // --- bloom targets (half resolution, RGBA16F) ---
    for (int i = 0; i < 2; ++i) {
        glGenFramebuffers(1, &bloomFbo_[i]);
        glBindFramebuffer(GL_FRAMEBUFFER, bloomFbo_[i]);
        glGenTextures(1, &bloomTex_[i]);
        glBindTexture(GL_TEXTURE_2D, bloomTex_[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, bw_, bh_, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, bloomTex_[i], 0);
        if (glCheckFramebufferStatus(GL_FRAMEBUFFER) != GL_FRAMEBUFFER_COMPLETE) return false;
    }
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    return true;
}

void PostFX::ensureSize(int w, int h)
{
    if (w == w_ && h == h_ && hdrFbo_) return;
    if (w <= 0 || h <= 0) return;
    createTargets(w, h);
}

void PostFX::bindFullscreenTarget(GLuint fbo, int w, int h)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, w, h);
}

void PostFX::beginScene()
{
    glBindFramebuffer(GL_FRAMEBUFFER, hdrFbo_);
    glViewport(0, 0, w_, h_);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);   // depth buffer is cleared by the first draw pass (renderer clears it)
}

void PostFX::endScene()
{
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glBindVertexArray(vao_);

    if (bloomEnabled) {
        // 1) bright pass: HDR -> bloom[0] (half res)
        bindFullscreenTarget(bloomFbo_[0], bw_, bh_);
        glUseProgram(progBright_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, hdrColor_);
        glUniform1f(uBrightThreshold_, bloomThreshold);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // 2) separable blur, two iterations ping-pong
        glUseProgram(progBlur_);
        int src = 0;
        for (int iter = 0; iter < 2; ++iter) {
            // horizontal: src -> dst
            int dst = 1 - src;
            bindFullscreenTarget(bloomFbo_[dst], bw_, bh_);
            glBindTexture(GL_TEXTURE_2D, bloomTex_[src]);
            glUniform2f(uBlurDir_, 1.0f / (float)bw_, 0.0f);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            // vertical: dst -> src
            bindFullscreenTarget(bloomFbo_[src], bw_, bh_);
            glBindTexture(GL_TEXTURE_2D, bloomTex_[dst]);
            glUniform2f(uBlurDir_, 0.0f, 1.0f / (float)bh_);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    // 3) composite to default framebuffer
    bindFullscreenTarget(0, w_, h_);
    glUseProgram(progComposite_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, hdrColor_);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, bloomTex_[0]);
    glUniform1f(uCompExposure_, exposure);
    glUniform1f(uCompBloomIntensity_, bloomIntensity);
    glUniform1f(uCompVignette_, vignette);
    glUniform1i(uCompUseBloom_, bloomEnabled ? 1 : 0);
    glDrawArrays(GL_TRIANGLES, 0, 3);

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glUseProgram(0);

    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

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
// G9：污染色阶与热扭曲（默认 pollution=0 且 heatCount=0 → 走与原版完全相同的分支）
uniform float uPollution;
uniform vec3 uPollutionTint;
uniform int uHeatCount;
uniform vec4 uHeatSources[12];
uniform vec2 uAspect;
uniform float uTime;

vec3 aces(vec3 x)
{
    return clamp((x * (2.51 * x + 0.03)) / (x * (2.43 * x + 0.59) + 0.14), 0.0, 1.0);
}

void main()
{
    vec2 uv = vUV;
    if (uPollution > 0.0001 || uHeatCount > 0)
    {
        // 热扭曲：以热源屏幕位置为圆心径向衰减的正弦扰动采样（火焰晃动感）
        if (uHeatCount > 0)
        {
            vec2 disp = vec2(0.0);
            for (int i = 0; i < uHeatCount; ++i)
            {
                vec4 hs = uHeatSources[i];
                vec2 d = (uv - hs.xy) * uAspect;
                float r = max(hs.z, 0.001);
                float dist = length(d);
                if (dist < r)
                {
                    float w = 1.0 - dist / r;
                    w *= w;
                    vec2 dir = dist > 1.0e-4 ? d / dist : vec2(0.0);
                    float osc = sin(uTime * 9.0 + dist * 34.0 + float(i) * 1.7);
                    disp += dir * osc * w * hs.w * 0.010;
                }
            }
            uv += disp / uAspect;
        }
    }
    vec3 hdr = texture(uScene, uv).rgb;
    if (uUseBloom == 1)
        hdr += texture(uBloom, uv).rgb * uBloomIntensity;

    vec3 c = aces(hdr * uExposure);
    c = pow(c, vec3(1.0 / 2.2));

    // gentle filmic vignette
    vec2 q = vUV - 0.5;
    float vig = smoothstep(0.12, 0.72, dot(q, q));
    c *= 1.0 - uVignette * vig;

    if (uPollution > 0.0001)
    {
        float g = dot(c, vec3(0.299, 0.587, 0.114));
        c = mix(c, vec3(g), 0.35 * uPollution);                                   // 轻微去饱和
        c = mix(c, c * (1.0 - 0.22 * uPollution) + uPollutionTint * 0.30, 0.55 * uPollution); // 紫黑暗调
        float pv = smoothstep(0.04, 0.55, dot(q, q));
        c = mix(c, uPollutionTint * 0.55, pv * 0.50 * uPollution);                // 紫黑暗角
    }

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
    if (!progBright_) { shutdown(); return false; }
    progBlur_ = linkProgram(kFullscreenVS, kBlurFS, err);
    if (!progBlur_) { shutdown(); return false; }
    progComposite_ = linkProgram(kFullscreenVS, kCompositeFS, err);
    if (!progComposite_) { shutdown(); return false; }
    glGenVertexArrays(1, &vao_);
    if (!vao_) {
        err = "post vertex array allocation returned 0";
        shutdown();
        return false;
    }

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
    uCompPollution_ = glGetUniformLocation(progComposite_, "uPollution");
    uCompPollutionTint_ = glGetUniformLocation(progComposite_, "uPollutionTint");
    uCompHeatCount_ = glGetUniformLocation(progComposite_, "uHeatCount");
    uCompHeatSources_ = glGetUniformLocation(progComposite_, "uHeatSources");
    uCompAspect_ = glGetUniformLocation(progComposite_, "uAspect");
    uCompTime_ = glGetUniformLocation(progComposite_, "uTime");
    glProgramUniform1i(progBright_, uBrightScene_, 0);
    glProgramUniform1i(progBlur_, uBlurTex_, 0);
    glProgramUniform1i(progComposite_, uCompScene_, 0);
    glProgramUniform1i(progComposite_, uCompBloom_, 1);
    return true;
}

void PostFX::shutdown()
{
    destroyTargets(targets_);
    if (vao_) glDeleteVertexArrays(1, &vao_);
    vao_ = 0;
    for (GLuint p : {progBright_, progBlur_, progComposite_}) if (p) glDeleteProgram(p);
    progBright_ = progBlur_ = progComposite_ = 0;
}

void PostFX::destroyTargets(Targets& targets)
{
    if (targets.hdrFbo) glDeleteFramebuffers(1, &targets.hdrFbo);
    if (targets.hdrColor) glDeleteTextures(1, &targets.hdrColor);
    if (targets.hdrDepthRbo) glDeleteRenderbuffers(1, &targets.hdrDepthRbo);
    for (int i = 0; i < 2; ++i) {
        if (targets.bloomFbo[i]) glDeleteFramebuffers(1, &targets.bloomFbo[i]);
        if (targets.bloomTex[i]) glDeleteTextures(1, &targets.bloomTex[i]);
    }
    targets = Targets{};
}

bool PostFX::createTargets(int w, int h, Targets& targets, std::string& error)
{
    GLint previousFramebuffer = 0;
    GLint previousRenderbuffer = 0;
    GLint previousActiveTexture = GL_TEXTURE0;
    GLint previousTexture = 0;
    glGetIntegerv(GL_FRAMEBUFFER_BINDING, &previousFramebuffer);
    glGetIntegerv(GL_RENDERBUFFER_BINDING, &previousRenderbuffer);
    glGetIntegerv(GL_ACTIVE_TEXTURE, &previousActiveTexture);
    glActiveTexture(GL_TEXTURE0);
    glGetIntegerv(GL_TEXTURE_BINDING_2D, &previousTexture);

    auto restoreBindings = [&]() {
        glBindFramebuffer(GL_FRAMEBUFFER, static_cast<GLuint>(previousFramebuffer));
        glBindRenderbuffer(GL_RENDERBUFFER, static_cast<GLuint>(previousRenderbuffer));
        glBindTexture(GL_TEXTURE_2D, static_cast<GLuint>(previousTexture));
        glActiveTexture(static_cast<GLenum>(previousActiveTexture));
    };
    auto fail = [&](const char* message) {
        error = message;
        restoreBindings();
        destroyTargets(targets);
        return false;
    };
    auto incomplete = [&](const char* name, GLenum status) {
        char message[160];
        std::snprintf(message, sizeof(message), "post target %s framebuffer incomplete (status 0x%04X)",
                      name, static_cast<unsigned int>(status));
        return fail(message);
    };

    targets = Targets{};
    const int bloomWidth = w / 2 > 0 ? w / 2 : 1;
    const int bloomHeight = h / 2 > 0 ? h / 2 : 1;

    // --- HDR color + depth ---
    glGenFramebuffers(1, &targets.hdrFbo);
    if (!targets.hdrFbo) return fail("post target HDR framebuffer allocation returned 0");
    glBindFramebuffer(GL_FRAMEBUFFER, targets.hdrFbo);

    glGenTextures(1, &targets.hdrColor);
    if (!targets.hdrColor) return fail("post target HDR color texture allocation returned 0");
    glBindTexture(GL_TEXTURE_2D, targets.hdrColor);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, w, h, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, targets.hdrColor, 0);

    glGenRenderbuffers(1, &targets.hdrDepthRbo);
    if (!targets.hdrDepthRbo) return fail("post target HDR depth allocation returned 0");
    glBindRenderbuffer(GL_RENDERBUFFER, targets.hdrDepthRbo);
    glRenderbufferStorage(GL_RENDERBUFFER, GL_DEPTH_COMPONENT24, w, h);
    glFramebufferRenderbuffer(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_RENDERBUFFER, targets.hdrDepthRbo);
    const GLenum hdrStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    if (hdrStatus != GL_FRAMEBUFFER_COMPLETE) return incomplete("HDR", hdrStatus);

    // --- bloom targets (half resolution, RGBA16F) ---
    for (int i = 0; i < 2; ++i) {
        glGenFramebuffers(1, &targets.bloomFbo[i]);
        if (!targets.bloomFbo[i]) return fail("post target bloom framebuffer allocation returned 0");
        glBindFramebuffer(GL_FRAMEBUFFER, targets.bloomFbo[i]);
        glGenTextures(1, &targets.bloomTex[i]);
        if (!targets.bloomTex[i]) return fail("post target bloom texture allocation returned 0");
        glBindTexture(GL_TEXTURE_2D, targets.bloomTex[i]);
        glTexImage2D(GL_TEXTURE_2D, 0, GL_RGBA16F, bloomWidth, bloomHeight, 0, GL_RGBA, GL_HALF_FLOAT, nullptr);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
        glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
        glFramebufferTexture2D(GL_FRAMEBUFFER, GL_COLOR_ATTACHMENT0, GL_TEXTURE_2D, targets.bloomTex[i], 0);
        const GLenum bloomStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
        if (bloomStatus != GL_FRAMEBUFFER_COMPLETE) {
            char name[32];
            std::snprintf(name, sizeof(name), "bloom[%d]", i);
            return incomplete(name, bloomStatus);
        }
    }

    targets.width = w;
    targets.height = h;
    targets.bloomWidth = bloomWidth;
    targets.bloomHeight = bloomHeight;
    restoreBindings();
    return true;
}

bool PostFX::ensureSize(int w, int h, std::string& error)
{
    error.clear();
    if (w <= 0 || h <= 0) {
        error = "post target resize requested with non-positive dimensions";
        return false;
    }
    if (w == targets_.width && h == targets_.height && targets_.hdrFbo) return true;

    Targets replacement;
    if (!createTargets(w, h, replacement, error)) return false;

    Targets previous = targets_;
    targets_ = replacement;
    destroyTargets(previous);
    return true;
}

void PostFX::bindFullscreenTarget(GLuint fbo, int w, int h)
{
    glBindFramebuffer(GL_FRAMEBUFFER, fbo);
    glViewport(0, 0, w, h);
}

void PostFX::beginScene()
{
    if (!targets_.hdrFbo) return;
    glBindFramebuffer(GL_FRAMEBUFFER, targets_.hdrFbo);
    glViewport(0, 0, targets_.width, targets_.height);
    glDisable(GL_BLEND);
    glDisable(GL_DEPTH_TEST);
    glDepthMask(GL_FALSE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT);   // depth buffer is cleared by the first draw pass (renderer clears it)
}

void PostFX::endScene()
{
    if (!targets_.hdrFbo) return;
    glDisable(GL_DEPTH_TEST);
    glDisable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glBindVertexArray(vao_);

    if (bloomEnabled) {
        // 1) bright pass: HDR -> bloom[0] (half res)
        bindFullscreenTarget(targets_.bloomFbo[0], targets_.bloomWidth, targets_.bloomHeight);
        glUseProgram(progBright_);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, targets_.hdrColor);
        glUniform1f(uBrightThreshold_, bloomThreshold);
        glDrawArrays(GL_TRIANGLES, 0, 3);

        // 2) separable blur, two iterations ping-pong
        glUseProgram(progBlur_);
        int src = 0;
        for (int iter = 0; iter < 2; ++iter) {
            // horizontal: src -> dst
            int dst = 1 - src;
            bindFullscreenTarget(targets_.bloomFbo[dst], targets_.bloomWidth, targets_.bloomHeight);
            glBindTexture(GL_TEXTURE_2D, targets_.bloomTex[src]);
            glUniform2f(uBlurDir_, 1.0f / (float)targets_.bloomWidth, 0.0f);
            glDrawArrays(GL_TRIANGLES, 0, 3);
            // vertical: dst -> src
            bindFullscreenTarget(targets_.bloomFbo[src], targets_.bloomWidth, targets_.bloomHeight);
            glBindTexture(GL_TEXTURE_2D, targets_.bloomTex[dst]);
            glUniform2f(uBlurDir_, 0.0f, 1.0f / (float)targets_.bloomHeight);
            glDrawArrays(GL_TRIANGLES, 0, 3);
        }
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
    }

    // 3) composite to default framebuffer
    bindFullscreenTarget(0, targets_.width, targets_.height);
    glUseProgram(progComposite_);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, targets_.hdrColor);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, targets_.bloomTex[0]);
    glUniform1f(uCompExposure_, exposure);
    glUniform1f(uCompBloomIntensity_, bloomIntensity);
    glUniform1f(uCompVignette_, vignette);
    glUniform1i(uCompUseBloom_, bloomEnabled ? 1 : 0);
    // G9：污染色阶与热扭曲（默认 0 / 空，行为与原版一致）
    float heatData[PostFX::kMaxHeatSources * 4] = {0.0f};
    int heatCount = 0;
    for (const glm::vec4& h : heatSources) {
        if (heatCount >= PostFX::kMaxHeatSources) break;
        for (int k = 0; k < 4; ++k) heatData[heatCount * 4 + k] = (&h.x)[k];
        ++heatCount;
    }
    const float aspect = targets_.height > 0
                             ? static_cast<float>(targets_.width) / static_cast<float>(targets_.height)
                             : 1.0f;
    glUniform1f(uCompPollution_, pollutionGrade);
    glUniform3f(uCompPollutionTint_, pollutionTint.r, pollutionTint.g, pollutionTint.b);
    glUniform1i(uCompHeatCount_, heatCount);
    if (heatCount > 0) glUniform4fv(uCompHeatSources_, PostFX::kMaxHeatSources, heatData);
    glUniform2f(uCompAspect_, aspect, 1.0f);
    glUniform1f(uCompTime_, heatTime);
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

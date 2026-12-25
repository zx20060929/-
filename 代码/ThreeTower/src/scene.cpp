#include "scene.h"
#include "game/vfx_textures.h"

#include "game/json.h"

#include <cgltf.h>
#include <stb_image.h>

#define GLM_ENABLE_EXPERIMENTAL
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>
#include <glm/gtx/matrix_decompose.hpp>
#include <glm/gtx/quaternion.hpp>

#include <algorithm>
#include <cmath>
#include <cstddef>
#include <cstdio>
#include <cstring>
#include <vector>

// ---------------------------------------------------------------------------
// Coordinate conversion: glTF (Y-up) -> Blender world (Z-up)
//   C(x, y, z) = (x, -z, y)
// ---------------------------------------------------------------------------
glm::mat4 gltfToWorldMatrix()
{
    glm::mat4 c(1.0f);
    c[0] = glm::vec4(1, 0, 0, 0);
    c[1] = glm::vec4(0, 0, 1, 0);
    c[2] = glm::vec4(0, -1, 0, 0);
    c[3] = glm::vec4(0, 0, 0, 1);
    return c;
}

// ---------------------------------------------------------------------------
// Shaders
// ---------------------------------------------------------------------------
static const char* kMainVS = R"(#version 450 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aNormal;
layout(location = 2) in vec4 aColor;
layout(location = 3) in vec2 aUV0;
layout(location = 4) in vec2 aUV1;
layout(location = 5) in vec4 aJoints;
layout(location = 6) in vec4 aWeights;

uniform mat4 uViewProj;
uniform mat4 uModel;
uniform int uMode;      // 0 lit, 1 grass, 2 water, 3 seal
uniform float uTime;
uniform vec2 uGrassWindDir;
uniform float uGrassGust;
uniform int uSkinned;
uniform int uUseVColor;
uniform samplerBuffer uJointMat;   // glTF-space skin matrices

out vec3 vWorld;
out vec3 vNormal;
out vec4 vColor;
out vec2 vUV0;
out vec2 vUV1;

const float TAU = 6.2831853;

mat4 jointMat(int idx)
{
    return mat4(texelFetch(uJointMat, idx * 4 + 0), texelFetch(uJointMat, idx * 4 + 1),
                texelFetch(uJointMat, idx * 4 + 2), texelFetch(uJointMat, idx * 4 + 3));
}

void main()
{
    vec4 pLocal = vec4(aPos, 1.0);
    vec3 nLocal = aNormal;
    if (uSkinned == 1) {
        int j0 = int(aJoints.x);
        int j1 = int(aJoints.y);
        int j2 = int(aJoints.z);
        int j3 = int(aJoints.w);
        mat4 skin = jointMat(j0) * aWeights.x + jointMat(j1) * aWeights.y
                  + jointMat(j2) * aWeights.z + jointMat(j3) * aWeights.w;
        pLocal = skin * pLocal;
        nLocal = mat3(skin) * nLocal;
    }

    vec4 wp4 = uModel * pLocal;
    vec3 wp = wp4.xyz;                     // Blender world (Z up)
    vec3 wn = mat3(uModel) * nLocal;

    if (uMode == 1) {
        // grass wind sway (spec 7.1)
        float sway = aUV1.x;
        float phase = aUV1.y;
        float w1 = sin(TAU * (uTime / 4.0) + phase * TAU + 0.45 * wp.x + 0.18 * wp.y);
        float w2 = sin(TAU * (uTime / 8.0) + phase * TAU + 0.27 * wp.x - 0.40 * wp.y);
        float disp = pow(sway, 1.6) * 0.17 * (0.62 * w1 + 0.38 * w2 + 0.16);
        if (uGrassGust > 0.001) disp *= (1.0 + uGrassGust);
        vec2 wdir = uGrassWindDir;
        wp += vec3(wdir.x * disp, wdir.y * disp, -0.20 * disp);
    } else if (uMode == 2) {
        // river waves (spec 7.2)
        float s_arc = aUV0.y * 4.0;
        float s_off = aUV0.x * 4.0;
        float dz = 0.035 * sin(TAU * (s_arc / 7.0 - uTime / 4.0))
                 + 0.022 * sin(TAU * (s_off / 3.2 + s_arc / 2.8 - uTime / 2.0))
                 + 0.012 * sin(TAU * (s_arc / 1.6 + s_off / 1.4 - uTime / 2.0));
        wp.z += dz;
    }

    vWorld = wp;
    vNormal = wn;
    // albedo comes from vertex color only when the mesh has COLOR_0 (textured meshes multiply uTex later)
    vColor = (uUseVColor == 1) ? aColor : vec4(1.0);
    vUV0 = aUV0;
    vUV1 = aUV1;
    gl_Position = uViewProj * vec4(wp, 1.0);
}
)";

static const char* kMainFS = R"(#version 450 core
in vec3 vWorld;
in vec3 vNormal;
in vec4 vColor;
in vec2 vUV0;
in vec2 vUV1;

uniform int uMode;
uniform float uTime;
uniform int uGrassCharCount;
uniform vec4 uGrassCharSpots[24];
uniform sampler2D uTex;
uniform int uUseTex;
uniform vec3 uSealColor;
uniform float uSealIntensity;
uniform vec3 uCamPos;
uniform vec3 uFogColor;
uniform float uFogDensity;
uniform float uRough;
uniform int uAlphaMode;       // 0 opaque, 1 mask (discard), 2 blend (transparent pass)
uniform float uOverlayAlpha;  // per-overlay-node opacity factor (M1c)
uniform vec3 uTint;           // per-item / per-actor tint (M1c)
uniform vec3 uEmissive;       // per-item / per-actor additive emission (M1c)

// lighting
uniform vec3 uSunDir;        // toward the sun
uniform vec3 uSunColor;      // sun radiance (HDR)
uniform vec3 uSkyColor;      // hemisphere ambient (up)
uniform vec3 uGroundColor;   // hemisphere ambient (down)

// shadows
uniform sampler2D uShadowMap;
uniform mat4 uShadowVP;
uniform int uShadowOn;

// fire / indoor point lights (M1c: up to 16)
uniform int uLightCount;
uniform vec3 uLightPos[16];
uniform vec3 uLightColor[16];
uniform float uLightRadius[16];

out vec4 fragColor;   // linear HDR (tone-mapped later in PostFX)

float shadowFactor(vec3 worldPos, vec3 N)
{
    vec3 p = worldPos + N * 0.30;                      // normal offset to avoid acne
    vec4 ls = uShadowVP * vec4(p, 1.0);
    vec3 proj = ls.xyz / ls.w * 0.5 + 0.5;
    if (proj.z > 1.0 || proj.x < 0.0 || proj.x > 1.0 || proj.y < 0.0 || proj.y > 1.0)
        return 1.0;
    // fade shadows to lit near the border of the shadow frustum (no visible seam)
    float edge = min(min(proj.x, 1.0 - proj.x), min(proj.y, 1.0 - proj.y));
    float edgeFade = smoothstep(0.0, 0.06, edge);
    vec2 texel = 1.0 / vec2(textureSize(uShadowMap, 0));
    float bias = 0.0024;
    float sum = 0.0;
    for (int x = -2; x <= 2; ++x) {
        for (int y = -2; y <= 2; ++y) {
            float d = texture(uShadowMap, proj.xy + vec2(float(x), float(y)) * texel).r;
            sum += (proj.z - bias > d) ? 0.0 : 1.0;
        }
    }
    return mix(1.0, sum / 25.0, edgeFade);
}

vec3 shade(vec3 albedo, vec3 N, vec3 worldPos, float rough)
{
    N = normalize(N);
    vec3 V = normalize(uCamPos - worldPos);
    vec3 L = normalize(uSunDir);
    float ndl = max(dot(N, L), 0.0);
    float shadow = (uShadowOn == 1) ? shadowFactor(worldPos, N) : 1.0;

    float hemiT = 0.5 + 0.5 * N.z;
    vec3 ambient = mix(uGroundColor, uSkyColor, hemiT);
    vec3 direct = uSunColor * ndl * shadow;

    // Blinn-Phong specular: strong on water (rough 0.12), subtle on stone / wood
    vec3 H = normalize(V + L);
    float r = clamp(rough, 0.0, 1.0);
    float gloss = mix(140.0, 6.0, r);
    float specAmount = mix(0.75, 0.03, r);
    float spec = pow(max(dot(N, H), 0.0), gloss) * specAmount * ndl * shadow;

    // warm point lights (braziers / beacon flame)
    vec3 pointLight = vec3(0.0);
    vec3 pointSpec = vec3(0.0);
    for (int i = 0; i < uLightCount; ++i) {
        vec3 d = uLightPos[i] - worldPos;
        float dist = length(d);
        float att = clamp(1.0 - dist / max(uLightRadius[i], 0.01), 0.0, 1.0);
        att *= att;
        if (att <= 0.0) continue;
        vec3 Lp = d / max(dist, 0.001);
        float nlp = max(dot(N, Lp), 0.0);
        pointLight += uLightColor[i] * (nlp * att);
        vec3 Hp = normalize(V + Lp);
        pointSpec += uLightColor[i] * pow(max(dot(N, Hp), 0.0), 48.0) * att * 0.22;
    }

    return albedo * (ambient + direct + pointLight) + uSunColor * spec + pointSpec;
}

void main()
{
    vec3 albedo = vColor.rgb;               // linear vertex color
    vec3 N = normalize(vNormal);
    if (!gl_FrontFacing) N = -N;
    vec3 color;
    float texAlpha = 1.0;                    // only sampled in the lit path (MASK/BLEND cutout uses it)

    if (uMode == 2) {
        // ---- river water: two scrolling detail layers + foam ----
        vec2 uv1 = vUV0 + vec2(0.0, -1.0 * uTime / 4.0);
        mat2 rot = mat2(cos(0.2094), -sin(0.2094), sin(0.2094), cos(0.2094));
        vec2 uv2 = rot * (vUV0 * 1.73) + vec2(0.13, -1.5 * uTime / 4.0 * 1.73);
        float d1 = dot(texture(uTex, uv1).rgb, vec3(0.3333));
        float d2 = dot(texture(uTex, uv2).rgb, vec3(0.3333));
        float detail = mix(d1, d2, 0.45);
        vec3 base = vColor.rgb * (0.62 + 0.52 * detail);
        float foam = smoothstep(0.72, 0.94, d2) * vUV1.y;
        albedo = mix(base, vec3(0.82, 0.93, 0.96), foam * 0.60);

        vec3 flatN = vec3(0.0, 0.0, 1.0);
        vec3 waterCol = shade(albedo, flatN, vWorld, 0.12);
        // soft sky fresnel so the river picks up the sky colour
        vec3 V = normalize(uCamPos - vWorld);
        float fres = pow(1.0 - max(V.z, 0.0), 4.0) * 0.30;
        waterCol = mix(waterCol, uSkyColor * 1.3, fres);
        color = waterCol;
    } else if (uMode == 1) {
        // ---- grass: linear detail texture * linear vertex color ----
        vec3 tex = texture(uTex, vUV0).rgb;
        albedo = tex * vColor.rgb;
        N = normalize(N * 0.45 + vec3(0.0, 0.0, 0.75));
        color = shade(albedo, N, vWorld, 0.88);
        if (uGrassCharCount > 0) {
            float charAmt = 0.0;
            float emberAmt = 0.0;
            for (int ci = 0; ci < 24; ++ci) {
                if (ci >= uGrassCharCount) break;
                vec4 cs = uGrassCharSpots[ci];
                float d = length(vWorld.xy - cs.xy);
                float r = max(cs.z, 0.05);
                float fall = 1.0 - smoothstep(r * 0.45, r, d);
                if (cs.w > 1.5) emberAmt = max(emberAmt, fall);
                else charAmt = max(charAmt, fall);
            }
            color = mix(color, color * vec3(0.16, 0.13, 0.12), charAmt * 0.9);
            color += vec3(0.85, 0.28, 0.04) * emberAmt * (0.45 + 0.35 * sin(uTime * 9.0 + vWorld.x * 3.0));
        }
    } else if (uMode == 3) {
        // ---- seal: engine-driven emission (glb has Emission Strength = 0) ----
        color = shade(albedo, N, vWorld, 0.9) * 0.55 + uSealColor * uSealIntensity;
    } else {
        if (uUseTex == 1) {
            vec4 texel = texture(uTex, vUV0);    // sRGB texture decoded to linear by GL
            albedo *= texel.rgb;
            texAlpha = texel.a;
        }
        color = shade(albedo, N, vWorld, uRough);
    }

    // per-item / per-actor tint + additive emission (M1c)
    color = color * uTint + uEmissive;

    // gentle distance fog (HDR, tonemapped later; density is a per-scene preset)
    float dist = length(uCamPos - vWorld);
    float fog = 1.0 - exp(-dist * uFogDensity);
    color = mix(color, uFogColor, clamp(fog, 0.0, 0.55));

    float outAlpha = 1.0;
    if (uAlphaMode == 1) {
        if (vColor.a * texAlpha * uOverlayAlpha < 0.5) discard;
    } else if (uAlphaMode == 2) {
        outAlpha = clamp(vColor.a * texAlpha * uOverlayAlpha, 0.0, 1.0);
    }
    fragColor = vec4(color, outAlpha);
}
)";

// ---- sky: gradient + sun disc & glow, reconstructed from the view-projection ----
static const char* kSkyVS = R"(#version 450 core
out vec2 vNdc;
void main()
{
    vec2 p = vec2(float((gl_VertexID << 1) & 2), float(gl_VertexID & 2));
    vNdc = p * 2.0 - 1.0;
    gl_Position = vec4(vNdc, 0.0, 1.0);
}
)";

static const char* kSkyFS = R"(#version 450 core
in vec2 vNdc;
out vec4 fragColor;

uniform mat4 uInvViewProj;
uniform vec3 uSunDir;
uniform vec3 uSunColor;
uniform vec3 uSkyTop;
uniform vec3 uSkyHorizon;

void main()
{
    vec4 fn = uInvViewProj * vec4(vNdc, 1.0, 1.0);
    vec4 nn = uInvViewProj * vec4(vNdc, -1.0, 1.0);
    vec3 dir = normalize(fn.xyz / fn.w - nn.xyz / nn.w);

    float h = max(dir.z, 0.0);
    vec3 sky = mix(uSkyHorizon, uSkyTop, pow(smoothstep(0.0, 0.85, h), 0.60));

    float sd = max(dot(dir, normalize(uSunDir)), 0.0);
    vec3 glow = uSunColor * (pow(sd, 1400.0) * 7.0 + pow(sd, 64.0) * 0.55 + pow(sd, 6.0) * 0.14);

    vec3 below = uSkyHorizon * 0.55;
    vec3 col = mix(below, sky, smoothstep(-0.06, 0.015, dir.z));
    col += glow * smoothstep(-0.10, 0.0, dir.z);
    fragColor = vec4(col, 1.0);
}
)";

// ---- shadow depth pass ----
static const char* kShadowVS = R"(#version 450 core
layout(location = 0) in vec3 aPos;
layout(location = 5) in vec4 aJoints;
layout(location = 6) in vec4 aWeights;
uniform mat4 uModel;
uniform mat4 uLightVP;
uniform int uSkinned;
uniform samplerBuffer uJointMat;
mat4 jointMat(int idx)
{
    return mat4(texelFetch(uJointMat, idx * 4 + 0), texelFetch(uJointMat, idx * 4 + 1),
                texelFetch(uJointMat, idx * 4 + 2), texelFetch(uJointMat, idx * 4 + 3));
}
void main()
{
    vec4 pLocal = vec4(aPos, 1.0);
    if (uSkinned == 1) {
        mat4 skin = jointMat(int(aJoints.x)) * aWeights.x + jointMat(int(aJoints.y)) * aWeights.y
                  + jointMat(int(aJoints.z)) * aWeights.z + jointMat(int(aJoints.w)) * aWeights.w;
        pLocal = skin * pLocal;
    }
    gl_Position = uLightVP * uModel * pLocal;
}
)";

static const char* kShadowFS = R"(#version 450 core
void main() {}
)";

// ---- additive fire glow sprites (point sprites) ----
static const char* kGlowVS = R"(#version 450 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec3 aColor;
layout(location = 2) in float aSize;
uniform mat4 uViewProj;
uniform float uPxPerMeter;
out vec3 vColor;
void main()
{
    vec4 c = uViewProj * vec4(aPos, 1.0);
    gl_Position = c;
    gl_PointSize = clamp(aSize * uPxPerMeter / max(c.w, 0.5), 2.0, 512.0);
    vColor = aColor;
}
)";

static const char* kGlowFS = R"(#version 450 core
in vec3 vColor;
out vec4 fragColor;
void main()
{
    vec2 p = gl_PointCoord * 2.0 - 1.0;
    float r2 = dot(p, p);
    if (r2 > 1.0) discard;
    float a = exp(-r2 * 5.0) * (1.0 - r2);
    fragColor = vec4(vColor * a, 1.0);
}
)";

// ---- world-space textured VFX billboards / beams (2D texture array) ----
static const char* kVfxVS = R"(#version 450 core
layout(location = 0) in vec3 aPos;
layout(location = 1) in vec2 aUV;
layout(location = 2) in vec4 aColor;
layout(location = 3) in float aLayer;
uniform mat4 uViewProj;
out vec2 vUV;
out vec4 vColor;
out float vLayer;
void main()
{
    gl_Position = uViewProj * vec4(aPos, 1.0);
    vUV = aUV;
    vColor = aColor;
    vLayer = aLayer;
}
)";

static const char* kVfxFS = R"(#version 450 core
in vec2 vUV;
in vec4 vColor;
in float vLayer;
uniform sampler2DArray uTexArray;
out vec4 fragColor;
void main()
{
    vec4 t = texture(uTexArray, vec3(vUV, floor(vLayer + 0.5)));
    float a = t.a * vColor.a;
    if (a < 0.002) discard;
    vec3 c = t.rgb * vColor.rgb;
    fragColor = vec4(c * a, a);   // premultiplied：加法 (ONE, ONE) / alpha (ONE, 1-SRC_ALPHA) 共用
}
)";

static const int kVfxTexSize = 256;   // 资源/特效/*.png 均为 256x256
static const char* kVfxTexFiles[game::kVfxTexCount] = {
    "tex_fx_glow_dot.png",      // Glow
    "tex_fx_star_burst.png",    // Star
    "tex_fx_star_four.png",     // StarFour
    "tex_fx_sparkle_soft.png",  // Sparkle
    "tex_fx_ring_double.png",   // Ring
    "tex_fx_ring_soft.png",     // RingSoft
    "tex_fx_smoke_puff_a.png",  // Smoke
    "tex_fx_smoke_puff_wisp.png", // SmokeWisp
    "tex_fx_fire_burst_a.png",  // FireBurst
    "tex_fx_flame_lick_a.png",  // Flame
    "tex_fx_twirl.png",         // Twirl
    "tex_fx_flash_burst.png",   // Flash
    "tex_fx_slash_a.png",       // Slash
    "tex_fx_flare_streak.png",  // Streak
    "tex_fx_lightning_beam.png",// LightningBeam
    "tex_fx_lightning_vine.png",// LightningVine
    "tex_fx_lightning_a.png",   // LightningBall
    "tex_fx_fire_burst_b.png",  // FireJet
    "tex_fx_smoke_ring.png",    // SmokeRing
    "tex_fx_star_sparkle.png",  // StarSparkle
    "tex_fx_drop.png",          // Drop
    "tex_fx_bubble.png",        // Bubble
    "tex_fx_leaf.png",          // Leaf
    "tex_fx_spiral.png",        // Spiral
    "tex_fx_slash_b.png",       // SlashB
    "tex_fx_slash_c.png",       // SlashC
    "tex_fx_flame_lick_b.png",  // FlameB
    "tex_fx_smoke_puff_b.png",  // SmokeB
};

// ---------------------------------------------------------------------------
// Small GL helpers
// ---------------------------------------------------------------------------
static GLuint compileShader(GLenum type, const char* src)
{
    GLuint s = glCreateShader(type);
    glShaderSource(s, 1, &src, nullptr);
    glCompileShader(s);
    GLint ok = 0;
    glGetShaderiv(s, GL_COMPILE_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetShaderInfoLog(s, sizeof(log), nullptr, log);
        std::fprintf(stderr, "[shader] compile error: %s\n", log);
        glDeleteShader(s);
        return 0;
    }
    return s;
}

static GLuint linkProgram(const char* vs, const char* fs, std::string& err)
{
    GLuint v = compileShader(GL_VERTEX_SHADER, vs);
    GLuint f = compileShader(GL_FRAGMENT_SHADER, fs);
    if (!v || !f) { err = "shader compilation failed"; return 0; }
    GLuint p = glCreateProgram();
    glAttachShader(p, v);
    glAttachShader(p, f);
    glLinkProgram(p);
    GLint ok = 0;
    glGetProgramiv(p, GL_LINK_STATUS, &ok);
    if (!ok) {
        char log[2048];
        glGetProgramInfoLog(p, sizeof(log), nullptr, log);
        err = std::string("program link failed: ") + log;
        p = 0;
    }
    glDeleteShader(v);
    glDeleteShader(f);
    return p;
}

static const cgltf_accessor* findAttr(const cgltf_primitive* prim, cgltf_attribute_type type, int index)
{
    for (cgltf_size i = 0; i < prim->attributes_count; ++i) {
        const cgltf_attribute& a = prim->attributes[i];
        if (a.type == type && a.index == index) return a.data;
    }
    return nullptr;
}

static GLuint createTextureFromEmbedded(const cgltf_data* data)
{
    if (data->images_count == 0) return 0;
    const cgltf_image* img = &data->images[0];
    if (!img->buffer_view) return 0;
    const unsigned char* bytes = (const unsigned char*)cgltf_buffer_view_data(img->buffer_view);
    if (!bytes) return 0;

    int w = 0, h = 0, comp = 0;
    stbi_uc* pixels = stbi_load_from_memory(bytes, (int)img->buffer_view->size, &w, &h, &comp, 4);
    if (!pixels) return 0;

    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, w, h, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_REPEAT);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_REPEAT);
    stbi_image_free(pixels);
    glBindTexture(GL_TEXTURE_2D, 0);
    std::printf("             embedded texture: %dx%d (%d ch)\n", w, h, comp);
    return tex;
}

static Kind kindFromMaterial(const char* matName)
{
    if (!matName) return Kind::Lit;
    if (std::strcmp(matName, "M_Grass") == 0) return Kind::Grass;
    if (std::strcmp(matName, "M_Water") == 0) return Kind::Water;
    if (std::strcmp(matName, "M_Seal") == 0) return Kind::Seal;
    return Kind::Lit;
}

static bool startsWith(const std::string& s, const char* prefix)
{
    return s.rfind(prefix, 0) == 0;
}

static bool endsWith(const std::string& s, const char* suffix)
{
    const size_t n = std::strlen(suffix);
    return s.size() >= n && s.compare(s.size() - n, n, suffix) == 0;
}

static float srgbChannelToLinear(float c)
{
    return c <= 0.04045f ? c / 12.92f : std::pow((c + 0.055f) / 1.055f, 2.4f);
}

static bool parseHexColorLinear(const std::string& hex, glm::vec3& out)
{
    if (hex.size() != 7 || hex[0] != '#') return false;
    auto nibble = [](char c) -> int {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    };
    int v[6];
    for (int i = 0; i < 6; ++i) {
        v[i] = nibble(hex[static_cast<size_t>(i + 1)]);
        if (v[i] < 0) return false;
    }
    out.r = srgbChannelToLinear(static_cast<float>(v[0] * 16 + v[1]) / 255.0f);
    out.g = srgbChannelToLinear(static_cast<float>(v[2] * 16 + v[3]) / 255.0f);
    out.b = srgbChannelToLinear(static_cast<float>(v[4] * 16 + v[5]) / 255.0f);
    return true;
}

struct ParsedExtras {
    glm::vec3 size{0.0f};
    bool hasSize = false;
    glm::vec3 color{0.0f};
    bool hasColor = false;
    float intensity = 0.0f;
    float radius = 0.0f;
};

static ParsedExtras parseNodeExtras(const cgltf_node* node)
{
    ParsedExtras out;
    if (!node || !node->extras.data || node->extras.data[0] == '\0') return out;
    game::json::Value ex;
    std::string jerr;
    if (!game::json::parse(node->extras.data, ex, jerr) || !ex.isObject()) return out;
    if (const game::json::Value* size = ex.find("size")) {
        if (size->isArray() && size->array.size() == 3 && size->array[0].isNumber() &&
            size->array[1].isNumber() && size->array[2].isNumber()) {
            out.size = glm::vec3(static_cast<float>(size->array[0].number),
                                 static_cast<float>(size->array[1].number),
                                 static_cast<float>(size->array[2].number));
            out.hasSize = true;
        }
    }
    if (const game::json::Value* color = ex.find("color")) {
        if (color->isString() && parseHexColorLinear(color->string, out.color)) out.hasColor = true;
    }
    if (const game::json::Value* intensity = ex.find("intensity")) {
        if (intensity->isNumber()) out.intensity = static_cast<float>(intensity->number);
    }
    if (const game::json::Value* radius = ex.find("radius")) {
        if (radius->isNumber()) out.radius = static_cast<float>(radius->number);
    }
    return out;
}

static AlphaMode alphaModeFromMaterial(const cgltf_material* mat)
{
    if (!mat) return AlphaMode::Opaque;
    if (mat->alpha_mode == cgltf_alpha_mode_blend) return AlphaMode::Blend;
    if (mat->alpha_mode == cgltf_alpha_mode_mask) return AlphaMode::Mask;
    return AlphaMode::Opaque;
}

// glTF material baseColorFactor (linear RGB). cgltf fills the default 1.0 when the material leaves it
// unset, which keeps every asset that relies on COLOR_0 vertex colours (frozen ThreeTowers exports) unchanged.
static glm::vec3 baseColorFromMaterial(const cgltf_material* mat)
{
    if (!mat || !mat->has_pbr_metallic_roughness) return glm::vec3(1.0f);
    const cgltf_pbr_metallic_roughness& pbr = mat->pbr_metallic_roughness;
    return glm::vec3(pbr.base_color_factor[0], pbr.base_color_factor[1], pbr.base_color_factor[2]);
}

// Index of the embedded image referenced as baseColorTexture by a material (-1 when untinted / untextured).
static int baseColorImageIndex(const cgltf_data* data, const cgltf_material* mat)
{
    if (!data || !mat || !mat->has_pbr_metallic_roughness) return -1;
    const cgltf_texture_view& tv = mat->pbr_metallic_roughness.base_color_texture;
    if (!tv.texture) return -1;
    const cgltf_texture* tex = tv.texture;
    if (!tex->image) return -1;
    const ptrdiff_t idx = tex->image - data->images;
    if (idx < 0 || static_cast<cgltf_size>(idx) >= data->images_count) return -1;
    return static_cast<int>(idx);
}

// Multi-image embedded textures packed into one atlas (VRoid characters ship 15 small 512px maps).
// The largest image defines the square cell; every image is placed at the top-left of its cell and
// edge-clamped across the rest of the cell so mipmaps never bleed into a neighbour.
struct EmbeddedAtlas {
    GLuint texture = 0;
    int size = 0;
    std::vector<glm::ivec4> rects;   // per image: x, y, w, h in pixels (origin = top-left, v down)
};

static EmbeddedAtlas createAtlasFromEmbedded(const cgltf_data* data)
{
    EmbeddedAtlas atlas;
    if (!data || data->images_count <= 1) return atlas;
    const size_t n = static_cast<size_t>(data->images_count);
    std::vector<std::vector<unsigned char>> pixels(n);
    std::vector<int> pw(n, 0), ph(n, 0);
    int cell = 0;
    for (size_t i = 0; i < n; ++i) {
        const cgltf_image* img = &data->images[i];
        if (!img->buffer_view) return EmbeddedAtlas{};
        const unsigned char* bytes = (const unsigned char*)cgltf_buffer_view_data(img->buffer_view);
        if (!bytes) return EmbeddedAtlas{};
        int w = 0, h = 0, comp = 0;
        stbi_uc* px = stbi_load_from_memory(bytes, (int)img->buffer_view->size, &w, &h, &comp, 4);
        if (!px) return EmbeddedAtlas{};
        pixels[i].assign(px, px + (size_t)w * (size_t)h * 4);
        stbi_image_free(px);
        pw[i] = w;
        ph[i] = h;
        cell = std::max(cell, std::max(w, h));
    }
    if (cell <= 0) return EmbeddedAtlas{};
    // 4-pixel alignment keeps power-of-two layouts (512 -> grid 4 -> 2048).
    cell = (cell + 3) & ~3;
    int grid = 1;
    while (grid * grid < (int)n) ++grid;
    const int size = cell * grid;
    std::vector<unsigned char> packed((size_t)size * (size_t)size * 4, 0);
    atlas.rects.assign(n, glm::ivec4(0));
    for (size_t i = 0; i < n; ++i) {
        const int cx = (int)(i % (size_t)grid) * cell;
        const int cy = (int)(i / (size_t)grid) * cell;
        const int w = pw[i], h = ph[i];
        atlas.rects[i] = glm::ivec4(cx, cy, w, h);
        const unsigned char* src = pixels[i].data();
        for (int y = 0; y < cell; ++y) {
            const int sy = std::min(y, h - 1);
            unsigned char* row = &packed[((size_t)(cy + y) * (size_t)size + (size_t)cx) * 4];
            for (int x = 0; x < cell; ++x) {
                const int sx = std::min(x, w - 1);
                const unsigned char* s = src + ((size_t)sy * (size_t)w + (size_t)sx) * 4;
                row[x * 4 + 0] = s[0];
                row[x * 4 + 1] = s[1];
                row[x * 4 + 2] = s[2];
                row[x * 4 + 3] = s[3];
            }
        }
    }
    GLuint tex = 0;
    glGenTextures(1, &tex);
    glBindTexture(GL_TEXTURE_2D, tex);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, size, size, 0, GL_RGBA, GL_UNSIGNED_BYTE, packed.data());
    glGenerateMipmap(GL_TEXTURE_2D);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    // Dense 512px maps only need mip levels down to 64px; capping the chain stops cell bleed.
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAX_LEVEL, 5);
    glBindTexture(GL_TEXTURE_2D, 0);
    atlas.texture = tex;
    atlas.size = size;
    std::printf("             embedded texture atlas: %zu images, cell %d, %dx%d\n", n, cell, size, size);
    return atlas;
}

// Remaps primitive UVs from (0..1 over the source image) into its atlas cell.
static void remapUvToAtlas(std::vector<Vertex>& verts, const glm::ivec4& rect, int atlasSize)
{
    if (atlasSize <= 0 || rect.z <= 0 || rect.w <= 0) return;
    const float inv = 1.0f / static_cast<float>(atlasSize);
    const float u0 = static_cast<float>(rect.x) * inv;
    const float v0 = static_cast<float>(rect.y) * inv;
    const float su = static_cast<float>(rect.z) * inv;
    const float sv = static_cast<float>(rect.w) * inv;
    for (Vertex& v : verts) {
        v.uv0.x = u0 + v.uv0.x * su;
        v.uv0.y = v0 + v.uv0.y * sv;
    }
}

static bool hasTranslucentAlpha(const std::vector<Vertex>& verts)
{
    for (const Vertex& v : verts)
        if (v.color.a < 0.999f) return true;
    return false;
}

static glm::mat4 pivotRotation(glm::vec3 pivot, const glm::mat4& rot)
{
    return glm::translate(glm::mat4(1.0f), pivot) * rot *
           glm::translate(glm::mat4(1.0f), -pivot);
}

struct GlowVert {
    glm::vec3 pos;
    glm::vec3 color;
    float size;
};

struct VfxVert {
    glm::vec3 pos;
    glm::vec2 uv;
    glm::vec4 color;
    float layer;
};

// ---------------------------------------------------------------------------
// Shared glTF mesh extraction / GPU upload (static glb nodes and skinned meshes)
// ---------------------------------------------------------------------------

// Reads POSITION / NORMAL / COLOR_0 / TEXCOORD_0 / TEXCOORD_1 + indices of one primitive into
// the interleaved Vertex layout. Returns false when there is nothing to draw.
static bool extractPrimitive(const cgltf_primitive* prim, std::vector<Vertex>& verts,
                             std::vector<uint32_t>& indices, bool& hasColor)
{
    const cgltf_accessor* aPos = findAttr(prim, cgltf_attribute_type_position, 0);
    if (!aPos) return false;
    const cgltf_accessor* aNormal = findAttr(prim, cgltf_attribute_type_normal, 0);
    const cgltf_accessor* aColor = findAttr(prim, cgltf_attribute_type_color, 0);
    const cgltf_accessor* aUV0 = findAttr(prim, cgltf_attribute_type_texcoord, 0);
    const cgltf_accessor* aUV1 = findAttr(prim, cgltf_attribute_type_texcoord, 1);
    hasColor = aColor != nullptr;

    const cgltf_size vcount = aPos->count;
    verts.assign(vcount, Vertex{});
    for (cgltf_size vi = 0; vi < vcount; ++vi) {
        Vertex& v = verts[vi];
        cgltf_accessor_read_float(aPos, vi, &v.pos.x, 3);
        if (aNormal) cgltf_accessor_read_float(aNormal, vi, &v.normal.x, 3);
        else v.normal = glm::vec3(0, 0, 1);
        v.color = glm::vec4(1.0f);
        if (aColor) {
            float c4[4] = {1, 1, 1, 1};
            cgltf_accessor_read_float(aColor, vi, c4, 4);
            v.color = glm::vec4(c4[0], c4[1], c4[2], c4[3]);
        }
        v.uv0 = glm::vec2(0.0f);
        if (aUV0) cgltf_accessor_read_float(aUV0, vi, &v.uv0.x, 2);
        v.uv1 = glm::vec2(0.0f);
        if (aUV1) cgltf_accessor_read_float(aUV1, vi, &v.uv1.x, 2);
    }

    if (prim->indices) {
        indices.resize(prim->indices->count);
        for (cgltf_size ii = 0; ii < prim->indices->count; ++ii)
            indices[ii] = (uint32_t)cgltf_accessor_read_index(prim->indices, ii);
    } else {
        indices.resize(vcount);
        for (cgltf_size ii = 0; ii < vcount; ++ii) indices[ii] = (uint32_t)ii;
    }
    return !indices.empty();
}

static GLuint makeBuffer(GLenum target, const void* data, size_t bytes, std::vector<GLuint>& owned)
{
    GLuint b = 0;
    glGenBuffers(1, &b);
    glBindBuffer(target, b);
    glBufferData(target, (GLsizeiptr)bytes, data, GL_STATIC_DRAW);
    owned.push_back(b);
    return b;
}

// Creates a VAO with the interleaved Vertex buffer (locations 0-4) + index buffer.
static void buildInterleavedMesh(const std::vector<Vertex>& verts, const std::vector<uint32_t>& indices,
                                 DrawItem& item, std::vector<GLuint>& owned)
{
    if (!verts.empty()) {
        glm::vec3 boundsMin = verts.front().pos;
        glm::vec3 boundsMax = boundsMin;
        for (const Vertex& v : verts) {
            boundsMin = glm::min(boundsMin, v.pos);
            boundsMax = glm::max(boundsMax, v.pos);
        }
        item.boundsCenter = (boundsMin + boundsMax) * 0.5f;
    }

    glGenVertexArrays(1, &item.vao);
    glBindVertexArray(item.vao);
    item.vbo = makeBuffer(GL_ARRAY_BUFFER, verts.data(), verts.size() * sizeof(Vertex), owned);
    const GLsizei stride = (GLsizei)sizeof(Vertex);
    constexpr size_t offsets[5] = {offsetof(Vertex, pos), offsetof(Vertex, normal), offsetof(Vertex, color),
                                  offsetof(Vertex, uv0), offsetof(Vertex, uv1)};
    const int comps[5] = {3, 3, 4, 2, 2};
    for (int i = 0; i < 5; ++i) {
        glEnableVertexAttribArray(i);
        glVertexAttribPointer(i, comps[i], GL_FLOAT, GL_FALSE, stride, (void*)offsets[i]);
    }
    item.ebo = makeBuffer(GL_ELEMENT_ARRAY_BUFFER, indices.data(), indices.size() * sizeof(uint32_t), owned);
    glBindVertexArray(0);
    item.indexCount = (GLsizei)indices.size();
}

// Adds the JOINTS_0 / WEIGHTS_0 buffer (locations 5-6) to an existing interleaved VAO.
static void addSkinBuffer(GLuint vao, const std::vector<SkinVertex>& skin, std::vector<GLuint>& owned)
{
    glBindVertexArray(vao);
    GLuint b = makeBuffer(GL_ARRAY_BUFFER, skin.data(), skin.size() * sizeof(SkinVertex), owned);
    glEnableVertexAttribArray(5);
    glVertexAttribPointer(5, 4, GL_FLOAT, GL_FALSE, sizeof(SkinVertex), (void*)offsetof(SkinVertex, joints));
    glEnableVertexAttribArray(6);
    glVertexAttribPointer(6, 4, GL_FLOAT, GL_FALSE, sizeof(SkinVertex), (void*)offsetof(SkinVertex, weights));
    glBindVertexArray(0);
}

// Node / asset classification resolved once at load time (no per-frame string compares).
static ItemTag tagForAsset(const std::string& assetId)
{
    if (assetId == "terrain") return ItemTag::Terrain;
    if (assetId == "grass") return ItemTag::Grass;
    if (assetId == "river") return ItemTag::River;
    return ItemTag::Static;
}

static void overlayOwnerFor(const std::string& assetId, OverlayOf& owner, int& index)
{
    owner = OverlayOf::None;
    index = 0;
    if (assetId == "windmill") { owner = OverlayOf::Building; index = 0; }
    else if (assetId == "watermill") { owner = OverlayOf::Building; index = 1; }
    else if (assetId == "beacon") { owner = OverlayOf::Building; index = 2; }
    else if (assetId == "windwatch") { owner = OverlayOf::Fortress; index = 0; }
    else if (assetId == "tidegate") { owner = OverlayOf::Fortress; index = 1; }
    else if (assetId == "emberhold") { owner = OverlayOf::Fortress; index = 2; }
}

static PartKind partKindFor(const std::string& nodeName)
{
    if (nodeName == "PART_Blades") return PartKind::Blades;
    if (nodeName == "PART_Wheel") return PartKind::Wheel;
    if (nodeName == "PART_Sluice") return PartKind::Sluice;
    if (nodeName == "PART_Vane") return PartKind::Vane;
    if (nodeName == "PART_Bridge") return PartKind::Bridge;
    if (nodeName == "PART_Fuel") return PartKind::Fuel;
    return PartKind::None;
}

static float roughFor(const DrawItem& it)
{
    if (it.tag == ItemTag::Terrain) return 0.95f;
    if (it.tag == ItemTag::Character) return 0.62f;
    if (it.kind == Kind::Seal || it.isSeal) return 0.90f;
    return 0.88f;
}

// Visibility + model matrix for one item (shared by the shadow, lit and transparent passes).
// overlayAlpha receives the per-node OVERLAY_* opacity factor (1 by default).
static bool resolveItem(const Scene& scene, const DrawItem& it, const FrameState& st, glm::mat4& model,
                        float& overlayAlpha)
{
    overlayAlpha = 1.0f;
    // ---- scene group filter (outdoor = 0, indoor 1..6; player skin = -1 always) ----
    if (it.skinIndex < 0) {
        if (it.sceneGroup != st.activeSceneGroup) return false;
    } else {
        const SkinnedInstance& in = scene.skins[it.skinIndex];
        if (in.sceneGroup >= 0 && in.sceneGroup != st.activeSceneGroup) return false;
        if (!in.visible) return false;
    }

    // ---- per-overlay-node opacity control (M1c: hide / fade modern OVERLAY_* nodes) ----
    if (it.overlayNode >= 0 && static_cast<size_t>(it.overlayNode) < st.overlayAlpha.size()) {
        const float a = std::clamp(st.overlayAlpha[static_cast<size_t>(it.overlayNode)], 0.0f, 1.0f);
        if (a <= 0.0005f) return false;
        overlayAlpha = a;
    }

    // M2: per-asset / per-node visibility + opacity override (Shade variants etc.)
    bool hasPlaceOverride = false;
    glm::vec3 placeOverride(0.0f);
    float yawOverride = 0.0f;
    for (const ItemVisual& iv : st.itemVisuals) {
        if (iv.assetId != it.assetId) continue;
        if (!iv.nodeName.empty() && iv.nodeName != it.nodeName) continue;
        if (!iv.visible || iv.alpha <= 0.0005f) return false;
        overlayAlpha = std::min(overlayAlpha, std::clamp(iv.alpha, 0.0f, 1.0f));
        if (iv.usePlace) {
            hasPlaceOverride = true;
            placeOverride = iv.place;
            yawOverride = iv.yaw;
        }
    }

    bool visible;
    switch (it.tag) {
        case ItemTag::Terrain:    visible = st.showTerrain;    break;
        case ItemTag::Grass:      visible = st.showGrass;      break;
        case ItemTag::River:      visible = st.showRiver;      break;
        case ItemTag::Character:  visible = st.showCharacter;  break;
        case ItemTag::Enemy:      visible = st.showEnemies;    break;
        case ItemTag::Npc:        visible = st.showBuildings;  break;
        default:                  visible = st.showBuildings;  break;
    }
    if (visible && it.overlayOf != OverlayOf::None) {
        switch (it.overlayOf) {
            case OverlayOf::Building: visible = !st.clean[it.overlayOwner];   break;
            case OverlayOf::Fortress: visible = st.corrupt[it.overlayOwner]; break;
            case OverlayOf::Enemy:
                // game actors: per-actor flag keyed by stable actor id; viewer preview: legacy array
                visible = (it.skinIndex >= 0) ? scene.skins[it.skinIndex].overlayVisible
                                              : st.enemyOverlay[it.overlayOwner];
                break;
            case OverlayOf::None:     break;
        }
    }
    // beacon: PART_Fuel is replaced by OVERLAY_Crystals_Brazier while corrupted
    if (visible && it.part == PartKind::Fuel) visible = st.clean[2];
    if (!visible) return false;

    model = it.baseModel;
    if (it.skinIndex >= 0) {
        const SkinnedInstance& in = scene.skins[it.skinIndex];
        // joint matrices already place vertices in glTF scene space; baseModel is the glTF->Blender conversion
        glm::mat4 root = glm::translate(glm::mat4(1.0f), in.place) *
                         glm::rotate(glm::mat4(1.0f), in.yaw, glm::vec3(0, 0, 1));
        // C1：仅当附加姿态非单位变换时应用（查看器 / --selftest 默认路径矩阵不变）。
        const bool hasPose = in.animPitch != 0.0f || in.animRoll != 0.0f ||
                             in.animOffset != glm::vec3(0.0f) || in.animScale != glm::vec3(1.0f);
        if (hasPose) {
            const glm::mat4 local =
                glm::translate(glm::mat4(1.0f), in.animOffset) *
                glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, in.animPivotZ)) *
                glm::rotate(glm::mat4(1.0f), in.animRoll, glm::vec3(0.0f, -1.0f, 0.0f)) *
                glm::rotate(glm::mat4(1.0f), in.animPitch, glm::vec3(1.0f, 0.0f, 0.0f)) *
                glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, -in.animPivotZ)) *
                glm::scale(glm::mat4(1.0f), in.animScale);
            root = root * local;
        }
        model = root * model;
        return true;
    }
    // M3: 静态 item 世界位姿覆盖（移动 Shade 等；围绕原 baseModel 平移点旋转）。
    if (hasPlaceOverride) {
        const glm::vec3 basePos(it.baseModel[3]);
        model = glm::translate(glm::mat4(1.0f), placeOverride) *
                glm::rotate(glm::mat4(1.0f), yawOverride, glm::vec3(0, 0, 1)) *
                glm::translate(glm::mat4(1.0f), -basePos) * model;
    }
    // PART_* pose delta (data-driven via parts.json; collision syncs separately).
    // G7：外景（group 0）也需要部件位姿——独立玩法道具包的宝箱盖 / 村民关节 / 梯田水面都在外景。
    // 查看器默认不下发任何 partPoses，因此 23 张 --selftest 截图不受影响。
    if (it.isPart) {
        for (const PartPose& pose : st.partPoses) {
            if (pose.node == it.nodeName) {
                model = pose.delta * model;
                break;
            }
        }
    }
    switch (it.part) {
        case PartKind::Blades:
            if (st.clean[0]) {
                glm::mat4 rot = glm::rotate(glm::mat4(1.0f), st.angleWindmill, glm::vec3(0, 1, 0));
                model = pivotRotation(it.pivot, rot) * model;
            }
            break;
        case PartKind::Wheel:
            if (st.clean[1]) {
                glm::mat4 rot = glm::rotate(glm::mat4(1.0f), st.angleWatermill, glm::vec3(1, 0, 0));
                model = pivotRotation(it.pivot, rot) * model;
            }
            break;
        case PartKind::Sluice:
            // 水车磨坊解放：闸板沿 +Z 提起 1.5m（闸板高 1.2 + 余量），泄流通水。
            if (st.clean[1]) model = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 1.5f)) * model;
            break;
        case PartKind::Vane: {
            glm::mat4 rot = glm::rotate(glm::mat4(1.0f), st.angleVane, glm::vec3(0, 0, 1));
            model = pivotRotation(it.pivot, rot) * model;
            break;
        }
        case PartKind::Bridge: {
            float lift = (st.tideLevel == 2) ? 0.40f : 0.0f;
            model = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, lift)) * model;
            break;
        }
        case PartKind::None:
        case PartKind::Fuel:
            break;
    }
    return true;
}

// Per-item / per-actor tint + emissive overrides (matched by node name, asset id or skin id).
static void resolveNodeStyle(const Scene& scene, const DrawItem& it, const FrameState& st, glm::vec3& tint,
                             glm::vec3& emissive)
{
    tint = glm::vec3(1.0f);
    emissive = glm::vec3(0.0f);
    for (const NodeTint& nt : st.nodeTints) {
        bool match = (nt.key == it.nodeName || nt.key == it.assetId);
        if (!match && it.skinIndex >= 0 && static_cast<size_t>(it.skinIndex) < scene.skins.size())
            match = (nt.key == scene.skins[static_cast<size_t>(it.skinIndex)].id);
        if (match) {
            tint = nt.tint;
            emissive = nt.emissive;
        }
    }
}

// ---------------------------------------------------------------------------
// Skinned character: animation sampling
// ---------------------------------------------------------------------------
static void applyChannel(const AnimChannel& c, float t, std::vector<glm::vec3>& T,
                         std::vector<glm::quat>& R, std::vector<glm::vec3>& S)
{
    const size_t n = c.times.size();
    if (n == 0 || c.comps <= 0) return;
    if (t < c.times.front()) t = c.times.front();
    if (t > c.times.back()) t = c.times.back();
    const int nc = c.comps;

    auto rawValue = [&](size_t key, int which /*0=in tangent, 1=value, 2=out tangent*/, int comp) -> float {
        if (c.interp == 2) return c.values[(key * 3 + (size_t)which) * (size_t)nc + (size_t)comp];
        return c.values[key * (size_t)nc + (size_t)comp];
    };

    float out[4] = {0.0f, 0.0f, 0.0f, 0.0f};

    if (n == 1) {
        for (int k = 0; k < nc; ++k) out[k] = rawValue(0, 1, k);
    } else if (c.interp == 1) {   // STEP
        size_t k = (size_t)(std::upper_bound(c.times.begin(), c.times.end(), t) - c.times.begin());
        k = (k == 0) ? 0 : k - 1;
        for (int kk = 0; kk < nc; ++kk) out[kk] = rawValue(k, 1, kk);
    } else if (c.interp == 2) {   // CUBICSPLINE (hermite)
        size_t k1 = (size_t)(std::upper_bound(c.times.begin(), c.times.end(), t) - c.times.begin());
        if (k1 >= n) k1 = n - 1;
        size_t k0 = (k1 == 0) ? 0 : k1 - 1;
        float dt = c.times[k1] - c.times[k0];
        float u = (dt > 1e-8f) ? (t - c.times[k0]) / dt : 0.0f;
        float u2 = u * u, u3 = u2 * u;
        float h00 = 2.0f * u3 - 3.0f * u2 + 1.0f, h10 = u3 - 2.0f * u2 + u;
        float h01 = -2.0f * u3 + 3.0f * u2, h11 = u3 - u2;
        for (int kk = 0; kk < nc; ++kk) {
            float v0 = rawValue(k0, 1, kk), b0 = rawValue(k0, 2, kk) * dt;
            float v1 = rawValue(k1, 1, kk), a1 = rawValue(k1, 0, kk) * dt;
            out[kk] = h00 * v0 + h10 * b0 + h01 * v1 + h11 * a1;
        }
    } else {                      // LINEAR
        size_t k1 = (size_t)(std::upper_bound(c.times.begin(), c.times.end(), t) - c.times.begin());
        if (k1 >= n) k1 = n - 1;
        size_t k0 = (k1 == 0) ? 0 : k1 - 1;
        float dt = c.times[k1] - c.times[k0];
        float u = (dt > 1e-8f) ? (t - c.times[k0]) / dt : 0.0f;
        if (c.path == 1) {        // quaternion slerp (shortest path)
            glm::quat qa(rawValue(k0, 1, 3), rawValue(k0, 1, 0), rawValue(k0, 1, 1), rawValue(k0, 1, 2));
            glm::quat qb(rawValue(k1, 1, 3), rawValue(k1, 1, 0), rawValue(k1, 1, 1), rawValue(k1, 1, 2));
            qa = glm::normalize(qa); qb = glm::normalize(qb);
            if (glm::dot(qa, qb) < 0.0f) qb = -qb;
            R[c.node] = glm::normalize(glm::slerp(qa, qb, u));
            return;
        }
        for (int kk = 0; kk < nc; ++kk) {
            float a = rawValue(k0, 1, kk), b = rawValue(k1, 1, kk);
            out[kk] = a + (b - a) * u;
        }
    }

    if (c.path == 0) {
        T[c.node] = glm::vec3(out[0], out[1], out[2]);
    } else if (c.path == 1) {
        glm::quat q(out[3], out[0], out[1], out[2]);
        float len = glm::length(q);
        R[c.node] = (len > 1e-8f) ? (q / len) : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    } else if (c.path == 2) {
        S[c.node] = glm::vec3(out[0], out[1], out[2]);
    }
}

static int accessorFloatCount(const cgltf_accessor* acc)
{
    switch (acc->type) {
        case cgltf_type_scalar: return 1;
        case cgltf_type_vec2: return 2;
        case cgltf_type_vec3: return 3;
        case cgltf_type_vec4: return 4;
        case cgltf_type_mat4: return 16;
        default: return 0;
    }
}

static void readAccessorFloats(const cgltf_accessor* acc, float* dst)
{
    const int nc = accessorFloatCount(acc);
    for (cgltf_size i = 0; i < acc->count; ++i)
        cgltf_accessor_read_float(acc, i, dst + i * (cgltf_size)nc, (cgltf_size)nc);
}

// ---------------------------------------------------------------------------
// SceneRenderer
// ---------------------------------------------------------------------------
bool SceneRenderer::buildProgramSet(std::vector<GLuint>& programs, MainUniforms& mainU,
                                    SkyUniforms& skyU, ShadowUniforms& shadowU,
                                    GlowUniforms& glowU, VfxUniforms& vfxU, std::string& err)
{
    (void)programs;
    GLuint main = linkProgram(kMainVS, kMainFS, err);
    if (!main) return false;
    GLuint sky = linkProgram(kSkyVS, kSkyFS, err);
    if (!sky) { glDeleteProgram(main); return false; }
    GLuint shadow = linkProgram(kShadowVS, kShadowFS, err);
    if (!shadow) { glDeleteProgram(main); glDeleteProgram(sky); return false; }
    GLuint glow = linkProgram(kGlowVS, kGlowFS, err);
    if (!glow) { glDeleteProgram(main); glDeleteProgram(sky); glDeleteProgram(shadow); return false; }
    GLuint vfx = linkProgram(kVfxVS, kVfxFS, err);
    if (!vfx) {
        glDeleteProgram(main); glDeleteProgram(sky); glDeleteProgram(shadow); glDeleteProgram(glow);
        return false;
    }
    programs = {main, sky, shadow, glow, vfx};

    // uniform locations are resolved once; samplers are bound once via program uniforms
    auto loc = [](GLuint p, const char* n) { return glGetUniformLocation(p, n); };
    mainU.viewProj = loc(main, "uViewProj");       mainU.model = loc(main, "uModel");
    mainU.mode = loc(main, "uMode");               mainU.time = loc(main, "uTime");
    mainU.skinned = loc(main, "uSkinned");         mainU.useVColor = loc(main, "uUseVColor");
    mainU.jointMat = loc(main, "uJointMat");       mainU.tex = loc(main, "uTex");
    mainU.useTex = loc(main, "uUseTex");           mainU.sealColor = loc(main, "uSealColor");
    mainU.sealIntensity = loc(main, "uSealIntensity"); mainU.camPos = loc(main, "uCamPos");
    mainU.fogColor = loc(main, "uFogColor");       mainU.rough = loc(main, "uRough");
    mainU.fogDensity = loc(main, "uFogDensity");   mainU.alphaMode = loc(main, "uAlphaMode");
    mainU.overlayAlpha = loc(main, "uOverlayAlpha"); mainU.tint = loc(main, "uTint");
    mainU.emissive = loc(main, "uEmissive");
    mainU.sunDir = loc(main, "uSunDir");           mainU.sunColor = loc(main, "uSunColor");
    mainU.skyColor = loc(main, "uSkyColor");       mainU.groundColor = loc(main, "uGroundColor");
    mainU.shadowMap = loc(main, "uShadowMap");     mainU.shadowVP = loc(main, "uShadowVP");
    mainU.shadowOn = loc(main, "uShadowOn");       mainU.lightCount = loc(main, "uLightCount");
    mainU.lightPos = loc(main, "uLightPos");       mainU.lightColor = loc(main, "uLightColor");
    mainU.lightRadius = loc(main, "uLightRadius");
    mainU.grassWindDir = loc(main, "uGrassWindDir"); mainU.grassGust = loc(main, "uGrassGust");
    mainU.grassCharCount = loc(main, "uGrassCharCount"); mainU.grassCharSpots = loc(main, "uGrassCharSpots[0]");
    glProgramUniform1i(main, mainU.tex, 0);
    glProgramUniform1i(main, mainU.shadowMap, 1);
    glProgramUniform1i(main, mainU.jointMat, 2);

    skyU.invViewProj = loc(sky, "uInvViewProj");   skyU.sunDir = loc(sky, "uSunDir");
    skyU.sunColor = loc(sky, "uSunColor");         skyU.skyTop = loc(sky, "uSkyTop");
    skyU.skyHorizon = loc(sky, "uSkyHorizon");

    shadowU.lightVP = loc(shadow, "uLightVP");     shadowU.model = loc(shadow, "uModel");
    shadowU.skinned = loc(shadow, "uSkinned");     shadowU.jointMat = loc(shadow, "uJointMat");
    glProgramUniform1i(shadow, shadowU.jointMat, 2);

    glowU.viewProj = loc(glow, "uViewProj");       glowU.pxPerMeter = loc(glow, "uPxPerMeter");
    vfxU.viewProj = loc(vfx, "uViewProj");         vfxU.texArray = loc(vfx, "uTexArray");
    glProgramUniform1i(vfx, vfxU.texArray, 0);
    return true;
}

bool SceneRenderer::reloadShaders(std::string& err)
{
    err.clear();
    std::vector<GLuint> newPrograms;
    MainUniforms mu;
    SkyUniforms su;
    ShadowUniforms shu;
    GlowUniforms gu;
    VfxUniforms vu;
    if (!buildProgramSet(newPrograms, mu, su, shu, gu, vu, err)) return false;   // 失败保留旧 program
    for (GLuint old : programs_)
        if (old) glDeleteProgram(old);
    programs_ = newPrograms;
    mainU_ = mu;
    skyU_ = su;
    shadowU_ = shu;
    glowU_ = gu;
    vfxU_ = vu;
    return true;
}

bool SceneRenderer::init(std::string& err)
{
    std::vector<GLuint> newPrograms;
    MainUniforms mu;
    SkyUniforms su;
    ShadowUniforms shu;
    GlowUniforms gu;
    VfxUniforms vu;
    if (!buildProgramSet(newPrograms, mu, su, shu, gu, vu, err)) return false;
    programs_ = newPrograms;
    mainU_ = mu;
    skyU_ = su;
    shadowU_ = shu;
    glowU_ = gu;
    vfxU_ = vu;

    glGenVertexArrays(1, &skyVao_);

    // ---- shadow map (depth-only, 4096^2) ----
    shadowSize_ = 4096;
    glGenFramebuffers(1, &shadowFbo_);
    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glGenTextures(1, &shadowTex_);
    glBindTexture(GL_TEXTURE_2D, shadowTex_);
    glTexImage2D(GL_TEXTURE_2D, 0, GL_DEPTH_COMPONENT32F, shadowSize_, shadowSize_, 0,
                 GL_DEPTH_COMPONENT, GL_FLOAT, nullptr);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_NEAREST);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_BORDER);
    glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_BORDER);
    float border[4] = {1.0f, 1.0f, 1.0f, 1.0f};
    glTexParameterfv(GL_TEXTURE_2D, GL_TEXTURE_BORDER_COLOR, border);
    glFramebufferTexture2D(GL_FRAMEBUFFER, GL_DEPTH_ATTACHMENT, GL_TEXTURE_2D, shadowTex_, 0);
    glDrawBuffer(GL_NONE);
    glReadBuffer(GL_NONE);
    GLenum fbStatus = glCheckFramebufferStatus(GL_FRAMEBUFFER);
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    if (fbStatus != GL_FRAMEBUFFER_COMPLETE) {
        err = "shadow framebuffer incomplete";
        return false;
    }

    // ---- glow sprite buffers ----
    glGenVertexArrays(1, &glowVao_);
    glGenBuffers(1, &glowVbo_);
    glBindVertexArray(glowVao_);
    glBindBuffer(GL_ARRAY_BUFFER, glowVbo_);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(GlowVert), (void*)offsetof(GlowVert, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 3, GL_FLOAT, GL_FALSE, sizeof(GlowVert), (void*)offsetof(GlowVert, color));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 1, GL_FLOAT, GL_FALSE, sizeof(GlowVert), (void*)offsetof(GlowVert, size));
    glBindVertexArray(0);

    // ---- VFX billboard/beam dynamic buffer ----
    glGenVertexArrays(1, &vfxVao_);
    glGenBuffers(1, &vfxVbo_);
    glBindVertexArray(vfxVao_);
    glBindBuffer(GL_ARRAY_BUFFER, vfxVbo_);
    glBufferData(GL_ARRAY_BUFFER, 0, nullptr, GL_DYNAMIC_DRAW);
    glEnableVertexAttribArray(0);
    glVertexAttribPointer(0, 3, GL_FLOAT, GL_FALSE, sizeof(VfxVert), (void*)offsetof(VfxVert, pos));
    glEnableVertexAttribArray(1);
    glVertexAttribPointer(1, 2, GL_FLOAT, GL_FALSE, sizeof(VfxVert), (void*)offsetof(VfxVert, uv));
    glEnableVertexAttribArray(2);
    glVertexAttribPointer(2, 4, GL_FLOAT, GL_FALSE, sizeof(VfxVert), (void*)offsetof(VfxVert, color));
    glEnableVertexAttribArray(3);
    glVertexAttribPointer(3, 1, GL_FLOAT, GL_FALSE, sizeof(VfxVert), (void*)offsetof(VfxVert, layer));
    glBindVertexArray(0);

    // ---- M4 water plane quad (unit XY quad, normal +Z) ----
    {
        std::vector<Vertex> v(4);
        v[0].pos = glm::vec3(-1.0f, -1.0f, 0.0f);
        v[1].pos = glm::vec3(1.0f, -1.0f, 0.0f);
        v[2].pos = glm::vec3(1.0f, 1.0f, 0.0f);
        v[3].pos = glm::vec3(-1.0f, 1.0f, 0.0f);
        for (Vertex& vx : v) {
            vx.normal = glm::vec3(0.0f, 0.0f, 1.0f);
            vx.color = glm::vec4(1.0f, 1.0f, 1.0f, 1.0f);
            vx.uv0 = glm::vec2(0.0f);
            vx.uv1 = glm::vec2(0.0f);
        }
        const std::vector<uint32_t> idx = {0, 1, 2, 0, 2, 3};
        DrawItem tmp;
        buildInterleavedMesh(v, idx, tmp, buffers_);
        waterVao_ = tmp.vao;
        waterVbo_ = tmp.vbo;
        waterEbo_ = tmp.ebo;
    }

    glDisable(GL_CULL_FACE);   // all materials are double-sided (grass needs it)
    glEnable(GL_DEPTH_TEST);
    glDepthFunc(GL_LEQUAL);
    return true;
}

void SceneRenderer::shutdown()
{
    for (GLuint p : programs_) glDeleteProgram(p);
    programs_.clear();
    for (GLuint b : buffers_) glDeleteBuffers(1, &b);
    buffers_.clear();
    if (skyVao_) glDeleteVertexArrays(1, &skyVao_);
    skyVao_ = 0;
    if (glowVbo_) glDeleteBuffers(1, &glowVbo_);
    glowVbo_ = 0;
    if (glowVao_) glDeleteVertexArrays(1, &glowVao_);
    glowVao_ = 0;
    if (waterVao_) glDeleteVertexArrays(1, &waterVao_);
    waterVao_ = 0;
    waterVbo_ = 0;
    waterEbo_ = 0;
    if (vfxVbo_) glDeleteBuffers(1, &vfxVbo_);
    vfxVbo_ = 0;
    if (vfxVao_) glDeleteVertexArrays(1, &vfxVao_);
    vfxVao_ = 0;
    if (vfxTexArray_) glDeleteTextures(1, &vfxTexArray_);
    vfxTexArray_ = 0;
    if (glyphTexArray_) glDeleteTextures(1, &glyphTexArray_);
    glyphTexArray_ = 0;
    if (shadowFbo_) glDeleteFramebuffers(1, &shadowFbo_);
    shadowFbo_ = 0;
    if (shadowTex_) glDeleteTextures(1, &shadowTex_);
    shadowTex_ = 0;
    for (GLuint t : cachedTextures_) if (t) glDeleteTextures(1, &t);
    cachedTextures_.clear();
    skinnedAssets_.clear();
}

void SceneRenderer::releaseScene(Scene& scene)
{
    // VAO 不随 buffers_ 释放，纹理与 jointTex 也不在 buffers_ 中，需要显式删除。
    // vbo / ebo / jointTbo 记录在 buffers_ 中，由 shutdown() 统一删除。
    for (DrawItem& it : scene.items) {
        if (it.vao) {
            glDeleteVertexArrays(1, &it.vao);
            it.vao = 0;
        }
        it.vbo = 0;
        it.ebo = 0;
    }
    for (GLuint t : scene.ownedTextures) {
        if (t) glDeleteTextures(1, &t);
    }
    scene.ownedTextures.clear();
    for (SkinnedInstance& in : scene.skins) {
        if (in.jointTex) {
            glDeleteTextures(1, &in.jointTex);
            in.jointTex = 0;
        }
        in.jointTbo = 0;
    }
}

bool SceneRenderer::loadGlb(Scene& scene, const std::string& assetId, const std::string& displayName,
                            const std::string& path, glm::vec3 place, glm::vec3 sealColor,
                            int sceneGroup, std::string& err)
{
    cgltf_options options = {};
    cgltf_data* data = nullptr;
    cgltf_result r = cgltf_parse_file(&options, path.c_str(), &data);
    if (r != cgltf_result_success || !data) {
        err = "cgltf_parse_file failed: " + path;
        return false;
    }
    r = cgltf_load_buffers(&options, data, path.c_str());
    if (r != cgltf_result_success) {
        cgltf_free(data);
        err = "cgltf_load_buffers failed: " + path;
        return false;
    }

    AssetSummary sum;
    sum.id = assetId;
    sum.displayName = displayName;
    sum.file = path;
    sum.place = place;
    sum.sealColor = sealColor;
    sum.nodesTotal = (int)data->nodes_count;

    const glm::mat4 C = gltfToWorldMatrix();
    const glm::mat4 Tplace = glm::translate(glm::mat4(1.0f), place);
    const int group = sceneGroup;

    GLuint embeddedTex = createTextureFromEmbedded(data);
    if (embeddedTex) scene.ownedTextures.push_back(embeddedTex);

    OverlayOf overlayOf = OverlayOf::None;
    int overlayOwner = 0;
    overlayOwnerFor(assetId, overlayOf, overlayOwner);

    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node* node = &data->nodes[ni];
        std::string name = node->name ? node->name : "";

        // glTF-space world matrix of the node (column-major float[16])
        float gm[16];
        cgltf_node_transform_world(node, gm);
        glm::mat4 Mg = glm::make_mat4(gm);

        if (startsWith(name, "COL_")) {
            sum.nodesCol++;
            // 资源冻结修正：scene_watermill 的 3 个 COL_PART_* 把平移反向烘焙进了顶点，加倍平移还原。
            if (game::legacyBakedColPart(assetId, name)) {
                Mg[3][0] *= 2.0f;
                Mg[3][1] *= 2.0f;
                Mg[3][2] *= 2.0f;
            }
            const glm::mat4 model = Tplace * C * Mg;
            game::ColMesh cm;
            cm.nodeName = name;
            cm.assetId = assetId;
            cm.sceneGroup = group;
            cm.isPart = startsWith(name, "COL_PART_");
            if (cm.isPart) cm.partName = name.substr(4);   // strip "COL_" -> "PART_..."
            cm.pivot = glm::vec3(model * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
            if (node->mesh) {
                for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
                    const cgltf_primitive* prim = &node->mesh->primitives[pi];
                    const cgltf_accessor* aPos = findAttr(prim, cgltf_attribute_type_position, 0);
                    if (!aPos || aPos->count == 0) continue;
                    std::vector<glm::vec3> verts((size_t)aPos->count);
                    for (cgltf_size vi = 0; vi < aPos->count; ++vi) {
                        float p[3] = {0.0f, 0.0f, 0.0f};
                        cgltf_accessor_read_float(aPos, vi, p, 3);
                        const glm::vec4 w = model * glm::vec4(p[0], p[1], p[2], 1.0f);
                        verts[(size_t)vi] = glm::vec3(w);
                    }
                    std::vector<uint32_t> indices;
                    if (prim->indices) {
                        indices.resize((size_t)prim->indices->count);
                        for (cgltf_size ii = 0; ii < prim->indices->count; ++ii)
                            indices[(size_t)ii] = (uint32_t)cgltf_accessor_read_index(prim->indices, ii);
                    } else {
                        indices.resize((size_t)aPos->count);
                        for (cgltf_size ii = 0; ii < aPos->count; ++ii) indices[(size_t)ii] = (uint32_t)ii;
                    }
                    const size_t triCount = indices.size() / 3;
                    sum.colTris += (int)triCount;
                    cm.tris.reserve(cm.tris.size() + triCount * 3);
                    for (size_t ti = 0; ti < triCount; ++ti) {
                        const uint32_t i0 = indices[ti * 3 + 0];
                        const uint32_t i1 = indices[ti * 3 + 1];
                        const uint32_t i2 = indices[ti * 3 + 2];
                        if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size()) continue;
                        cm.tris.push_back(verts[i0]);
                        cm.tris.push_back(verts[i1]);
                        cm.tris.push_back(verts[i2]);
                    }
                }
            }
            scene.colMeshes.push_back(std::move(cm));
            continue;   // collision proxies: never rendered
        }
        if (startsWith(name, "ANCHOR_")) {
            sum.nodesAnchor++;
            glm::vec3 gltfPos(Mg[3][0], Mg[3][1], Mg[3][2]);
            glm::vec3 w = place + glm::vec3(C * glm::vec4(gltfPos, 1.0f));
            Anchor anchor;
            anchor.name = name;
            anchor.assetId = assetId;
            anchor.world = w;
            anchor.sceneGroup = group;
            const ParsedExtras px = parseNodeExtras(node);
            anchor.extrasSize = px.size;
            anchor.hasSize = px.hasSize;
            anchor.extrasColor = px.color;
            anchor.hasColor = px.hasColor;
            anchor.extrasIntensity = px.intensity;
            anchor.extrasRadius = px.radius;
            scene.anchors.push_back(std::move(anchor));
            continue;
        }

        const bool isOverlay = startsWith(name, "OVERLAY_");
        const bool isPart = startsWith(name, "PART_");
        const bool isSeal = startsWith(name, "SEAL_");
        const bool isProp = startsWith(name, "PROP_");
        if (isOverlay) sum.nodesOverlay++;
        else if (isPart) sum.nodesPart++;
        else if (isSeal) sum.nodesSeal++;
        else if (isProp) sum.nodesProp++;
        else sum.nodesStatic++;

        if (!node->mesh) continue;

        const glm::mat4 model = Tplace * C * Mg;
        const glm::vec3 pivot = glm::vec3(model * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
        int overlayNode = -1;
        if (isOverlay) {
            auto oit = scene.overlayNodeIndex.find(name);
            if (oit == scene.overlayNodeIndex.end()) {
                overlayNode = static_cast<int>(scene.overlayNodes.size());
                scene.overlayNodes.push_back(name);
                scene.overlayNodeIndex[name] = overlayNode;
            } else {
                overlayNode = oit->second;
            }
        }

        // 室内相机遮挡：静态不透明可见结构（墙 / 地板 / 屋顶 / 楼梯等）用世界空间三角形另存一份。
        const bool cameraOccluderNode = group != 0 && !isOverlay && !isPart && !isSeal && !isProp;
        game::ColMesh cameraMesh;
        if (cameraOccluderNode) {
            cameraMesh.nodeName = name;
            cameraMesh.assetId = assetId;
            cameraMesh.sceneGroup = group;
            cameraMesh.pivot = pivot;
        }
        for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
            const cgltf_primitive* prim = &node->mesh->primitives[pi];

            std::vector<Vertex> verts;
            std::vector<uint32_t> indices;
            bool hasColor = false;
            if (!extractPrimitive(prim, verts, indices, hasColor)) continue;

            const char* matName = (prim->material && prim->material->name) ? prim->material->name : "";
            Kind kind = kindFromMaterial(matName);
            if (isSeal) kind = Kind::Seal;

            DrawItem item;
            item.kind = kind;
            item.nodeName = name;
            item.assetId = assetId;
            item.baseModel = model;
            item.pivot = pivot;
            item.tag = tagForAsset(assetId);
            item.overlayOf = isOverlay ? overlayOf : OverlayOf::None;
            item.overlayOwner = overlayOwner;
            item.sealOwner = (isSeal && overlayOf == OverlayOf::Building) ? overlayOwner : -1;
            item.part = isPart ? partKindFor(name) : PartKind::None;
            item.isOverlay = isOverlay;
            item.isPart = isPart;
            item.isSeal = isSeal || kind == Kind::Seal;
            item.isProp = isProp;
            item.hasVColor = hasColor;
            item.baseColor = baseColorFromMaterial(prim->material);
            item.sealColor = sealColor;
            item.sceneGroup = group;
            item.alphaMode = alphaModeFromMaterial(prim->material);
            item.blendHasAlpha = hasTranslucentAlpha(verts);
            item.overlayNode = overlayNode;
            item.rough = roughFor(item);
            if ((kind == Kind::Grass || kind == Kind::Water) && embeddedTex)
                item.texture = embeddedTex;

            if (cameraOccluderNode && item.alphaMode != AlphaMode::Blend) {
                const size_t triCount = indices.size() / 3;
                cameraMesh.tris.reserve(cameraMesh.tris.size() + triCount * 3);
                for (size_t ti = 0; ti < triCount; ++ti) {
                    const uint32_t i0 = indices[ti * 3 + 0];
                    const uint32_t i1 = indices[ti * 3 + 1];
                    const uint32_t i2 = indices[ti * 3 + 2];
                    if (i0 >= verts.size() || i1 >= verts.size() || i2 >= verts.size()) continue;
                    for (uint32_t idx : {i0, i1, i2}) {
                        const glm::vec4 w = model * glm::vec4(verts[idx].pos, 1.0f);
                        cameraMesh.tris.push_back(glm::vec3(w));
                    }
                }
            }

            buildInterleavedMesh(verts, indices, item, buffers_);

            sum.drawItems++;
            sum.tris += (int)(indices.size() / 3);
            scene.items.push_back(std::move(item));
        }
        if (cameraOccluderNode && !cameraMesh.tris.empty())
            scene.cameraMeshes.push_back(std::move(cameraMesh));
    }

    scene.assetById[assetId] = (int)scene.assets.size();
    scene.assets.push_back(std::move(sum));
    cgltf_free(data);
    return true;
}
// ---------------------------------------------------------------------------
// Skinned model loading (static skeleton data + clips + per-instance palette)
// ---------------------------------------------------------------------------
int SkinnedInstance::findClip(const std::string& clipName) const
{
    const std::vector<AnimClip>& clipList = animationClips();
    for (size_t i = 0; i < clipList.size(); ++i)
        if (clipList[i].name == clipName) return (int)i;
    return -1;
}

const BoundAnchor* SkinnedInstance::findAnchor(const std::string& anchorName) const
{
    for (const BoundAnchor& a : anchors)
        if (a.name == anchorName) return &a;
    return nullptr;
}

const Anchor* Scene::findAnchor(int group, const std::string& anchorName) const
{
    for (const Anchor& a : anchors)
        if (a.sceneGroup == group && a.name == anchorName) return &a;
    return nullptr;
}

const Anchor* Scene::findAnchor(const std::string& anchorName) const
{
    for (const Anchor& a : anchors)
        if (a.name == anchorName) return &a;
    return nullptr;
}

void SceneRenderer::play(SkinnedInstance& in, const std::string& clipName, bool restart)
{
    int idx = in.findClip(clipName);
    if (idx < 0) return;
    if (restart || idx != in.curClip) { in.curTime = 0.0f; in.finished = false; }
    in.curClip = idx;
    in.playing = true;
}

bool SceneRenderer::loadCharacter(Scene& scene, const std::string& path, std::string& err)
{
    return loadSkinned(scene, "character", path, glm::vec3(0.0f, 0.0f, 10.0f), true, err) >= 0;
}

const SkinnedAsset* SceneRenderer::getSkinnedAsset(const std::string& path, std::string& err)
{
    auto cached = skinnedAssets_.find(path);
    if (cached != skinnedAssets_.end()) return &cached->second;

    cgltf_options options = {};
    cgltf_data* data = nullptr;
    if (cgltf_parse_file(&options, path.c_str(), &data) != cgltf_result_success || !data) {
        err = "skinned glb parse failed: " + path;
        return nullptr;
    }
    if (cgltf_load_buffers(&options, data, path.c_str()) != cgltf_result_success) {
        cgltf_free(data);
        err = "skinned glb buffer load failed: " + path;
        return nullptr;
    }

    SkinnedAsset out;
    out.nodeCount = (int)data->nodes_count;
    out.nodeNames.assign((size_t)out.nodeCount, std::string());
    for (int i = 0; i < out.nodeCount; ++i)
        if (data->nodes[i].name) out.nodeNames[(size_t)i] = data->nodes[i].name;

    // ---- node hierarchy + default local TRS ----
    out.parent.assign(out.nodeCount, -1);
    out.defT.assign(out.nodeCount, glm::vec3(0.0f));
    out.defR.assign(out.nodeCount, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    out.defS.assign(out.nodeCount, glm::vec3(1.0f));
    for (int i = 0; i < out.nodeCount; ++i) {
        const cgltf_node* n = &data->nodes[i];
        for (cgltf_size c = 0; c < n->children_count; ++c) {
            int ci = (int)(n->children[c] - data->nodes);
            if (ci >= 0 && ci < out.nodeCount) out.parent[ci] = i;
        }
        if (n->has_matrix) {
            glm::mat4 m = glm::make_mat4(n->matrix);
            glm::vec3 skew; glm::vec4 persp;
            glm::decompose(m, out.defS[i], out.defR[i], out.defT[i], skew, persp);
        } else {
            if (n->has_translation) out.defT[i] = glm::vec3(n->translation[0], n->translation[1], n->translation[2]);
            if (n->has_rotation) out.defR[i] = glm::quat(n->rotation[3], n->rotation[0], n->rotation[1], n->rotation[2]);
            if (n->has_scale) out.defS[i] = glm::vec3(n->scale[0], n->scale[1], n->scale[2]);
        }
    }
    // parent-first traversal order
    out.topoOrder.clear();
    out.topoOrder.reserve(out.nodeCount);
    {
        std::vector<std::vector<int>> children(out.nodeCount);
        for (int i = 0; i < out.nodeCount; ++i)
            if (out.parent[i] >= 0) children[out.parent[i]].push_back(i);
        std::vector<int> stack;
        for (int i = out.nodeCount - 1; i >= 0; --i)
            if (out.parent[i] < 0) stack.push_back(i);
        while (!stack.empty()) {
            int n = stack.back(); stack.pop_back();
            out.topoOrder.push_back(n);
            for (int c : children[n]) stack.push_back(c);
        }
    }

    // ---- the skin shared by every skinned mesh node in the file ----
    const cgltf_skin* skin = nullptr;
    for (cgltf_size i = 0; i < data->nodes_count; ++i) {
        const cgltf_node* n = &data->nodes[i];
        if (!n->mesh || !n->skin) continue;
        if (skin && skin != n->skin) {
            cgltf_free(data);
            err = "skinned glb has more than one skin: " + path;
            return nullptr;
        }
        skin = n->skin;
    }
    if (!skin) {
        cgltf_free(data);
        err = "skinned glb has no skinned mesh: " + path;
        return nullptr;
    }
    out.joints.resize(skin->joints_count);
    for (cgltf_size j = 0; j < skin->joints_count; ++j)
        out.joints[j] = (int)(skin->joints[j] - data->nodes);
    out.jointCount = (int)skin->joints_count;
    out.ibm.assign(out.jointCount, glm::mat4(1.0f));
    if (skin->inverse_bind_matrices) {
        for (cgltf_size j = 0; j < skin->joints_count && j < skin->inverse_bind_matrices->count; ++j) {
            float m[16];
            cgltf_accessor_read_float(skin->inverse_bind_matrices, j, m, 16);
            out.ibm[j] = glm::make_mat4(m);
        }
    }

    // 共享纹理由 renderer 持有（cachedTextures_），实例只引用不重复创建。
    // 多图资产（VRoid 村民 15 张 512px 贴图）打包为图集，下面按材质把 UV 重映射进各自 cell。
    EmbeddedAtlas atlas;
    if (data->images_count > 1) atlas = createAtlasFromEmbedded(data);
    if (atlas.texture) {
        out.texture = atlas.texture;
    } else {
        out.texture = createTextureFromEmbedded(data);
    }
    if (out.texture) cachedTextures_.push_back(out.texture);

    // ---- mesh nodes ----
    const glm::mat4 C = gltfToWorldMatrix();
    for (cgltf_size ni = 0; ni < data->nodes_count; ++ni) {
        const cgltf_node* node = &data->nodes[ni];
        std::string name = node->name ? node->name : "";

        if (startsWith(name, "ANCHOR_")) {
            out.nodesAnchor++;
            SkinnedAssetAnchor ba;
            ba.name = name;
            ba.node = (int)ni;
            const ParsedExtras px = parseNodeExtras(node);
            ba.extrasSize = px.size;
            ba.hasSize = px.hasSize;
            ba.extrasColor = px.color;
            ba.hasColor = px.hasColor;
            ba.extrasIntensity = px.intensity;
            ba.extrasRadius = px.radius;
            out.anchors.push_back(std::move(ba));
            continue;
        }
        const bool isOverlay = startsWith(name, "OVERLAY_");
        const bool isPart = startsWith(name, "PART_");
        const bool isSeal = startsWith(name, "SEAL_");
        const bool isProp = startsWith(name, "PROP_");
        if (isOverlay) out.nodesOverlay++;
        else if (isPart) out.nodesPart++;
        else if (isSeal) out.nodesSeal++;
        else if (isProp) out.nodesProp++;
        else out.nodesStatic++;

        if (!node->mesh) continue;
        if (!node->skin) {
            if (startsWith(name, "COL_")) {
                out.nodesCol++; out.nodesStatic--;
                for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
                    const cgltf_primitive* prim = &node->mesh->primitives[pi];
                    const cgltf_accessor* aPos = findAttr(prim, cgltf_attribute_type_position, 0);
                    cgltf_size n = prim->indices ? prim->indices->count : (aPos ? aPos->count : 0);
                    out.colTris += (int)(n / 3);
                }
                continue;   // collision proxies: never rendered
            }
            float gm[16];
            cgltf_node_transform_world(node, gm);
            glm::mat4 Mg = glm::make_mat4(gm);
            for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
                SkinnedAssetItem ci;
                bool hasColor = false;
                if (!extractPrimitive(&node->mesh->primitives[pi], ci.verts, ci.indices, hasColor)) continue;
                ci.nodeName = name;
                ci.localModel = C * Mg;
                ci.isOverlay = isOverlay;
                ci.isPart = isPart;
                ci.isSeal = isSeal;
                ci.isProp = isProp;
                ci.hasVColor = hasColor;
                ci.baseColor = baseColorFromMaterial(node->mesh->primitives[pi].material);
                ci.alphaMode = alphaModeFromMaterial(node->mesh->primitives[pi].material);
                ci.blendHasAlpha = hasTranslucentAlpha(ci.verts);
                {
                    const int img = baseColorImageIndex(data, node->mesh->primitives[pi].material);
                    ci.hasTexture = img >= 0;
                    if (atlas.size > 0 && img >= 0) remapUvToAtlas(ci.verts, atlas.rects[(size_t)img], atlas.size);
                }
                ci.skinned = false;
                out.vertCount += (int)ci.verts.size();
                out.triCount += (int)(ci.indices.size() / 3);
                out.items.push_back(std::move(ci));
            }
            continue;
        }

        // skinned mesh: joint matrices place vertices in glTF scene space, so baseModel is just C
        for (cgltf_size pi = 0; pi < node->mesh->primitives_count; ++pi) {
            const cgltf_primitive* prim = &node->mesh->primitives[pi];
            const cgltf_accessor* aPos = findAttr(prim, cgltf_attribute_type_position, 0);
            if (!aPos) continue;

            SkinnedAssetItem ci;
            bool hasColor = false;
            if (!extractPrimitive(prim, ci.verts, ci.indices, hasColor)) continue;

            const cgltf_accessor* aJoints = findAttr(prim, cgltf_attribute_type_joints, 0);
            const cgltf_accessor* aWeights = findAttr(prim, cgltf_attribute_type_weights, 0);
            ci.skin.resize(ci.verts.size());
            for (cgltf_size vi = 0; vi < ci.verts.size(); ++vi) {
                if (aJoints) cgltf_accessor_read_float(aJoints, vi, &ci.skin[vi].joints.x, 4);
                if (aWeights) {
                    float w[4] = {1, 0, 0, 0};
                    cgltf_accessor_read_float(aWeights, vi, w, 4);
                    ci.skin[vi].weights = glm::vec4(w[0], w[1], w[2], w[3]);
                }
            }

            if (aPos->has_min && aPos->has_max) {
                for (int k = 0; k < 3; ++k) {
                    out.boundsMin[k] = std::min(out.boundsMin[k], aPos->min[k]);
                    out.boundsMax[k] = std::max(out.boundsMax[k], aPos->max[k]);
                }
            }
            out.vertCount += (int)ci.verts.size();
            out.triCount += (int)(ci.indices.size() / 3);
            out.morphTargets += (int)prim->targets_count;

            const char* matName = (prim->material && prim->material->name) ? prim->material->name : "";
            Kind kind = kindFromMaterial(matName);
            if (isSeal) kind = Kind::Seal;

            ci.nodeName = name;
            ci.kind = kind;
            ci.localModel = C;
            ci.isOverlay = isOverlay;
            ci.isPart = isPart;
            ci.isSeal = isSeal;
            ci.isProp = isProp;
            ci.hasVColor = hasColor;
            ci.baseColor = baseColorFromMaterial(prim->material);
            ci.alphaMode = alphaModeFromMaterial(prim->material);
            ci.blendHasAlpha = hasTranslucentAlpha(ci.verts);
            {
                const int img = baseColorImageIndex(data, prim->material);
                ci.hasTexture = img >= 0;
                if (atlas.size > 0 && img >= 0) remapUvToAtlas(ci.verts, atlas.rects[(size_t)img], atlas.size);
            }
            ci.skinned = true;
            out.skinnedItems++;
            out.items.push_back(std::move(ci));
        }
    }

    // ---- animation clips (kept in file order; loop flag from the *_loop name) ----
    std::vector<AnimClip> clips;
    for (cgltf_size ai = 0; ai < data->animations_count; ++ai) {
        const cgltf_animation* a = &data->animations[ai];
        AnimClip clip;
        clip.name = a->name ? a->name : ("anim_" + std::to_string(ai));
        clip.loop = endsWith(clip.name, "_loop");
        for (cgltf_size ci = 0; ci < a->channels_count; ++ci) {
            const cgltf_animation_channel& ac = a->channels[ci];
            if (!ac.target_node || ac.target_path == cgltf_animation_path_type_weights) continue;
            const cgltf_animation_sampler* sm = ac.sampler;
            if (!sm || !sm->input || !sm->output) continue;
            int path = ac.target_path == cgltf_animation_path_type_translation ? 0
                     : ac.target_path == cgltf_animation_path_type_rotation ? 1
                     : ac.target_path == cgltf_animation_path_type_scale ? 2 : -1;
            if (path < 0) continue;

            AnimChannel chn;
            chn.node = (int)(ac.target_node - data->nodes);
            chn.path = path;
            chn.interp = sm->interpolation == cgltf_interpolation_type_step ? 1
                       : sm->interpolation == cgltf_interpolation_type_cubic_spline ? 2 : 0;
            chn.comps = (path == 1) ? 4 : 3;
            chn.times.resize(sm->input->count);
            readAccessorFloats(sm->input, chn.times.data());
            const int outComps = accessorFloatCount(sm->output);
            const int nc = std::min(outComps, chn.comps);
            chn.values.resize(sm->output->count * (cgltf_size)chn.comps, 0.0f);
            {
                std::vector<float> tmp(sm->output->count * (cgltf_size)outComps);
                readAccessorFloats(sm->output, tmp.data());
                for (cgltf_size k = 0; k < sm->output->count; ++k)
                    for (int kk = 0; kk < nc; ++kk)
                        chn.values[k * (cgltf_size)chn.comps + kk] = tmp[k * (cgltf_size)outComps + kk];
            }
            if (!chn.times.empty())
                clip.duration = std::max(clip.duration, chn.times.back());
            clip.channels.push_back(std::move(chn));
        }
        clips.push_back(std::move(clip));
    }
    out.clips = std::make_shared<const std::vector<AnimClip>>(std::move(clips));

    cgltf_free(data);
    auto inserted = skinnedAssets_.emplace(path, std::move(out));
    return &inserted.first->second;
}

int SceneRenderer::loadSkinned(Scene& scene, const std::string& id, const std::string& path,
                               glm::vec3 place, bool isCharacter, std::string& err, bool isNpc)
{
    const SkinnedAsset* asset = getSkinnedAsset(path, err);
    if (!asset) return -1;

    SkinnedInstance in;
    in.id = id;
    in.sourceFile = path;
    in.place = place;
    in.isCharacter = isCharacter;
    in.isNpc = isNpc;
    in.sceneGroup = isCharacter ? -1 : 0;   // player always visible; preview enemies outdoor (0)
    in.visible = true;
    in.overlayVisible = true;
    in.nodeCount = asset->nodeCount;
    int enemyIndex = 0;
    for (const SkinnedInstance& s : scene.skins)
        if (!s.isCharacter && !s.isNpc) ++enemyIndex;
    in.enemyIndex = (isCharacter || isNpc) ? -1 : enemyIndex;

    in.parent = asset->parent;
    in.topoOrder = asset->topoOrder;
    in.defT = asset->defT;
    in.defR = asset->defR;
    in.defS = asset->defS;
    in.joints = asset->joints;
    in.ibm = asset->ibm;
    in.jointCount = asset->jointCount;

    // 阶段 B：上半身遮罩（J_Bip_C_Spine 子树）与 J_Sec_* 次级摆动分组。
    int spineNode = -1;
    bool hasSecBones = false;
    in.secGroup.assign((size_t)in.nodeCount, -1);
    for (int i = 0; i < in.nodeCount; ++i) {
        const std::string& nm = i < (int)asset->nodeNames.size() ? asset->nodeNames[(size_t)i] : std::string();
        if (nm == "J_Bip_C_Spine") spineNode = i;
        if (nm.rfind("J_Sec_", 0) == 0) {
            in.secGroup[(size_t)i] = static_cast<int>(game::classifySecondaryBone(nm));
            hasSecBones = true;
        }
    }
    if (spineNode >= 0) {
        in.upperMask.assign((size_t)in.nodeCount, 0.0f);
        for (int idx : in.topoOrder) {
            if (idx == spineNode) {
                in.upperMask[(size_t)idx] = 1.0f;
                continue;
            }
            const int p = in.parent[(size_t)idx];
            if (p >= 0 && in.upperMask[(size_t)p] > 0.5f) in.upperMask[(size_t)idx] = 1.0f;
        }
    }
    if (hasSecBones && spineNode >= 0) {
        in.secondaryEnabled = true;
        in.secSway.assign((size_t)in.nodeCount, glm::vec3(0.0f));
        in.secSwayVel.assign((size_t)in.nodeCount, glm::vec3(0.0f));
        in.secPrevRot.assign((size_t)in.nodeCount, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        in.secPrevPos.assign((size_t)in.nodeCount, glm::vec3(0.0f));
        in.secCurRot.assign((size_t)in.nodeCount, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
        in.secReset = true;
    }
    in.anchors.reserve(asset->anchors.size());
    for (const SkinnedAssetAnchor& ba : asset->anchors) {
        BoundAnchor b;
        b.name = ba.name;
        b.node = ba.node;
        b.world = place;
        b.extrasSize = ba.extrasSize;
        b.hasSize = ba.hasSize;
        b.extrasColor = ba.extrasColor;
        b.hasColor = ba.hasColor;
        b.extrasIntensity = ba.extrasIntensity;
        b.extrasRadius = ba.extrasRadius;
        in.anchors.push_back(std::move(b));
    }
    in.vertCount = asset->vertCount;
    in.triCount = asset->triCount;
    in.colTris = asset->colTris;
    in.morphTargets = asset->morphTargets;
    in.boundsMin = asset->boundsMin;
    in.boundsMax = asset->boundsMax;

    // ---- GPU buffers for this instance (parse data + texture are shared via the cache) ----
    const glm::mat4 Tplace = glm::translate(glm::mat4(1.0f), place);
    const GLuint tex = asset->texture;
    const int skinIndex = (int)scene.skins.size();
    for (const SkinnedAssetItem& ci : asset->items) {
        DrawItem item;
        item.nodeName = ci.nodeName;
        item.assetId = id;
        item.kind = ci.kind;
        item.baseModel = ci.skinned ? ci.localModel : Tplace * ci.localModel;
        item.pivot = ci.skinned ? place : glm::vec3(item.baseModel * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
        item.tag = isCharacter ? ItemTag::Character : (isNpc ? ItemTag::Npc : ItemTag::Enemy);
        item.overlayOf = ci.isOverlay ? ((isCharacter || isNpc) ? OverlayOf::None : OverlayOf::Enemy) : OverlayOf::None;
        item.overlayOwner = enemyIndex;
        item.isOverlay = ci.isOverlay;
        item.isPart = ci.isPart;
        item.isSeal = ci.isSeal || ci.kind == Kind::Seal;
        item.isProp = ci.isProp;
        item.skinIndex = ci.skinned ? skinIndex : -1;
        item.hasVColor = ci.hasVColor;
        item.baseColor = ci.baseColor;
        if (ci.skinned) item.enemyIndex = (isCharacter || isNpc) ? -1 : enemyIndex;
        item.sealColor = glm::vec3(1.0f);
        item.alphaMode = ci.alphaMode;
        item.blendHasAlpha = ci.blendHasAlpha;
        item.texture = ci.hasTexture ? tex : 0;
        item.rough = roughFor(item);
        buildInterleavedMesh(ci.verts, ci.indices, item, buffers_);
        if (ci.skinned) {
            addSkinBuffer(item.vao, ci.skin, buffers_);
            in.itemIndices.push_back((int)scene.items.size());
        }
        scene.items.push_back(std::move(item));
    }

    // ---- animation clips: share cached tracks; Nexo normalizes one instance-specific copy ----
    in.clips = asset->clips;
    if (isCharacter) {
        std::vector<AnimClip> source = *asset->clips;
        const char* want[3] = {"Idle", "Walk", "Run"};
        std::vector<AnimClip> ordered;
        std::vector<bool> used(source.size(), false);
        for (int w = 0; w < 3; ++w) {
            for (size_t i = 0; i < source.size(); ++i) {
                if (!used[i] && source[i].name == want[w]) {
                    ordered.push_back(std::move(source[i]));
                    used[i] = true;
                    break;
                }
            }
        }
        for (size_t i = 0; i < source.size(); ++i)
            if (!used[i]) ordered.push_back(std::move(source[i]));
        // Nexo clips are exported without the *_loop suffix but are cyclic animations.
        for (AnimClip& clip : ordered) {
            if (clip.name == "Idle" || clip.name == "Walk" || clip.name == "Run")
                clip.loop = true;
        }
        in.clips = std::make_shared<const std::vector<AnimClip>>(std::move(ordered));
    }

    // ---- joint matrix texture buffer (RGBA32F, 4 texels per mat4) ----
    in.jointBuf.assign((size_t)in.jointCount * 16, 0.0f);
    glGenBuffers(1, &in.jointTbo);
    glBindBuffer(GL_TEXTURE_BUFFER, in.jointTbo);
    glBufferData(GL_TEXTURE_BUFFER, (GLsizeiptr)(in.jointBuf.size() * sizeof(float)), nullptr, GL_DYNAMIC_DRAW);
    glGenTextures(1, &in.jointTex);
    glBindTexture(GL_TEXTURE_BUFFER, in.jointTex);
    glTexBuffer(GL_TEXTURE_BUFFER, GL_RGBA32F, in.jointTbo);
    glBindTexture(GL_TEXTURE_BUFFER, 0);
    glBindBuffer(GL_TEXTURE_BUFFER, 0);
    buffers_.push_back(in.jointTbo);

    in.curT = in.defT;
    in.curR = in.defR;
    in.curS = in.defS;
    in.blendT.assign((size_t)in.nodeCount, glm::vec3(0.0f));
    in.blendR.assign((size_t)in.nodeCount, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    in.blendS.assign((size_t)in.nodeCount, glm::vec3(1.0f));
    in.blendT2.assign((size_t)in.nodeCount, glm::vec3(0.0f));
    in.blendR2.assign((size_t)in.nodeCount, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
    in.blendS2.assign((size_t)in.nodeCount, glm::vec3(1.0f));
    in.global.assign(in.nodeCount, glm::mat4(1.0f));

    AssetSummary sum;
    sum.id = id;
    sum.displayName = id;
    sum.file = path;
    sum.place = place;
    sum.nodesTotal = in.nodeCount;
    sum.nodesStatic = asset->nodesStatic;
    sum.nodesOverlay = asset->nodesOverlay;
    sum.nodesPart = asset->nodesPart;
    sum.nodesSeal = asset->nodesSeal;
    sum.nodesProp = asset->nodesProp;
    sum.nodesCol = asset->nodesCol;
    sum.nodesAnchor = asset->nodesAnchor;
    sum.drawItems = (int)asset->items.size();
    sum.tris = asset->triCount;
    sum.colTris = asset->colTris;

    scene.skins.push_back(std::move(in));
    scene.skinById[id] = skinIndex;
    scene.assets.push_back(std::move(sum));
    scene.assetById[id] = (int)scene.assets.size() - 1;
    if (isCharacter) {
        scene.charSkin = skinIndex;
        scene.hasCharacter = true;
    }
    SkinnedInstance& inst = scene.skins[skinIndex];
    poseSkinned(inst);

    std::printf("skinned model loaded: %s\n", path.c_str());
    std::printf("  id=%s nodes=%d joints=%d skinnedItems=%d verts=%d tris=%d colTris=%d morphTargets=%d clips=%zu texture=%s\n",
                inst.id.c_str(), inst.nodeCount, inst.jointCount, asset->skinnedItems, inst.vertCount, inst.triCount,
                inst.colTris, inst.morphTargets, inst.animationClips().size(), tex ? "yes" : "no");
    std::printf("  bounds (mesh bind space, Y-up): min(%.3f, %.3f, %.3f) max(%.3f, %.3f, %.3f)\n",
                inst.boundsMin.x, inst.boundsMin.y, inst.boundsMin.z, inst.boundsMax.x, inst.boundsMax.y, inst.boundsMax.z);
    for (const AnimClip& c : inst.animationClips())
        std::printf("  clip '%s': duration=%.3fs %s channels=%zu\n", c.name.c_str(), c.duration,
                    c.loop ? "loop" : "once", c.channels.size());
    return skinIndex;
}

// ---------------------------------------------------------------------------
// Posing: sample the current clip, build joint matrices, upload the palette, update anchors
// ---------------------------------------------------------------------------
static void sampleClipPose(const AnimClip& clip, float time, std::vector<glm::vec3>& T,
                           std::vector<glm::quat>& R, std::vector<glm::vec3>& S)
{
    const float dur = clip.duration > 1e-5f ? clip.duration : 1.0f;
    float tt = clip.loop ? std::fmod(time, dur) : glm::clamp(time, 0.0f, dur);
    if (tt < 0.0f) tt += dur;
    for (const AnimChannel& c : clip.channels) applyChannel(c, tt, T, R, S);
}

static void computeSkinGlobal(SkinnedInstance& in)
{
    for (int idx : in.topoOrder) {
        glm::quat r = in.curR[idx];
        float rl = glm::length(r);
        r = (rl > 1e-8f) ? r / rl : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
        glm::mat4 local = glm::translate(glm::mat4(1.0f), in.curT[idx]) *
                          glm::mat4_cast(r) *
                          glm::scale(glm::mat4(1.0f), in.curS[idx]);
        int p = in.parent[idx];
        in.global[idx] = (p >= 0 ? in.global[p] : glm::mat4(1.0f)) * local;
    }
}

static glm::quat matRotationQuat(const glm::mat4& m)
{
    glm::mat3 r(m);
    for (int i = 0; i < 3; ++i) {
        const float l = glm::length(r[i]);
        if (l > 1e-8f) r[i] /= l;
    }
    const glm::quat q = glm::quat_cast(r);
    const float ql = glm::length(q);
    return ql > 1e-8f ? q / ql : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
}

static glm::quat rotationVecQuat(const glm::vec3& v)
{
    const float len = glm::length(v);
    if (len < 1e-8f) return glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
    return glm::angleAxis(len, v / len);
}

static glm::vec3 quatDeltaAxisAngle(glm::quat q)
{
    q = glm::normalize(q);
    if (q.w < 0.0f) q = -q;
    const float w = glm::clamp(q.w, -1.0f, 1.0f);
    const float s = std::sqrt(std::max(0.0f, 1.0f - w * w));
    if (s < 1e-5f) return glm::vec3(0.0f);
    return glm::vec3(q.x, q.y, q.z) / s * (2.0f * std::acos(w));
}

// 阶段 B：J_Sec_* 轻量弹簧（根加速度 + 父骨骼角速度 + 重力下垂 → 局部旋转偏移）。
void advanceSecondarySway(SkinnedInstance& in, float dt)
{
    if (!in.secondaryEnabled || in.nodeCount <= 0) return;
    if ((int)in.secGroup.size() != in.nodeCount || (int)in.secSway.size() != in.nodeCount) return;
    const glm::quat qC = matRotationQuat(gltfToWorldMatrix());
    const glm::quat qYaw = glm::angleAxis(in.yaw, glm::vec3(0.0f, 0.0f, 1.0f));
    in.secCurRot.resize((size_t)in.nodeCount);
    for (int i = 0; i < in.nodeCount; ++i)
        in.secCurRot[(size_t)i] = qYaw * qC * matRotationQuat(in.global[(size_t)i]);

    if (in.secReset || (int)in.secPrevRot.size() != in.nodeCount) {
        in.secPrevRot = in.secCurRot;
        in.secPrevPlace = in.place;
        in.secPrevYaw = in.yaw;
        in.secPrevVel = glm::vec3(0.0f);
        in.secPrevYawVel = 0.0f;
        for (int i = 0; i < in.nodeCount; ++i) {
            in.secSway[(size_t)i] = glm::vec3(0.0f);
            in.secSwayVel[(size_t)i] = glm::vec3(0.0f);
        }
        in.secReset = false;
        return;
    }
    if (dt > 1e-5f) {
        const glm::vec3 v = (in.place - in.secPrevPlace) / dt;
        glm::vec3 a = (v - in.secPrevVel) / dt;
        const float al = glm::length(a);
        if (al > 60.0f) a = a / al * 60.0f;
        float dyaw = in.yaw - in.secPrevYaw;
        while (dyaw > 3.14159265f) dyaw -= 6.2831853f;
        while (dyaw < -3.14159265f) dyaw += 6.2831853f;
        const float yawRate = glm::clamp(dyaw / dt, -12.0f, 12.0f);
        in.secPrevPlace = in.place;
        in.secPrevYaw = in.yaw;
        in.secPrevVel = v;
        in.secPrevYawVel = yawRate;
        const glm::vec3 effWorld = glm::vec3(0.0f, 0.0f, -9.81f) - a;
        const int subs = std::max(1, std::min(4, (int)std::ceil(dt / (1.0f / 120.0f))));
        const float h = dt / (float)subs;
        for (int i = 0; i < in.nodeCount; ++i) {
            const int gi = in.secGroup[(size_t)i];
            if (gi < 0 || gi >= (int)game::SecondaryGroup::Count) continue;
            const game::SecondaryGroupCfg& gc = in.secondaryCfg.groups[gi];
            const glm::quat qInv = glm::conjugate(in.secCurRot[(size_t)i]);
            glm::vec3 omegaParent(0.0f);
            const int p = in.parent[(size_t)i];
            if (p >= 0) {
                const glm::quat qd = in.secCurRot[(size_t)p] * glm::conjugate(in.secPrevRot[(size_t)p]);
                omegaParent = quatDeltaAxisAngle(qd) / dt;
                const float ol = glm::length(omegaParent);
                if (ol > 20.0f) omegaParent = omegaParent / ol * 20.0f;
            }
            const glm::vec3 omegaWorld = omegaParent + glm::vec3(0.0f, 0.0f, yawRate);
            const glm::vec3 effLocal = glm::rotate(qInv, effWorld);
            const glm::vec3 omegaLocal = glm::rotate(qInv, omegaWorld);
            const float maxRad = glm::radians(gc.maxAngleDeg);
            glm::vec3 target(effLocal.z, 0.0f, -effLocal.x);
            target *= 0.010f;
            target += glm::vec3(-omegaLocal.z, 0.0f, omegaLocal.x) * 0.05f;
            const float tl = glm::length(target);
            if (tl > maxRad) target = target / tl * maxRad;
            glm::vec3 sway = in.secSway[(size_t)i];
            glm::vec3 vel = in.secSwayVel[(size_t)i];
            for (int s = 0; s < subs; ++s) {
                vel += (gc.stiffness * (target - sway) - gc.damping * vel) * h;
                sway += vel * h;
            }
            const float sl = glm::length(sway);
            if (sl > maxRad) {
                sway = sway / sl * maxRad;
                vel *= 0.5f;
            }
            in.secSway[(size_t)i] = sway;
            in.secSwayVel[(size_t)i] = vel;
        }
        in.secPrevRot = in.secCurRot;
    }

    bool any = false;
    for (int i = 0; i < in.nodeCount; ++i) {
        if (in.secGroup[(size_t)i] < 0) continue;
        const glm::vec3& sw = in.secSway[(size_t)i];
        if (glm::length(sw) > 1e-7f) {
            in.curR[(size_t)i] = glm::normalize(in.curR[(size_t)i] * rotationVecQuat(sw));
            any = true;
        }
    }
    if (any) computeSkinGlobal(in);
}

static void poseSkinnedInternal(SkinnedInstance& in, float secDt)
{
    if (in.nodeCount == 0) return;
    const std::vector<AnimClip>& clips = in.animationClips();
    in.curT = in.defT;
    in.curR = in.defR;
    in.curS = in.defS;

    if (in.curClip >= 0 && in.curClip < (int)clips.size())
        sampleClipPose(clips[(size_t)in.curClip], in.curTime, in.curT, in.curR, in.curS);

    // 阶段 B：交叉淡入（prevClip < 0 或 fade01 >= 1 时完全不走）。
    if (in.prevClip >= 0 && in.prevClip < (int)clips.size() && in.fade01 < 0.9999f) {
        in.blendT = in.defT;
        in.blendR = in.defR;
        in.blendS = in.defS;
        sampleClipPose(clips[(size_t)in.prevClip], in.prevTime, in.blendT, in.blendR, in.blendS);
        const float t = glm::clamp(in.fade01, 0.0f, 1.0f);
        for (int i = 0; i < in.nodeCount; ++i) {
            in.curT[(size_t)i] = glm::mix(in.blendT[(size_t)i], in.curT[(size_t)i], t);
            in.curS[(size_t)i] = glm::mix(in.blendS[(size_t)i], in.curS[(size_t)i], t);
            glm::quat qa = in.blendR[(size_t)i];
            glm::quat qb = in.curR[(size_t)i];
            const float la = glm::length(qa), lb = glm::length(qb);
            qa = la > 1e-8f ? qa / la : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            qb = lb > 1e-8f ? qb / lb : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            in.curR[(size_t)i] = glm::normalize(glm::slerp(qa, qb, t));
        }
    }

    // 阶段 B：上半身叠加层（按 upperMask 只混合脊柱及以上节点）。
    if (in.overlayClip >= 0 && in.overlayClip < (int)clips.size() && in.overlayWeight > 1e-4f &&
        !in.upperMask.empty()) {
        in.blendT2 = in.defT;
        in.blendR2 = in.defR;
        in.blendS2 = in.defS;
        sampleClipPose(clips[(size_t)in.overlayClip], in.overlayTime, in.blendT2, in.blendR2, in.blendS2);
        for (int i = 0; i < in.nodeCount; ++i) {
            const float mask = i < (int)in.upperMask.size() ? in.upperMask[(size_t)i] : 0.0f;
            const float w = glm::clamp(in.overlayWeight * mask, 0.0f, 1.0f);
            if (w <= 1e-4f) continue;
            in.curT[(size_t)i] = glm::mix(in.curT[(size_t)i], in.blendT2[(size_t)i], w);
            in.curS[(size_t)i] = glm::mix(in.curS[(size_t)i], in.blendS2[(size_t)i], w);
            glm::quat qa = in.curR[(size_t)i];
            glm::quat qb = in.blendR2[(size_t)i];
            const float la = glm::length(qa), lb = glm::length(qb);
            qa = la > 1e-8f ? qa / la : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            qb = lb > 1e-8f ? qb / lb : glm::quat(1.0f, 0.0f, 0.0f, 0.0f);
            in.curR[(size_t)i] = glm::normalize(glm::slerp(qa, qb, w));
        }
    }

    computeSkinGlobal(in);

    // 阶段 B：次级摆动（dt=0 时冻结积分但仍保留已有摆幅，避免暂停 / 顿帧瞬间弹回）。
    if (in.secondaryEnabled && in.secondaryCfg.enabled) advanceSecondarySway(in, secDt);

    for (int j = 0; j < in.jointCount; ++j) {
        glm::mat4 m = in.global[in.joints[j]] * in.ibm[j];
        std::memcpy(&in.jointBuf[(size_t)j * 16], &m[0][0], 16 * sizeof(float));
    }
    glBindBuffer(GL_TEXTURE_BUFFER, in.jointTbo);
    glBufferSubData(GL_TEXTURE_BUFFER, 0, (GLsizeiptr)(in.jointBuf.size() * sizeof(float)), in.jointBuf.data());
    glBindBuffer(GL_TEXTURE_BUFFER, 0);

    if (!in.anchors.empty()) {
        glm::mat4 root = glm::translate(glm::mat4(1.0f), in.place) *
                         glm::rotate(glm::mat4(1.0f), in.yaw, glm::vec3(0, 0, 1)) * gltfToWorldMatrix();
        for (BoundAnchor& a : in.anchors)
            a.world = glm::vec3(root * in.global[a.node] * glm::vec4(0.0f, 0.0f, 0.0f, 1.0f));
    }
}

void SceneRenderer::poseSkinned(SkinnedInstance& in)
{
    poseSkinnedInternal(in, 0.0f);
}

void SceneRenderer::resetSecondary(SkinnedInstance& in)
{
    in.secReset = true;
    for (glm::vec3& v : in.secSway) v = glm::vec3(0.0f);
    for (glm::vec3& v : in.secSwayVel) v = glm::vec3(0.0f);
    in.secPrevPlace = in.place;
    in.secPrevYaw = in.yaw;
    in.secPrevVel = glm::vec3(0.0f);
    in.secPrevYawVel = 0.0f;
}

void SceneRenderer::updateSkinned(SkinnedInstance& in, float dt)
{
    if (in.curClip >= 0 && in.curClip < (int)in.animationClips().size()) {
        const AnimClip& clip = in.animationClips()[in.curClip];
        if (in.playing) {
            in.curTime += dt * in.speed;
            if (!clip.loop && in.curTime >= clip.duration) {
                in.curTime = clip.duration;
                in.playing = false;
                in.finished = true;
            }
        }
    }
    poseSkinnedInternal(in, dt);
}

void SceneRenderer::updateCharacter(Scene& scene, int clipIndex, float time)
{
    if (scene.charSkin < 0) return;
    SkinnedInstance& in = scene.skins[scene.charSkin];
    in.curClip = clipIndex;
    in.curTime = time;
    in.playing = false;
    poseSkinned(in);
}

// ---------------------------------------------------------------------------
// Draw passes
// ---------------------------------------------------------------------------
bool SceneRenderer::loadVfxTextures(const std::string& dir, std::string& err)
{
    err.clear();
    std::vector<unsigned char> pixels(static_cast<size_t>(kVfxTexSize) * kVfxTexSize * 4 * game::kVfxTexCount, 0);
    int missing = 0;
    for (int layer = 0; layer < game::kVfxTexCount; ++layer) {
        unsigned char* dst = pixels.data() + static_cast<size_t>(layer) * kVfxTexSize * kVfxTexSize * 4;
        const std::string path = dir + "/" + kVfxTexFiles[layer];
        int w = 0, h = 0, comp = 0;
        unsigned char* src = stbi_load(path.c_str(), &w, &h, &comp, 4);
        if (src && w == kVfxTexSize && h == kVfxTexSize) {
            std::memcpy(dst, src, static_cast<size_t>(kVfxTexSize) * kVfxTexSize * 4);
            stbi_image_free(src);
            continue;
        }
        if (src) stbi_image_free(src);
        ++missing;
        // 兜底：程序化柔边光斑（缺失纹理时仍能看到发光效果）。
        for (int y = 0; y < kVfxTexSize; ++y) {
            for (int x = 0; x < kVfxTexSize; ++x) {
                const float dx = (x + 0.5f) / kVfxTexSize * 2.0f - 1.0f;
                const float dy = (y + 0.5f) / kVfxTexSize * 2.0f - 1.0f;
                const float r = std::sqrt(dx * dx + dy * dy);
                const float a = std::max(0.0f, 1.0f - r);
                unsigned char* px = dst + (static_cast<size_t>(y) * kVfxTexSize + x) * 4;
                px[0] = px[1] = px[2] = 255;
                px[3] = static_cast<unsigned char>(std::clamp(a * a * 255.0f, 0.0f, 255.0f));
            }
        }
    }
    if (missing > 0)
        err = "vfx textures missing/fallback: " + std::to_string(missing) + " / " +
              std::to_string(game::kVfxTexCount);

    if (!vfxTexArray_) glGenTextures(1, &vfxTexArray_);
    glBindTexture(GL_TEXTURE_2D_ARRAY, vfxTexArray_);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, kVfxTexSize, kVfxTexSize, game::kVfxTexCount, 0,
                 GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    return missing == 0;
}

bool SceneRenderer::loadGlyphTextures(std::string& err)
{
    err.clear();
    std::vector<unsigned char> pixels;
    game::generateGlyphTextures(pixels);
    const size_t expected = static_cast<size_t>(game::kGlyphTexSize) * game::kGlyphTexSize * 4 *
                            game::kGlyphLayerCount;
    if (pixels.size() != expected) {
        err = "glyph texture generator returned unexpected size";
        return false;
    }
    // 清理此前残留错误，确保下面的错误检测只针对本次上传。
    while (glGetError() != GL_NO_ERROR) {}
    if (!glyphTexArray_) glGenTextures(1, &glyphTexArray_);
    if (!glyphTexArray_) {
        err = "glyph texture array allocation returned 0";
        return false;
    }
    glBindTexture(GL_TEXTURE_2D_ARRAY, glyphTexArray_);
    glTexImage3D(GL_TEXTURE_2D_ARRAY, 0, GL_RGBA8, game::kGlyphTexSize, game::kGlyphTexSize,
                 game::kGlyphLayerCount, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels.data());
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MIN_FILTER, GL_LINEAR_MIPMAP_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
    glTexParameteri(GL_TEXTURE_2D_ARRAY, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
    glGenerateMipmap(GL_TEXTURE_2D_ARRAY);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    const GLenum glErr = glGetError();
    if (glErr != GL_NO_ERROR) {
        glDeleteTextures(1, &glyphTexArray_);
        glyphTexArray_ = 0;
        err = "glyph texture upload GL error 0x" + std::to_string(static_cast<unsigned>(glErr));
        return false;
    }
    return true;
}

void SceneRenderer::draw(Scene& scene, const FrameState& st)
{
    if (programs_.size() < 5) return;
    lastDrawnTris = 0;
    lastDrawnItems = 0;

    drawShadowPass(scene, st);
    drawSkyPass(st);
    drawScenePass(scene, st, st.shadowsEnabled);
    drawTransparentPass(scene, st, st.shadowsEnabled);
    drawVfxPass(st);
    drawRibbonPass(st);
    drawGlyphPass(st);
    drawGlowPass(st);

    glActiveTexture(GL_TEXTURE2);
    glBindTexture(GL_TEXTURE_BUFFER, 0);
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, 0);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D, 0);
    glBindVertexArray(0);
    glUseProgram(0);
}

void SceneRenderer::drawShadowPass(Scene& scene, const FrameState& st)
{
    if (!st.shadowsEnabled) return;
    const GLuint prog = programs_[2];

    glBindFramebuffer(GL_FRAMEBUFFER, shadowFbo_);
    glViewport(0, 0, shadowSize_, shadowSize_);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);

    glUseProgram(prog);
    glUniformMatrix4fv(shadowU_.lightVP, 1, GL_FALSE, &st.shadowVP[0][0]);
    glActiveTexture(GL_TEXTURE2);
    glEnable(GL_POLYGON_OFFSET_FILL);
    glPolygonOffset(2.5f, 4.0f);

    int boundSkin = -2;
    for (const DrawItem& it : scene.items) {
        if (it.kind == Kind::Grass || it.kind == Kind::Water) continue; // no grass/water shadows
        glm::mat4 model;
        float overlayAlpha = 1.0f;
        if (!resolveItem(scene, it, st, model, overlayAlpha)) continue;
        if (it.alphaMode == AlphaMode::Blend && (it.blendHasAlpha || it.texture != 0 || overlayAlpha < 0.999f))
            continue; // translucent or faded items do not cast opaque shadows
        glUniformMatrix4fv(shadowU_.model, 1, GL_FALSE, &model[0][0]);
        glUniform1i(shadowU_.skinned, it.skinIndex >= 0 ? 1 : 0);
        if (it.skinIndex != boundSkin) {
            glBindTexture(GL_TEXTURE_BUFFER, it.skinIndex >= 0 ? scene.skins[it.skinIndex].jointTex : 0);
            boundSkin = it.skinIndex;
        }
        glBindVertexArray(it.vao);
        glDrawElements(GL_TRIANGLES, it.indexCount, GL_UNSIGNED_INT, nullptr);
    }
    glDisable(GL_POLYGON_OFFSET_FILL);
}

void SceneRenderer::drawSkyPass(const FrameState& st)
{
    glBindFramebuffer(GL_FRAMEBUFFER, st.targetFbo);
    glViewport(0, 0, st.viewportW, st.viewportH);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClear(GL_DEPTH_BUFFER_BIT);

    glDepthMask(GL_FALSE);
    glDisable(GL_DEPTH_TEST);
    const GLuint prog = programs_[1];
    glUseProgram(prog);
    glm::mat4 invVP = glm::inverse(st.viewProj);
    glUniformMatrix4fv(skyU_.invViewProj, 1, GL_FALSE, &invVP[0][0]);
    glUniform3fv(skyU_.sunDir, 1, &st.sunDir.x);
    glUniform3fv(skyU_.sunColor, 1, &st.sunColor.x);
    glUniform3fv(skyU_.skyTop, 1, &st.skyTop.x);
    glUniform3fv(skyU_.skyHorizon, 1, &st.skyHorizon.x);
    glBindVertexArray(skyVao_);
    glDrawArrays(GL_TRIANGLES, 0, 3);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

void SceneRenderer::drawScenePass(Scene& scene, const FrameState& st, bool shadowOn)
{
    const GLuint prog = programs_[0];
    glUseProgram(prog);
    glUniformMatrix4fv(mainU_.viewProj, 1, GL_FALSE, &st.viewProj[0][0]);
    glUniform3fv(mainU_.camPos, 1, &st.camPos.x);
    glUniform3fv(mainU_.sunDir, 1, &st.sunDir.x);
    glUniform3fv(mainU_.sunColor, 1, &st.sunColor.x);
    glUniform3fv(mainU_.skyColor, 1, &st.skyColor.x);
    glUniform3fv(mainU_.groundColor, 1, &st.groundColor.x);
    glUniform3fv(mainU_.fogColor, 1, &st.fogColor.x);
    glUniform1f(mainU_.fogDensity, st.fogDensity);
    glUniform1f(mainU_.time, st.time);
    glUniform2fv(mainU_.grassWindDir, 1, &st.grassWindDir.x);
    glUniform1f(mainU_.grassGust, st.grassGust);
    {
        const int gc = glm::clamp(st.grassCharCount, 0, FrameState::kMaxGrassCharSpots);
        glUniform1i(mainU_.grassCharCount, gc);
        if (gc > 0) glUniform4fv(mainU_.grassCharSpots, gc, &st.grassCharSpots[0].x);
    }
    glUniformMatrix4fv(mainU_.shadowVP, 1, GL_FALSE, &st.shadowVP[0][0]);
    glUniform1i(mainU_.shadowOn, shadowOn ? 1 : 0);

    int lc = glm::clamp(st.lightCount, 0, kMaxPointLights);
    glUniform1i(mainU_.lightCount, lc);
    if (lc > 0) {
        glUniform3fv(mainU_.lightPos, lc, &st.lightPos[0].x);
        glUniform3fv(mainU_.lightColor, lc, &st.lightColor[0].x);
        glUniform1fv(mainU_.lightRadius, lc, &st.lightRadius[0]);
    }

    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadowTex_);

    int boundSkin = -2;
    int boundTex = -1;
    for (const DrawItem& it : scene.items) {
        glm::mat4 model;
        float overlayAlpha = 1.0f;
        if (!resolveItem(scene, it, st, model, overlayAlpha)) continue;
        // True translucent BLEND items (vertex alpha < 1, textured alpha cut-out, or overlay faded below 1)
        // go to the transparent pass; BLEND materials with alpha = 1 stay in the opaque pass (depth + shadows).
        if (it.alphaMode == AlphaMode::Blend && (it.blendHasAlpha || it.texture != 0 || overlayAlpha < 0.999f)) continue;
        glm::vec3 tint(1.0f), emissive(0.0f);
        resolveNodeStyle(scene, it, st, tint, emissive);
        tint *= it.baseColor;

        glUniformMatrix4fv(mainU_.model, 1, GL_FALSE, &model[0][0]);
        glUniform1i(mainU_.mode, (int)it.kind);
        glUniform1i(mainU_.skinned, it.skinIndex >= 0 ? 1 : 0);
        glUniform1i(mainU_.useVColor, it.hasVColor ? 1 : 0);
        glUniform1i(mainU_.useTex, it.texture != 0 ? 1 : 0);
        glUniform1f(mainU_.rough, it.rough);
        glUniform1i(mainU_.alphaMode, (int)it.alphaMode);
        glUniform1f(mainU_.overlayAlpha, overlayAlpha);
        glUniform3fv(mainU_.tint, 1, &tint.x);
        glUniform3fv(mainU_.emissive, 1, &emissive.x);

        if (it.skinIndex != boundSkin) {
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_BUFFER, it.skinIndex >= 0 ? scene.skins[it.skinIndex].jointTex : 0);
            boundSkin = it.skinIndex;
        }
        if ((int)it.texture != boundTex) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, it.texture);
            boundTex = (int)it.texture;
        }

        if (it.kind == Kind::Seal || it.isSeal) {
            glUniform3fv(mainU_.sealColor, 1, &it.sealColor.x);
            glUniform1f(mainU_.sealIntensity, (it.sealOwner >= 0 && st.clean[it.sealOwner]) ? 2.8f : ((it.sealOwner >= 0 && st.sealBroken[it.sealOwner]) ? 1.7f : 0.10f));
        }

        glBindVertexArray(it.vao);
        glDrawElements(GL_TRIANGLES, it.indexCount, GL_UNSIGNED_INT, nullptr);

        lastDrawnItems++;
        lastDrawnTris += it.indexCount / 3;
    }
}

// Transparent pass (M1c): blend items (M_Corrupt haze/roots, Shade, etc.) sorted back-to-front,
// depth-tested against the opaque scene, no depth writes, standard alpha blending.
void SceneRenderer::drawTransparentPass(Scene& scene, const FrameState& st, bool shadowOn)
{
    struct TransparentDraw {
        const DrawItem* item = nullptr;
        glm::mat4 model{1.0f};
        float overlayAlpha = 1.0f;
        float dist2 = 0.0f;
        int order = 0;   // stable tie-break for layers at the same distance (VRoid face layers)
    };
    std::vector<TransparentDraw> draws;
    int drawOrder = 0;
    for (const DrawItem& it : scene.items) {
        const int thisOrder = drawOrder++;
        if (it.alphaMode != AlphaMode::Blend) continue;
        glm::mat4 model;
        float overlayAlpha = 1.0f;
        if (!resolveItem(scene, it, st, model, overlayAlpha)) continue;
        // visually opaque -> opaque pass（贴图 alpha 的 BLEND 材质也属于真透明）
        if (!(it.blendHasAlpha || it.texture != 0 || overlayAlpha < 0.999f)) continue;
        // Static glTF meshes bake positions into vertices and keep node origins at zero, so sort
        // them by the primitive's local AABB center. Skinned primitives use joint-space vertices;
        // retain their root-origin approximation until posed bounds are available.
        const glm::vec3 localCenter = it.skinIndex >= 0 ? glm::vec3(0.0f) : it.boundsCenter;
        const glm::vec3 center = glm::vec3(model * glm::vec4(localCenter, 1.0f));
        TransparentDraw d;
        d.item = &it;
        d.model = model;
        d.overlayAlpha = overlayAlpha;
        d.dist2 = glm::length2(st.camPos - center);
        d.order = thisOrder;
        draws.push_back(d);
    }
    if (draws.empty() && st.waterPlanes.empty()) return;
    std::sort(draws.begin(), draws.end(), [](const TransparentDraw& a, const TransparentDraw& b) {
        if (a.dist2 != b.dist2) return a.dist2 > b.dist2;   // farthest first
        return a.order < b.order;
    });

    const GLuint prog = programs_[0];
    glUseProgram(prog);
    glUniformMatrix4fv(mainU_.viewProj, 1, GL_FALSE, &st.viewProj[0][0]);
    glUniform3fv(mainU_.camPos, 1, &st.camPos.x);
    glUniform3fv(mainU_.sunDir, 1, &st.sunDir.x);
    glUniform3fv(mainU_.sunColor, 1, &st.sunColor.x);
    glUniform3fv(mainU_.skyColor, 1, &st.skyColor.x);
    glUniform3fv(mainU_.groundColor, 1, &st.groundColor.x);
    glUniform3fv(mainU_.fogColor, 1, &st.fogColor.x);
    glUniform1f(mainU_.fogDensity, st.fogDensity);
    glUniform1f(mainU_.time, st.time);
    glUniform2fv(mainU_.grassWindDir, 1, &st.grassWindDir.x);
    glUniform1f(mainU_.grassGust, st.grassGust);
    {
        const int gc = glm::clamp(st.grassCharCount, 0, FrameState::kMaxGrassCharSpots);
        glUniform1i(mainU_.grassCharCount, gc);
        if (gc > 0) glUniform4fv(mainU_.grassCharSpots, gc, &st.grassCharSpots[0].x);
    }
    glUniformMatrix4fv(mainU_.shadowVP, 1, GL_FALSE, &st.shadowVP[0][0]);
    glUniform1i(mainU_.shadowOn, shadowOn ? 1 : 0);
    const int lc = glm::clamp(st.lightCount, 0, kMaxPointLights);
    glUniform1i(mainU_.lightCount, lc);
    if (lc > 0) {
        glUniform3fv(mainU_.lightPos, lc, &st.lightPos[0].x);
        glUniform3fv(mainU_.lightColor, lc, &st.lightColor[0].x);
        glUniform1fv(mainU_.lightRadius, lc, &st.lightRadius[0]);
    }
    glActiveTexture(GL_TEXTURE1);
    glBindTexture(GL_TEXTURE_2D, shadowTex_);

    glEnable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
    glDepthMask(GL_FALSE);

    int boundSkin = -2;
    int boundTex = -1;
    for (const TransparentDraw& d : draws) {
        const DrawItem& it = *d.item;
        glm::vec3 tint(1.0f), emissive(0.0f);
        resolveNodeStyle(scene, it, st, tint, emissive);
        tint *= it.baseColor;
        glUniformMatrix4fv(mainU_.model, 1, GL_FALSE, &d.model[0][0]);
        glUniform1i(mainU_.mode, (int)it.kind);
        glUniform1i(mainU_.skinned, it.skinIndex >= 0 ? 1 : 0);
        glUniform1i(mainU_.useVColor, it.hasVColor ? 1 : 0);
        glUniform1i(mainU_.useTex, it.texture != 0 ? 1 : 0);
        glUniform1f(mainU_.rough, it.rough);
        glUniform1i(mainU_.alphaMode, (int)AlphaMode::Blend);
        glUniform1f(mainU_.overlayAlpha, d.overlayAlpha);
        glUniform3fv(mainU_.tint, 1, &tint.x);
        glUniform3fv(mainU_.emissive, 1, &emissive.x);
        if (it.kind == Kind::Seal || it.isSeal) {
            glUniform3fv(mainU_.sealColor, 1, &it.sealColor.x);
            glUniform1f(mainU_.sealIntensity, (it.sealOwner >= 0 && st.clean[it.sealOwner]) ? 2.8f : ((it.sealOwner >= 0 && st.sealBroken[it.sealOwner]) ? 1.7f : 0.10f));
        }
        if (it.skinIndex != boundSkin) {
            glActiveTexture(GL_TEXTURE2);
            glBindTexture(GL_TEXTURE_BUFFER, it.skinIndex >= 0 ? scene.skins[it.skinIndex].jointTex : 0);
            boundSkin = it.skinIndex;
        }
        if ((int)it.texture != boundTex) {
            glActiveTexture(GL_TEXTURE0);
            glBindTexture(GL_TEXTURE_2D, it.texture);
            boundTex = (int)it.texture;
        }
        glBindVertexArray(it.vao);
        glDrawElements(GL_TRIANGLES, it.indexCount, GL_UNSIGNED_INT, nullptr);
        lastDrawnItems++;
        lastDrawnTris += it.indexCount / 3;
    }

    // M4：程序化水面片（透明 pass，lit 着色 + 顶点 alpha × overlayAlpha）。
    if (!st.waterPlanes.empty() && waterVao_) {
        const glm::vec3 zeroEmissive(0.0f);
        glUniform1i(mainU_.skinned, 0);
        glUniform1i(mainU_.useVColor, 1);
        glUniform1i(mainU_.useTex, 0);
        glUniform1i(mainU_.mode, (int)Kind::Lit);
        glUniform1f(mainU_.rough, 0.12f);
        glUniform1i(mainU_.alphaMode, (int)AlphaMode::Blend);
        glUniform3fv(mainU_.emissive, 1, &zeroEmissive.x);
        glActiveTexture(GL_TEXTURE0);
        glBindTexture(GL_TEXTURE_2D, 0);
        glBindVertexArray(waterVao_);
        for (const WaterPlane& wp : st.waterPlanes) {
            const glm::mat4 model = glm::translate(glm::mat4(1.0f), wp.center) *
                                    glm::scale(glm::mat4(1.0f), glm::vec3(wp.halfSize.x, wp.halfSize.y, 1.0f));
            glUniformMatrix4fv(mainU_.model, 1, GL_FALSE, &model[0][0]);
            glUniform1f(mainU_.overlayAlpha, glm::clamp(wp.alpha, 0.0f, 1.0f));
            glUniform3fv(mainU_.tint, 1, &wp.color.x);
            glDrawElements(GL_TRIANGLES, 6, GL_UNSIGNED_INT, nullptr);
            lastDrawnItems++;
            lastDrawnTris += 2;
        }
    }

    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

void SceneRenderer::drawVfxPass(const FrameState& st)
{
    if (st.vfxSprites.empty() && st.vfxBeams.empty()) return;
    if (!vfxVao_ || !vfxTexArray_ || programs_.size() < 5) return;

    const glm::mat4 invVP = glm::inverse(st.viewProj);
    const glm::vec3 camRight = glm::normalize(glm::vec3(invVP[0]));
    const glm::vec3 camUp = glm::normalize(glm::vec3(invVP[1]));
    const glm::vec3 camPos = glm::vec3(invVP[3]);

    std::vector<VfxVert> verts;
    verts.reserve((st.vfxSprites.size() + st.vfxBeams.size()) * 6);
    size_t alphaEnd = 0;

    auto pushQuad = [&verts](const glm::vec3& p0, const glm::vec2& uv0, const glm::vec3& p1,
                             const glm::vec2& uv1, const glm::vec3& p2, const glm::vec2& uv2,
                             const glm::vec3& p3, const glm::vec2& uv3, const glm::vec4& color, float layer) {
        verts.push_back(VfxVert{p0, uv0, color, layer});
        verts.push_back(VfxVert{p1, uv1, color, layer});
        verts.push_back(VfxVert{p2, uv2, color, layer});
        verts.push_back(VfxVert{p0, uv0, color, layer});
        verts.push_back(VfxVert{p2, uv2, color, layer});
        verts.push_back(VfxVert{p3, uv3, color, layer});
    };

    // 1) alpha 混合（烟尘）先画，2) 加法发光后画。
    for (int pass = 0; pass < 2; ++pass) {
        const bool wantAdditive = (pass == 1);
        for (const game::VfxSprite& s : st.vfxSprites) {
            if (s.additive != wantAdditive) continue;
            const float hw = s.size.x * 0.5f;
            const float hh = s.size.y * 0.5f;
            const float layer = static_cast<float>(s.tex);
            if (s.flat) {
                const float c = std::cos(s.rot), sn = std::sin(s.rot);
                const glm::vec3 u(c * hw, sn * hw, 0.0f);
                const glm::vec3 v(-sn * hh, c * hh, 0.0f);
                pushQuad(s.pos - u - v, {0.0f, 1.0f}, s.pos + u - v, {1.0f, 1.0f}, s.pos + u + v, {1.0f, 0.0f},
                         s.pos - u + v, {0.0f, 0.0f}, s.color, layer);
            } else {
                const float c = std::cos(s.rot), sn = std::sin(s.rot);
                const glm::vec3 R = camRight * c + camUp * sn;
                const glm::vec3 U = -camRight * sn + camUp * c;
                pushQuad(s.pos - R * hw + U * hh, {0.0f, 0.0f}, s.pos + R * hw + U * hh, {1.0f, 0.0f},
                         s.pos + R * hw - U * hh, {1.0f, 1.0f}, s.pos - R * hw - U * hh, {0.0f, 1.0f},
                         s.color, layer);
            }
        }
        for (const game::VfxBeam& b : st.vfxBeams) {
            if (b.additive != wantAdditive) continue;
            const glm::vec3 d = b.b - b.a;
            const float len = glm::length(d);
            if (len < 1.0e-4f) continue;
            const glm::vec3 dir = d / len;
            const glm::vec3 mid = (b.a + b.b) * 0.5f;
            glm::vec3 toCam = camPos - mid;
            const float cl = glm::length(toCam);
            toCam = cl > 1.0e-4f ? toCam / cl : camUp;
            glm::vec3 side = glm::cross(dir, toCam);
            const float sl = glm::length(side);
            side = sl > 1.0e-4f ? side / sl : camRight;
            const glm::vec3 aL = b.a - side * (b.widthA * 0.5f);
            const glm::vec3 aR = b.a + side * (b.widthA * 0.5f);
            const glm::vec3 bR = b.b + side * (b.widthB * 0.5f);
            const glm::vec3 bL = b.b - side * (b.widthB * 0.5f);
            // u 横跨带宽、v 沿长度（a 处 v=1 = 贴图底部，b 处 v=0 = 贴图顶部）：
            // 适配竖向贴图（火焰束 / 火舌 / 闪电藤蔓）从施法手部向末端喷射。
            pushQuad(aL, {0.0f, 1.0f}, aR, {1.0f, 1.0f}, bR, {1.0f, 0.0f}, bL, {0.0f, 0.0f}, b.color,
                     static_cast<float>(b.tex));
        }
        if (pass == 0) alphaEnd = verts.size();
    }
    if (verts.empty()) return;
    const size_t total = verts.size();

    const GLuint prog = programs_[4];
    glUseProgram(prog);
    glUniformMatrix4fv(vfxU_.viewProj, 1, GL_FALSE, &st.viewProj[0][0]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, vfxTexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vfxVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(VfxVert)), verts.data(),
                 GL_DYNAMIC_DRAW);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vfxVao_);
    if (alphaEnd > 0) {
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(alphaEnd));
    }
    if (total > alphaEnd) {
        glBlendFunc(GL_ONE, GL_ONE);
        glDrawArrays(GL_TRIANGLES, static_cast<GLsizei>(alphaEnd), static_cast<GLsizei>(total - alphaEnd));
    }
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

// P5：折线 Ribbon（外层 + 内层高光；宽度 taper；寿命 alpha 已由 VfxSystem 计算）。
void SceneRenderer::drawRibbonPass(const FrameState& st)
{
    if (st.vfxRibbons.empty() || !vfxVao_ || !vfxTexArray_ || programs_.size() < 5) return;
    const glm::mat4 invVP = glm::inverse(st.viewProj);
    const glm::vec3 camRight = glm::normalize(glm::vec3(invVP[0]));
    const glm::vec3 camPos = glm::vec3(invVP[3]);

    std::vector<VfxVert> verts;
    auto pushQuad = [&verts](const glm::vec3& p0, const glm::vec2& uv0, const glm::vec3& p1,
                             const glm::vec2& uv1, const glm::vec3& p2, const glm::vec2& uv2,
                             const glm::vec3& p3, const glm::vec2& uv3, const glm::vec4& color, float layer) {
        verts.push_back(VfxVert{p0, uv0, color, layer});
        verts.push_back(VfxVert{p1, uv1, color, layer});
        verts.push_back(VfxVert{p2, uv2, color, layer});
        verts.push_back(VfxVert{p0, uv0, color, layer});
        verts.push_back(VfxVert{p2, uv2, color, layer});
        verts.push_back(VfxVert{p3, uv3, color, layer});
    };
    size_t alphaEnd = 0;
    for (int pass = 0; pass < 2; ++pass) {
        const bool wantAdd = (pass == 1);
        for (const game::VfxRibbon& rb : st.vfxRibbons) {
            if (rb.additive != wantAdd) continue;
            const int n = static_cast<int>(rb.points.size());
            if (n < 2) continue;
            const float layer = static_cast<float>(rb.tex);
            for (int i = 0; i + 1 < n; ++i) {
                const glm::vec3 p0 = rb.points[static_cast<size_t>(i)];
                const glm::vec3 p1 = rb.points[static_cast<size_t>(i + 1)];
                const glm::vec3 seg = p1 - p0;
                const float len = glm::length(seg);
                if (len < 1.0e-5f) continue;
                const glm::vec3 segDir = seg / len;
                const glm::vec3 mid = (p0 + p1) * 0.5f;
                glm::vec3 toCam = camPos - mid;
                const float cl = glm::length(toCam);
                toCam = cl > 1.0e-4f ? toCam / cl : glm::vec3(0.0f, 0.0f, 1.0f);
                glm::vec3 side = glm::cross(segDir, toCam);
                const float sl = glm::length(side);
                side = sl > 1.0e-4f ? side / sl : camRight;
                const float t0 = static_cast<float>(i) / static_cast<float>(n - 1);
                const float t1 = static_cast<float>(i + 1) / static_cast<float>(n - 1);
                const float w0 = glm::mix(rb.widthStart, rb.widthEnd, t0) * 0.5f;
                const float w1 = glm::mix(rb.widthStart, rb.widthEnd, t1) * 0.5f;
                // 纵向起止颜色渐变（colorEnd.a=0 时保持纯色）。
                const glm::vec4 col0 = rb.colorEnd.a > 0.0f ? glm::mix(rb.color, rb.colorEnd, t0) : rb.color;
                const glm::vec4 col1 = rb.colorEnd.a > 0.0f ? glm::mix(rb.color, rb.colorEnd, t1) : rb.color;
                verts.push_back(VfxVert{p0 - side * w0, {0.0f, t0}, col0, layer});
                verts.push_back(VfxVert{p0 + side * w0, {1.0f, t0}, col0, layer});
                verts.push_back(VfxVert{p1 + side * w1, {1.0f, t1}, col1, layer});
                verts.push_back(VfxVert{p0 - side * w0, {0.0f, t0}, col0, layer});
                verts.push_back(VfxVert{p1 + side * w1, {1.0f, t1}, col1, layer});
                verts.push_back(VfxVert{p1 - side * w1, {0.0f, t1}, col1, layer});
                if (rb.coreColor.a > 0.005f) {
                    const float cw0 = w0 * 0.42f;
                    const float cw1 = w1 * 0.42f;
                    pushQuad(p0 - side * cw0, {0.0f, t0}, p0 + side * cw0, {1.0f, t0},
                             p1 + side * cw1, {1.0f, t1}, p1 - side * cw1, {0.0f, t1}, rb.coreColor,
                             layer);
                }
            }
        }
        if (pass == 0) alphaEnd = verts.size();
    }
    if (verts.empty()) return;
    const size_t total = verts.size();
    glUseProgram(programs_[4]);
    glUniformMatrix4fv(vfxU_.viewProj, 1, GL_FALSE, &st.viewProj[0][0]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, vfxTexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vfxVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(VfxVert)), verts.data(),
                 GL_DYNAMIC_DRAW);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vfxVao_);
    if (alphaEnd > 0) {
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(alphaEnd));
    }
    if (total > alphaEnd) {
        glBlendFunc(GL_ONE, GL_ONE);
        glDrawArrays(GL_TRIANGLES, static_cast<GLsizei>(alphaEnd),
                     static_cast<GLsizei>(total - alphaEnd));
    }
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

// P5：法阵 glyph（独立 512×512×4 纹理数组；平面/公告板四边形）。
void SceneRenderer::drawGlyphPass(const FrameState& st)
{
    if (st.vfxGlyphs.empty() || !vfxVao_ || !glyphTexArray_ || programs_.size() < 5) return;
    const glm::mat4 invVP = glm::inverse(st.viewProj);
    const glm::vec3 camRight = glm::normalize(glm::vec3(invVP[0]));
    const glm::vec3 camUp = glm::normalize(glm::vec3(invVP[1]));

    std::vector<VfxVert> verts;
    auto pushQuad = [&verts](const glm::vec3& p0, const glm::vec3& p1, const glm::vec3& p2,
                             const glm::vec3& p3, const glm::vec4& color, float layer) {
        verts.push_back(VfxVert{p0, {0.0f, 1.0f}, color, layer});
        verts.push_back(VfxVert{p1, {1.0f, 1.0f}, color, layer});
        verts.push_back(VfxVert{p2, {1.0f, 0.0f}, color, layer});
        verts.push_back(VfxVert{p0, {0.0f, 1.0f}, color, layer});
        verts.push_back(VfxVert{p2, {1.0f, 0.0f}, color, layer});
        verts.push_back(VfxVert{p3, {0.0f, 0.0f}, color, layer});
    };
    size_t alphaEnd = 0;
    for (int pass = 0; pass < 2; ++pass) {
        const bool wantAdd = (pass == 1);
        for (const game::VfxGlyph& g : st.vfxGlyphs) {
            if (g.additive != wantAdd) continue;
            const float alpha = std::clamp(g.alpha, 0.0f, 1.0f) * std::clamp(g.color.a, 0.0f, 1.0f);
            if (alpha <= 0.003f || g.size <= 0.001f) continue;
            glm::vec3 axisX, axisY;
            if (g.billboard) {
                axisX = camRight;
                axisY = camUp;
            } else {
                const glm::vec3 n = glm::length(g.normal) > 1.0e-5f ? glm::normalize(g.normal)
                                                                    : glm::vec3(0.0f, 0.0f, 1.0f);
                if (std::fabs(n.z) > 0.95f) {
                    axisX = glm::vec3(1.0f, 0.0f, 0.0f);
                    axisY = glm::vec3(0.0f, 1.0f, 0.0f);
                } else {
                    const glm::vec3 ref(0.0f, 0.0f, 1.0f);
                    axisX = glm::normalize(glm::cross(ref, n));
                    axisY = glm::normalize(glm::cross(n, axisX));
                }
            }
            const float rot = g.rotation;
            const glm::vec3 X = axisX * std::cos(rot) + axisY * std::sin(rot);
            const glm::vec3 Y = -axisX * std::sin(rot) + axisY * std::cos(rot);
            const float prog = std::clamp(g.progress, 0.0f, 1.0f);
            const float half = g.size * 0.5f * (0.9f + 0.1f * prog);
            const glm::vec4 col(g.color.r, g.color.g, g.color.b, alpha);
            const float layer = static_cast<float>(std::min<unsigned>(g.layer, 3u));
            pushQuad(g.pos - X * half - Y * half, g.pos + X * half - Y * half,
                     g.pos + X * half + Y * half, g.pos - X * half + Y * half, col, layer);
        }
        if (pass == 0) alphaEnd = verts.size();
    }
    if (verts.empty()) return;
    const size_t total = verts.size();
    glUseProgram(programs_[4]);
    glUniformMatrix4fv(vfxU_.viewProj, 1, GL_FALSE, &st.viewProj[0][0]);
    glActiveTexture(GL_TEXTURE0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, glyphTexArray_);
    glBindBuffer(GL_ARRAY_BUFFER, vfxVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(verts.size() * sizeof(VfxVert)), verts.data(),
                 GL_DYNAMIC_DRAW);
    glEnable(GL_BLEND);
    glDepthMask(GL_FALSE);
    glDisable(GL_CULL_FACE);
    glBindVertexArray(vfxVao_);
    if (alphaEnd > 0) {
        glBlendFunc(GL_ONE, GL_ONE_MINUS_SRC_ALPHA);
        glDrawArrays(GL_TRIANGLES, 0, static_cast<GLsizei>(alphaEnd));
    }
    if (total > alphaEnd) {
        glBlendFunc(GL_ONE, GL_ONE);
        glDrawArrays(GL_TRIANGLES, static_cast<GLsizei>(alphaEnd),
                     static_cast<GLsizei>(total - alphaEnd));
    }
    glBindVertexArray(0);
    glBindTexture(GL_TEXTURE_2D_ARRAY, 0);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
    glBlendFunc(GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA);
}

void SceneRenderer::drawGlowPass(const FrameState& st)
{
    const int lc = glm::clamp(st.lightCount, 0, kMaxPointLights);

    std::vector<GlowVert> glows;
    glows.reserve(static_cast<size_t>(lc) + st.glowSprites.size());
    for (int i = 0; i < lc; ++i) {
        if (st.lightGlowSize[i] <= 0.0f) continue;
        glows.push_back({st.lightPos[i], st.lightColor[i] * 0.85f, st.lightGlowSize[i]});
    }
    for (const GlowSprite& g : st.glowSprites) {
        if (g.size <= 0.0f) continue;
        glows.push_back({g.pos, g.color, g.size});
    }
    if (glows.empty()) return;

    glBindBuffer(GL_ARRAY_BUFFER, glowVbo_);
    glBufferData(GL_ARRAY_BUFFER, (GLsizeiptr)(glows.size() * sizeof(GlowVert)), glows.data(), GL_DYNAMIC_DRAW);
    const GLuint prog = programs_[3];
    glUseProgram(prog);
    glUniformMatrix4fv(glowU_.viewProj, 1, GL_FALSE, &st.viewProj[0][0]);
    glUniform1f(glowU_.pxPerMeter, st.glowPxPerMeter);
    glEnable(GL_BLEND);
    glBlendFunc(GL_ONE, GL_ONE);
    glDepthMask(GL_FALSE);
    glEnable(GL_PROGRAM_POINT_SIZE);
    glBindVertexArray(glowVao_);
    glDrawArrays(GL_POINTS, 0, (GLsizei)glows.size());
    glDisable(GL_PROGRAM_POINT_SIZE);
    glDepthMask(GL_TRUE);
    glDisable(GL_BLEND);
}

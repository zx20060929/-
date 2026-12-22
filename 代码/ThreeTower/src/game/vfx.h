// 世界空间 VFX 运行时（纯逻辑，无 GL 依赖，可 headless 自检）。
// - 粒子（纹理公告板 / 贴地环 / 带状光束）：由 VfxSystem 发射、更新，并导出为 FrameState 数据，
//   由 SceneRenderer::drawVfxPass 用 2D 纹理数组 + 公告板一次性绘制。
// - 伤害数字（世界坐标飘字，HUD 投影后绘制）。
// - 屏幕震动 / 命中停顿 / 全屏闪光（会话读取后作用于相机与 HUD）。
#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "game/magic.h"

namespace game {

// 与 资源/特效/ 下 14 张 CC0 贴图一一对应（顺序 = 纹理数组层号）。
enum class VfxTex : unsigned char {
    Glow = 0,     // tex_fx_glow_dot.png
    Star,         // tex_fx_star_burst.png
    StarFour,     // tex_fx_star_four.png
    Sparkle,      // tex_fx_sparkle_soft.png
    Ring,         // tex_fx_ring_double.png
    RingSoft,     // tex_fx_ring_soft.png
    Smoke,        // tex_fx_smoke_puff_a.png
    SmokeWisp,    // tex_fx_smoke_puff_wisp.png
    FireBurst,    // tex_fx_fire_burst_a.png
    Flame,        // tex_fx_flame_lick_a.png
    Twirl,        // tex_fx_twirl.png
    Flash,        // tex_fx_flash_burst.png
    Slash,        // tex_fx_slash_a.png
    Streak,       // tex_fx_flare_streak.png
    LightningBeam,// tex_fx_lightning_beam.png
    LightningVine,// tex_fx_lightning_vine.png
    LightningBall,// tex_fx_lightning_a.png
    FireJet,      // tex_fx_fire_burst_b.png（竖向火焰束，用于通道光束）
    SmokeRing,    // tex_fx_smoke_ring.png
    StarSparkle,  // tex_fx_star_sparkle.png
    Count
};
inline constexpr int kVfxTexCount = static_cast<int>(VfxTex::Count);

// 世界空间公告板精灵（渲染侧按相机朝向展开；flat=true 为 XY 贴地面四边环/贴花）。
struct VfxSprite {
    glm::vec3 pos{0.0f};
    glm::vec2 size{0.5f, 0.5f};    // 世界尺寸（米）
    float rot = 0.0f;              // 屏幕平面旋转（弧度）；flat 时绕 Z
    glm::vec4 color{1.0f};         // 线性 RGBA（加法混合下 rgb 可 >1 以产生 Bloom）
    unsigned char tex = 0;         // VfxTex
    bool additive = true;          // true = 加色发光；false = alpha 混合（烟尘）
    bool flat = false;             // true = 贴地 / XY 平面
};

// 世界空间带状光束（从 a 到 b，渲染为面向相机的四边形条带）。
struct VfxBeam {
    glm::vec3 a{0.0f};
    glm::vec3 b{0.0f};
    float widthA = 0.3f;
    float widthB = 0.1f;
    glm::vec4 color{1.0f};
    unsigned char tex = 0;
    bool additive = true;
};

// 世界坐标飘字（伤害数字 / 状态提示）；HUD 投影到屏幕绘制。
struct VfxFloatText {
    glm::vec3 worldPos{0.0f};
    std::string text;
    glm::vec4 color{1.0f};
    float scale = 1.0f;
    bool big = false;
    float life = 0.0f;
    float maxLife = 1.0f;
};

class VfxSystem {
public:
    void clear();
    // 推进粒子/飘字/光束，并递减命中停顿 / 震动 / 闪光计时（命中停顿期间粒子减速）。
    void update(float dt);

    // ---- 通用发射原语 ----
    struct ParticleDesc {
        glm::vec3 pos{0.0f};
        glm::vec3 vel{0.0f};
        glm::vec2 size0{0.4f, 0.4f};
        glm::vec2 size1{0.0f, 0.0f};
        float rot = 0.0f;
        float rotVel = 0.0f;
        glm::vec4 color0{1.0f};
        glm::vec4 color1{0.0f, 0.0f, 0.0f, 0.0f};
        VfxTex tex = VfxTex::Glow;
        bool additive = true;
        bool flat = false;
        float gravity = 0.0f;
        float drag = 0.0f;
        float life = 0.5f;
    };
    void spawn(const ParticleDesc& d);
    // 以 pos 为中心向四周均匀喷射 count 颗粒子（速度 speed±20%，z 方向带 up 偏置）。
    void burst(const glm::vec3& pos, const glm::vec4& color, int count, float speed, float size,
               VfxTex tex, float life, float gravity = 0.0f, float up = 0.3f, float drag = 1.6f);
    // 贴地扩张冲击环（XY 平面，RingSoft 贴图）。
    void ring(const glm::vec3& pos, float r0, float r1, float life, const glm::vec4& color,
              VfxTex tex = VfxTex::RingSoft);
    // 带状光束（朝向相机展开的四边形，寿命内淡出）。
    void beam(const glm::vec3& a, const glm::vec3& b, float widthA, float widthB, const glm::vec4& color,
              float life, VfxTex tex = VfxTex::Streak);
    void floatText(const glm::vec3& worldPos, const std::string& text, const glm::vec4& color,
                   float scale = 1.0f, bool big = false, float life = 0.9f);
    void addShake(float amp, float duration);
    void addHitstop(float seconds);
    void addFlash(float alpha, const glm::vec3& color = glm::vec3(1.0f), float duration = 0.2f);
    // 关闭特效（沿用游戏内设置 / 低配时使用；默认全部开启）。
    void setEnabled(bool enabled) { enabled_ = enabled; }
    bool enabled() const { return enabled_; }

    // ---- 元素 / 玩法预设 ----
    void muzzle(Element element, const glm::vec3& origin, const glm::vec3& dir);
    void projectileTrail(Element element, const glm::vec3& pos, const glm::vec3& dir, float dt);
    void projectileImpact(Element element, const glm::vec3& pos, const glm::vec3& normal, float scale,
                          bool hitEnemy);
    void channelCharge(Element element, const glm::vec3& origin, float age, float dt);
    void channelRelease(Element element, const glm::vec3& origin, const glm::vec3& dir, float range);
    void channelStream(Element element, const glm::vec3& origin, const glm::vec3& dir, const glm::vec3& end,
                       float age, float dt);
    void blockSpark(const glm::vec3& pos, const glm::vec3& facing);
    // P1：左键近战挥击弧光（无元素物理；P5 将升级为 Ribbon 系统）。
    void meleeSlash(const glm::vec3& origin, float yaw, int stage, bool hit, bool blocked);
    // P3：可燃点环境表现（state: 1 Burning / 2 Ember / 3 Scorched；按 dt 概率发射火焰/烟/余烬）。
    void ignitableAmbient(const glm::vec3& pos, float radius, int state, float dt);
    void enemyStatusBurst(Element element, const glm::vec3& pos);
    void playerHurt(const glm::vec3& pos, float yaw);
    void rollDust(const glm::vec3& pos, const glm::vec3& dir);
    void landDust(const glm::vec3& pos, float fallSpeed);
    void orbPickup(const glm::vec3& pos);
    void steamBurst(const glm::vec3& pos, float scale = 1.0f);
    void splashBurst(const glm::vec3& pos, float scale = 1.0f);

    // ---- 帧输出与状态 ----
    void buildFrame(std::vector<VfxSprite>& sprites, std::vector<VfxBeam>& beams) const;
    const std::vector<VfxFloatText>& floatTexts() const { return texts_; }
    glm::vec2 shakeAngles() const;
    float flashStrength() const;
    glm::vec3 flashColor() const { return flashColor_; }
    bool hitstopActive() const { return hitStop_ > 0.0f; }
    float hitstopRemaining() const { return hitStop_; }
    bool shaking() const { return shakeTime_ > 0.0f; }
    int particleCount() const { return static_cast<int>(particles_.size()); }
    int beamCount() const { return static_cast<int>(beams_.size()); }
    int textCount() const { return static_cast<int>(texts_.size()); }
    // 元素主色（线性 HDR，供 HUD / 会话着色复用）。
    static glm::vec4 elementColor(Element element, float alpha = 1.0f);

private:
    struct Particle {
        ParticleDesc d;
        float life = 0.0f;
        float maxLife = 0.0f;
    };
    struct BeamFx {
        VfxBeam b;
        float life = 0.0f;
        float maxLife = 0.0f;
    };
    float rand01();
    glm::vec3 randDir();
    void shakeDir(float duration);

    std::vector<Particle> particles_;
    std::vector<BeamFx> beams_;
    std::vector<VfxFloatText> texts_;

    float hitStop_ = 0.0f;
    float shakeTime_ = 0.0f;
    float shakeDur_ = 0.0f;
    float shakeAmp_ = 0.0f;
    float shakeClock_ = 0.0f;
    float flashTime_ = 0.0f;
    float flashDur_ = 0.0f;
    float flashAlpha_ = 0.0f;
    glm::vec3 flashColor_{1.0f, 1.0f, 1.0f};
    float randState_ = 0x1234567u;
    bool enabled_ = true;
};

} // namespace game

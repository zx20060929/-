#include "game/vfx.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

constexpr float kTwoPi = 6.28318530718f;
constexpr std::size_t kMaxParticles = 900;
constexpr std::size_t kMaxGlyphs = static_cast<std::size_t>(kVfxMaxGlyphs);
constexpr std::size_t kMaxRibbons = static_cast<std::size_t>(kVfxMaxRibbons);
constexpr std::size_t kMaxRibbonPoints = static_cast<std::size_t>(kVfxMaxRibbonPoints);
constexpr std::size_t kMaxScorch = 16;

// 方块图标（HUD 伤害飘字）用：与 VFX 同一套元素主色。
glm::vec4 withAlpha(const glm::vec4& c, float a)
{
    return glm::vec4(c.r, c.g, c.b, a);
}

} // namespace

float VfxSystem::rand01()
{
    // xorshift32：确定性随机（自检结果可复现）。状态用 uint32 保存，取高 24 位转 [0,1) 均匀浮点。
    std::uint32_t x = randState_;
    x ^= x << 13;
    x ^= x >> 17;
    x ^= x << 5;
    randState_ = x;
    return static_cast<float>((x >> 8) & 0x00FFFFFFu) * (1.0f / 16777216.0f);
}

glm::vec3 VfxSystem::randDir()
{
    const float z = rand01() * 2.0f - 1.0f;
    const float a = rand01() * kTwoPi;
    const float r = std::sqrt(std::max(0.0f, 1.0f - z * z));
    return glm::vec3(r * std::cos(a), r * std::sin(a), z);
}

glm::vec4 VfxSystem::elementColor(Element element, float alpha)
{
    // 线性 HDR：保持通道有区分度，又不过曝成纯白（ACES 会把全通道 >1.5 压成白色）。
    switch (element) {
        case Element::Wind: return glm::vec4(0.10f, 0.95f, 0.78f, alpha);
        case Element::Water: return glm::vec4(0.14f, 0.48f, 1.25f, alpha);
        case Element::Fire: return glm::vec4(1.45f, 0.42f, 0.08f, alpha);
    }
    return glm::vec4(1.0f, 1.0f, 1.0f, alpha);
}

void VfxSystem::clear()
{
    particles_.clear();
    beams_.clear();
    texts_.clear();
    glyphs_.clear();
    ribbons_.clear();
    scorches_.clear();
    hitStop_ = 0.0f;
    shakeTime_ = 0.0f;
    shakeDur_ = 0.0f;
    shakeAmp_ = 0.0f;
    flashTime_ = 0.0f;
    flashDur_ = 0.0f;
    flashAlpha_ = 0.0f;
}

void VfxSystem::update(float dt)
{
    if (!(dt > 0.0f)) return;

    // 命中停顿：粒子随停顿减速，计时按真实 dt 消耗，保证停顿会结束。
    float pdt = dt;
    if (hitStop_ > 0.0f) {
        hitStop_ = std::max(0.0f, hitStop_ - dt);
        pdt = dt * 0.08f;
    }
    shakeClock_ += dt;
    if (shakeTime_ > 0.0f) shakeTime_ = std::max(0.0f, shakeTime_ - dt);
    if (flashTime_ > 0.0f) flashTime_ = std::max(0.0f, flashTime_ - dt);

    for (Particle& p : particles_) {
        p.life -= pdt;
        if (p.life <= 0.0f) continue;
        p.d.vel.z -= p.d.gravity * pdt;
        if (p.d.drag > 0.0f) p.d.vel *= std::max(0.0f, 1.0f - p.d.drag * pdt);
        p.d.pos += p.d.vel * pdt;
        p.d.rot += p.d.rotVel * pdt;
    }
    particles_.erase(std::remove_if(particles_.begin(), particles_.end(),
                                    [](const Particle& p) { return p.life <= 0.0f; }),
                     particles_.end());

    for (BeamFx& b : beams_) b.life = std::max(0.0f, b.life - dt);
    beams_.erase(std::remove_if(beams_.begin(), beams_.end(),
                                [](const BeamFx& b) { return b.life <= 0.0f; }),
                 beams_.end());

    for (VfxFloatText& t : texts_) {
        t.life = std::max(0.0f, t.life - dt);
        t.worldPos.z += 0.85f * dt;
    }
    texts_.erase(std::remove_if(texts_.begin(), texts_.end(),
                                [](const VfxFloatText& t) { return t.life <= 0.0f; }),
                 texts_.end());

    for (GlyphFx& g : glyphs_) {
        g.life = std::max(0.0f, g.life - dt);
        g.g.rotation += g.spin * dt;
    }
    glyphs_.erase(std::remove_if(glyphs_.begin(), glyphs_.end(),
                                 [](const GlyphFx& g) { return g.life <= 0.0f; }),
                  glyphs_.end());
    for (RibbonFx& r : ribbons_) r.life = std::max(0.0f, r.life - dt);
    ribbons_.erase(std::remove_if(ribbons_.begin(), ribbons_.end(),
                                  [](const RibbonFx& r) { return r.life <= 0.0f; }),
                   ribbons_.end());
    for (ScorchFx& sc : scorches_) sc.life = std::max(0.0f, sc.life - dt);
    scorches_.erase(std::remove_if(scorches_.begin(), scorches_.end(),
                                   [](const ScorchFx& sc) { return sc.life <= 0.0f; }),
                    scorches_.end());
}

void VfxSystem::spawn(const ParticleDesc& d)
{
    if (!enabled_) return;
    if (particles_.size() >= kMaxParticles) {
        // 超过上限时丢弃最早的四分之一，保持总粒子量可控。
        particles_.erase(particles_.begin(), particles_.begin() + static_cast<long>(kMaxParticles / 4));
    }
    Particle p;
    p.d = d;
    if (d.size1.x <= 0.0f && d.size1.y <= 0.0f) {
        p.d.size1 = d.size0;
    }
    p.life = std::max(0.01f, d.life);
    p.maxLife = p.life;
    particles_.push_back(p);
}

void VfxSystem::burst(const glm::vec3& pos, const glm::vec4& color, int count, float speed, float size,
                      VfxTex tex, float life, float gravity, float up, float drag)
{
    for (int i = 0; i < count; ++i) {
        const glm::vec3 rd = randDir();
        ParticleDesc d;
        d.pos = pos + rd * 0.08f;
        d.vel = glm::vec3(rd.x, rd.y, rd.z * 0.8f) * speed * (0.55f + 0.6f * rand01());
        d.vel.z += up * speed;
        d.size0 = glm::vec2(size, size);
        d.size1 = glm::vec2(size * 0.15f, size * 0.15f);
        d.rot = rand01() * kTwoPi;
        d.rotVel = (rand01() - 0.5f) * 4.0f;
        d.color0 = color;
        d.color1 = glm::vec4(color.r * 0.4f, color.g * 0.35f, color.b * 0.3f, 0.0f);
        d.tex = tex;
        d.gravity = gravity;
        d.drag = drag;
        d.life = life * (0.7f + 0.5f * rand01());
        spawn(d);
    }
}

void VfxSystem::ring(const glm::vec3& pos, float r0, float r1, float life, const glm::vec4& color,
                     VfxTex tex)
{
    ParticleDesc d;
    d.pos = glm::vec3(pos.x, pos.y, pos.z + 0.06f);
    d.size0 = glm::vec2(r0 * 2.0f, r0 * 2.0f);
    d.size1 = glm::vec2(r1 * 2.0f, r1 * 2.0f);
    d.color0 = color;
    d.color1 = glm::vec4(color.r * 0.7f, color.g * 0.7f, color.b * 0.7f, 0.0f);
    d.tex = tex;
    d.additive = true;
    d.flat = true;
    d.life = life;
    spawn(d);
}

void VfxSystem::beam(const glm::vec3& a, const glm::vec3& b, float widthA, float widthB,
                     const glm::vec4& color, float life, VfxTex tex)
{
    if (!enabled_ || life <= 0.0f) return;
    BeamFx fx;
    fx.b.a = a;
    fx.b.b = b;
    fx.b.widthA = widthA;
    fx.b.widthB = widthB;
    fx.b.color = color;
    fx.b.tex = static_cast<unsigned char>(tex);
    fx.b.additive = true;
    fx.life = life;
    fx.maxLife = life;
    beams_.push_back(fx);
}

void VfxSystem::floatText(const glm::vec3& worldPos, const std::string& text, const glm::vec4& color,
                          float scale, bool big, float life)
{
    if (!enabled_ || text.empty()) return;
    VfxFloatText t;
    t.worldPos = worldPos;
    t.text = text;
    t.color = color;
    t.scale = scale;
    t.big = big;
    t.life = life;
    t.maxLife = life;
    // 同一位置附近的旧飘字略微错开，避免完全重叠。
    t.worldPos.x += (rand01() - 0.5f) * 0.35f;
    t.worldPos.y += (rand01() - 0.5f) * 0.25f;
    texts_.push_back(std::move(t));
}

void VfxSystem::addShake(float amp, float duration)
{
    if (!enabled_ || amp <= 0.0f || duration <= 0.0f) return;
    if (amp * duration >= shakeAmp_ * shakeTime_) {
        shakeAmp_ = amp;
        shakeDir(duration);
    }
}

void VfxSystem::shakeDir(float duration)
{
    shakeDur_ = duration;
    shakeTime_ = duration;
}

void VfxSystem::addHitstop(float seconds)
{
    if (!enabled_ || seconds <= 0.0f) return;
    hitStop_ = std::max(hitStop_, seconds);
}

void VfxSystem::addFlash(float alpha, const glm::vec3& color, float duration)
{
    if (!enabled_ || alpha <= 0.0f || duration <= 0.0f) return;
    const float cur = flashStrength();
    if (alpha >= cur) {
        flashAlpha_ = alpha;
        flashColor_ = color;
        flashDur_ = duration;
        flashTime_ = duration;
    }
}

float VfxSystem::flashStrength() const
{
    if (flashTime_ <= 0.0f || flashDur_ <= 0.0f) return 0.0f;
    return flashAlpha_ * (flashTime_ / flashDur_);
}

glm::vec2 VfxSystem::shakeAngles() const
{
    if (shakeTime_ <= 0.0f || shakeDur_ <= 0.0f) return glm::vec2(0.0f);
    const float k = shakeTime_ / shakeDur_;
    const float amp = shakeAmp_ * k * k;
    const float t = shakeClock_;
    return glm::vec2((std::sin(t * 97.0f) + 0.5f * std::sin(t * 61.0f + 0.7f)) * amp,
                     (std::sin(t * 131.0f + 1.3f) + 0.5f * std::sin(t * 83.0f)) * amp * 0.75f);
}

void VfxSystem::glyph(const VfxGlyph& desc, float life, float spin)
{
    if (!enabled_ || life <= 0.0f) return;
    if (glyphs_.size() >= kMaxGlyphs) glyphs_.erase(glyphs_.begin());
    GlyphFx fx;
    fx.g = desc;
    fx.g.layer = static_cast<unsigned char>(std::min<unsigned>(desc.layer, 3u));
    fx.life = std::max(0.01f, life);
    fx.maxLife = fx.life;
    fx.spin = spin;
    glyphs_.push_back(fx);
}

void VfxSystem::ribbon(const RibbonDesc& desc)
{
    if (!enabled_ || desc.points.size() < 2 || desc.life <= 0.0f) return;
    if (ribbons_.size() >= kMaxRibbons) ribbons_.erase(ribbons_.begin());
    RibbonFx fx;
    fx.d = desc;
    fx.d.life = std::max(0.01f, desc.life);
    fx.d.widthStart = std::max(0.0f, desc.widthStart);
    fx.d.widthEnd = std::max(0.0f, desc.widthEnd);
    if (fx.d.points.size() > kMaxRibbonPoints) {
        // 等距重采样到固定上限，保留整段形状。
        std::vector<glm::vec3> resampled;
        resampled.reserve(kMaxRibbonPoints);
        const float n = static_cast<float>(fx.d.points.size() - 1);
        for (std::size_t i = 0; i < kMaxRibbonPoints; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kMaxRibbonPoints - 1);
            const std::size_t idx =
                std::min(fx.d.points.size() - 1, static_cast<std::size_t>(std::lround(t * n)));
            resampled.push_back(fx.d.points[idx]);
        }
        fx.d.points.swap(resampled);
    }
    fx.life = fx.d.life;
    fx.maxLife = fx.d.life;
    ribbons_.push_back(std::move(fx));
}

void VfxSystem::glint(const glm::vec3& pos, const glm::vec4& color, float size)
{
    if (!enabled_ || size <= 0.0f) return;
    ParticleDesc d;
    d.pos = pos;
    d.size0 = glm::vec2(size * 0.5f, size * 0.5f);
    d.size1 = glm::vec2(size * 2.2f, size * 2.2f);
    d.rot = rand01() * kTwoPi;
    d.rotVel = 2.6f;
    d.color0 = color;
    d.color1 = glm::vec4(color.r * 0.6f, color.g * 0.6f, color.b * 0.6f, 0.0f);
    d.tex = VfxTex::StarSparkle;
    d.additive = true;
    d.life = 0.20f;
    spawn(d);
}

void VfxSystem::projectileRibbon(Element element, const glm::vec3& pos, const glm::vec3& dir, float dt)
{
    if (!enabled_ || !(dt > 0.0f)) return;
    if (rand01() > std::clamp(dt * 36.0f, 0.0f, 1.0f)) return;
    const glm::vec3 d = glm::length(dir) > 1.0e-5f ? glm::normalize(dir) : glm::vec3(0.0f, 1.0f, 0.0f);
    RibbonDesc rd;
    rd.points = {pos - d * 0.72f, pos - d * 0.36f, pos};
    rd.widthStart = element == Element::Fire ? 0.30f : 0.26f;
    rd.widthEnd = 0.05f;
    const glm::vec4 col = elementColor(element, 0.95f);
    rd.color = glm::vec4(col.r * 0.62f, col.g * 0.62f, col.b * 0.62f, 0.45f);
    rd.colorEnd = col;
    rd.coreColor = glm::vec4(col.r * 1.35f + 0.12f, col.g * 1.35f + 0.12f, col.b * 1.35f + 0.12f, 0.78f);
    rd.tex = VfxTex::Streak;
    rd.additive = true;
    rd.life = 0.18f;
    ribbon(rd);
}

void VfxSystem::buildFrame(std::vector<VfxSprite>& sprites, std::vector<VfxBeam>& beams) const
{
    std::vector<VfxGlyph> glyphs;
    std::vector<VfxRibbon> ribbons;
    buildFrame(sprites, beams, glyphs, ribbons);
}

void VfxSystem::buildFrame(std::vector<VfxSprite>& sprites, std::vector<VfxBeam>& beams,
                           std::vector<VfxGlyph>& glyphs, std::vector<VfxRibbon>& ribbons) const
{
    sprites.clear();
    beams.clear();
    glyphs.clear();
    ribbons.clear();
    if (!enabled_) return;
    sprites.reserve(particles_.size());
    for (const Particle& p : particles_) {
        const float t = std::clamp(1.0f - p.life / p.maxLife, 0.0f, 1.0f);
        const float e = 1.0f - (1.0f - t) * (1.0f - t);   // 尺寸缓出
        VfxSprite s;
        s.pos = p.d.pos;
        s.size = glm::mix(p.d.size0, p.d.size1, e);
        s.rot = p.d.rot;
        s.color = glm::mix(p.d.color0, p.d.color1, t);
        s.tex = static_cast<unsigned char>(p.d.tex);
        s.additive = p.d.additive;
        s.flat = p.d.flat;
        if (s.size.x > 0.002f && s.size.y > 0.002f && s.color.a > 0.003f) sprites.push_back(s);
    }
    beams.reserve(beams_.size());
    for (const BeamFx& b : beams_) {
        const float k = std::clamp(b.life / b.maxLife, 0.0f, 1.0f);
        VfxBeam out = b.b;
        out.color = glm::vec4(b.b.color.r, b.b.color.g, b.b.color.b, b.b.color.a * k);
        out.widthA = b.b.widthA * (0.4f + 0.6f * k);
        out.widthB = b.b.widthB * (0.4f + 0.6f * k);
        beams.push_back(out);
    }
    // P6：贴地焦痕（暗色 SmokeRing 平面贴花；随寿命渐淡）。
    sprites.reserve(sprites.size() + scorches_.size());
    for (const ScorchFx& sc : scorches_) {
        const float k = std::clamp(sc.life / std::max(0.01f, sc.maxLife), 0.0f, 1.0f);
        VfxSprite s;
        s.pos = glm::vec3(sc.pos.x, sc.pos.y, sc.pos.z + 0.045f);
        s.size = glm::vec2(sc.radius * 2.0f, sc.radius * 2.0f);
        s.rot = sc.rot;
        s.color = glm::vec4(sc.color.r, sc.color.g, sc.color.b, sc.color.a * k);
        s.tex = static_cast<unsigned char>(VfxTex::SmokeRing);
        s.additive = false;
        s.flat = true;
        if (s.color.a > 0.003f) sprites.push_back(s);
    }
    glyphs.reserve(glyphs_.size());
    for (const GlyphFx& g : glyphs_) {
        const float k = std::clamp(g.life / std::max(0.01f, g.maxLife), 0.0f, 1.0f);
        VfxGlyph out = g.g;
        out.alpha = g.g.alpha * k;
        glyphs.push_back(out);
    }
    ribbons.reserve(ribbons_.size());
    for (const RibbonFx& r : ribbons_) {
        const float k = std::clamp(r.life / std::max(0.01f, r.maxLife), 0.0f, 1.0f);
        VfxRibbon out;
        out.points = r.d.points;
        out.widthStart = r.d.widthStart * (0.45f + 0.55f * k);
        out.widthEnd = r.d.widthEnd * (0.45f + 0.55f * k);
        out.color = r.d.color;
        out.color.a *= k;
        out.colorEnd = r.d.colorEnd;
        if (out.colorEnd.a > 0.0f) out.colorEnd.a *= k;
        out.coreColor = r.d.coreColor;
        out.coreColor.a *= k;
        out.tex = static_cast<unsigned char>(r.d.tex);
        out.additive = r.d.additive;
        ribbons.push_back(std::move(out));
    }
}

// ---------------------------------------------------------------------------
// 元素 / 玩法预设
// ---------------------------------------------------------------------------

void VfxSystem::muzzle(Element element, const glm::vec3& origin, const glm::vec3& dir)
{
    if (!enabled_) return;
    const glm::vec4 col = elementColor(element);
    const glm::vec3 d = glm::length(dir) > 1.0e-5f ? glm::normalize(dir) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 side = glm::normalize(glm::cross(d, glm::vec3(0.0f, 0.0f, 1.0f)) + glm::vec3(1.0e-4f, 0.0f, 0.0f));
    // 枪口闪光（三系通用）
    {
        ParticleDesc d0;
        d0.pos = origin;
        d0.size0 = glm::vec2(0.42f, 0.42f);
        d0.size1 = glm::vec2(1.15f, 1.15f);
        d0.rot = rand01() * kTwoPi;
        d0.rotVel = element == Element::Wind ? 9.0f : 1.0f;
        d0.color0 = element == Element::Fire ? glm::vec4(1.35f, 0.62f, 0.18f, 0.95f) : withAlpha(col, 0.95f);
        d0.color1 = withAlpha(col, 0.0f);
        d0.tex = VfxTex::Flash;
        d0.life = 0.16f;
        spawn(d0);
    }
    if (element == Element::Wind) {
        // 3 片锥形气流 Ribbon + SlashB 弧光 + 6 叶屑 + 尘
        for (int k = 0; k < 3; ++k) {
            RibbonDesc rd;
            const float off = (static_cast<float>(k) - 1.0f) * 0.16f;
            rd.points = {origin + side * off * 0.5f, origin + d * 0.55f + side * off * 1.2f,
                         origin + d * 1.05f + side * off * 0.6f};
            rd.widthStart = 0.22f;
            rd.widthEnd = 0.02f;
            rd.color = glm::vec4(0.52f, 1.0f, 0.7f, 0.35f);
            rd.colorEnd = glm::vec4(0.08f, 0.60f, 0.36f, 0.75f);
            rd.coreColor = glm::vec4(0.45f, 0.85f, 0.68f, 0.7f);
            rd.tex = VfxTex::Streak;
            rd.life = 0.16f;
            ribbon(rd);
        }
        {
            ParticleDesc arc;
            arc.pos = origin + d * 0.32f;
            arc.size0 = glm::vec2(0.55f, 0.55f);
            arc.size1 = glm::vec2(1.15f, 1.15f);
            arc.rot = rand01() * kTwoPi;
            arc.rotVel = 7.0f;
            arc.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.88f);
            arc.color1 = withAlpha(col, 0.0f);
            arc.tex = VfxTex::SlashB;
            arc.life = 0.18f;
            spawn(arc);
        }
        for (int i = 0; i < 6; ++i) {
            ParticleDesc leaf;
            const glm::vec3 rdv = randDir();
            leaf.pos = origin + d * 0.3f;
            leaf.vel = d * (2.2f + rand01() * 2.0f) + rdv * 1.5f;
            leaf.size0 = glm::vec2(0.26f, 0.26f);
            leaf.size1 = glm::vec2(0.10f, 0.10f);
            leaf.rot = rand01() * kTwoPi;
            leaf.rotVel = (rand01() - 0.5f) * 9.0f;
            leaf.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.95f);
            leaf.color1 = withAlpha(col, 0.0f);
            leaf.tex = VfxTex::Leaf;
            leaf.gravity = 5.0f;
            leaf.drag = 1.6f;
            leaf.life = 0.34f + 0.10f * rand01();
            spawn(leaf);
        }
        for (int i = 0; i < 2; ++i) {
            ParticleDesc dust;
            dust.pos = origin + d * 0.2f;
            dust.vel = d * 1.4f + glm::vec3((rand01() - 0.5f) * 1.2f, (rand01() - 0.5f) * 1.2f, 0.3f);
            dust.size0 = glm::vec2(0.40f, 0.40f);
            dust.size1 = glm::vec2(0.90f, 0.90f);
            dust.color0 = glm::vec4(0.18f, 0.18f, 0.17f, 0.28f);
            dust.color1 = glm::vec4(0.20f, 0.20f, 0.19f, 0.0f);
            dust.tex = VfxTex::SmokeWisp;
            dust.additive = false;
            dust.life = 0.45f;
            spawn(dust);
        }
    } else if (element == Element::Water) {
        // 水光闪 + 6 水滴 + 2 气泡 + 小水花
        for (int i = 0; i < 6; ++i) {
            ParticleDesc drop;
            const glm::vec3 rdv = randDir();
            drop.pos = origin + d * 0.15f;
            drop.vel = d * (2.6f + rand01() * 1.8f) + rdv * 1.4f + glm::vec3(0.0f, 0.0f, 0.9f);
            drop.size0 = glm::vec2(0.16f, 0.30f);
            drop.size1 = glm::vec2(0.06f, 0.12f);
            drop.rot = (rand01() - 0.5f) * 1.2f;
            drop.color0 = glm::vec4(0.16f, 0.95f, 1.90f, 0.9f);
            drop.color1 = withAlpha(col, 0.0f);
            drop.tex = VfxTex::Drop;
            drop.gravity = 9.0f;
            drop.life = 0.38f + 0.12f * rand01();
            spawn(drop);
        }
        for (int i = 0; i < 2; ++i) {
            ParticleDesc bub;
            bub.pos = origin + d * 0.25f + glm::vec3((rand01() - 0.5f) * 0.3f, (rand01() - 0.5f) * 0.3f, 0.1f);
            bub.vel = d * (0.8f + rand01()) + glm::vec3(0.0f, 0.0f, 0.7f);
            bub.size0 = glm::vec2(0.20f, 0.20f);
            bub.size1 = glm::vec2(0.30f, 0.30f);
            bub.color0 = glm::vec4(1.25f, 1.50f, 1.75f, 0.75f);
            bub.color1 = withAlpha(col, 0.0f);
            bub.tex = VfxTex::Bubble;
            bub.life = 0.40f;
            spawn(bub);
        }
        burst(origin + d * 0.25f, glm::vec4(0.16f, 0.95f, 1.90f, 0.9f), 5, 3.0f, 0.24f, VfxTex::Sparkle, 0.26f, 4.0f,
              0.15f, 2.0f);
    } else {
        // 闪白 + 火舌 + 8 火星 + 首团烟
        {
            ParticleDesc tongue;
            tongue.pos = origin + d * 0.25f;
            tongue.vel = d * 1.8f;
            tongue.size0 = glm::vec2(0.50f, 0.62f);
            tongue.size1 = glm::vec2(0.20f, 0.26f);
            tongue.rot = rand01() * kTwoPi;
            tongue.rotVel = (rand01() - 0.5f) * 4.0f;
            tongue.color0 = glm::vec4(1.15f, 0.075f, 0.008f, 0.9f);
            tongue.color1 = glm::vec4(0.95f, 0.045f, 0.004f, 0.0f);
            tongue.tex = VfxTex::FlameB;
            tongue.drag = 1.5f;
            tongue.life = 0.20f;
            spawn(tongue);
        }
        burst(origin + d * 0.22f, glm::vec4(1.15f, 0.30f, 0.045f, 0.95f), 8, 3.6f, 0.22f, VfxTex::Sparkle, 0.30f, 1.2f,
              0.25f, 1.8f);
        {
            ParticleDesc sm;
            sm.pos = origin + d * 0.2f + glm::vec3(0.0f, 0.0f, 0.1f);
            sm.vel = d * 0.8f + glm::vec3(0.0f, 0.0f, 0.7f);
            sm.size0 = glm::vec2(0.42f, 0.42f);
            sm.size1 = glm::vec2(0.90f, 0.90f);
            sm.rot = rand01() * kTwoPi;
            sm.color0 = glm::vec4(0.06f, 0.055f, 0.05f, 0.34f);
            sm.color1 = glm::vec4(0.09f, 0.08f, 0.07f, 0.0f);
            sm.tex = VfxTex::SmokeB;
            sm.additive = false;
            sm.drag = 1.2f;
            sm.life = 0.50f;
            spawn(sm);
        }
    }
    addShake(0.010f, 0.10f);
}

void VfxSystem::projectileTrail(Element element, const glm::vec3& pos, const glm::vec3& dir, float dt)
{
    if (!enabled_) return;
    const glm::vec3 d = glm::length(dir) > 1.0e-5f ? glm::normalize(dir) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 side(-d.y, d.x, 0.0f);
    const glm::vec3 up = glm::normalize(glm::cross(side, d) + glm::vec3(1.0e-4f, 0.0f, 0.0f));
    const float jitterA = (rand01() - 0.5f) * 0.5f;
    const float jitterB = (rand01() - 0.5f) * 0.5f;

    const float rate = element == Element::Fire ? 70.0f : (element == Element::Water ? 60.0f : 55.0f);
    if (rand01() > std::clamp(rate * dt, 0.0f, 1.0f)) return;

    ParticleDesc p;
    p.pos = pos + side * jitterA + up * jitterB;
    const glm::vec4 col = elementColor(element, 0.85f);
    if (element == Element::Fire) {
        const float pick = rand01();
        p.vel = -d * 1.1f + side * jitterA * 2.0f + glm::vec3(0.0f, 0.0f, 0.55f);
        p.rot = rand01() * kTwoPi;
        p.rotVel = (rand01() - 0.5f) * 3.0f;
        p.additive = true;
        p.gravity = -0.6f;   // 火星轻微上飘
        if (pick < 0.34f) {
            p.size0 = glm::vec2(0.50f, 0.50f);
            p.size1 = glm::vec2(0.10f, 0.10f);
            p.color0 = glm::vec4(0.95f, 0.30f, 0.06f, 0.8f);
            p.color1 = glm::vec4(1.2f, 0.25f, 0.05f, 0.0f);
            p.tex = VfxTex::FireBurst;
            p.life = 0.24f;
        } else if (pick < 0.68f) {
            p.size0 = glm::vec2(0.46f, 0.56f);
            p.size1 = glm::vec2(0.14f, 0.18f);
            p.color0 = glm::vec4(1.15f, 0.075f, 0.008f, 0.86f);
            p.color1 = glm::vec4(0.95f, 0.045f, 0.004f, 0.0f);
            p.tex = VfxTex::Flame;
            p.life = 0.22f;
        } else if (pick < 0.9f) {
            p.size0 = glm::vec2(0.44f, 0.54f);
            p.size1 = glm::vec2(0.12f, 0.16f);
            p.color0 = glm::vec4(1.30f, 0.26f, 0.035f, 0.82f);
            p.color1 = glm::vec4(1.15f, 0.075f, 0.008f, 0.0f);
            p.tex = VfxTex::FlameB;
            p.life = 0.20f;
        } else {
            p.vel = -d * 0.5f + glm::vec3((rand01() - 0.5f) * 0.5f, (rand01() - 0.5f) * 0.5f, 0.9f);
            p.size0 = glm::vec2(0.36f, 0.36f);
            p.size1 = glm::vec2(0.90f, 0.90f);
            p.color0 = glm::vec4(0.06f, 0.055f, 0.05f, 0.30f);
            p.color1 = glm::vec4(0.08f, 0.075f, 0.07f, 0.0f);
            p.tex = VfxTex::SmokeB;
            p.additive = false;
            p.gravity = 0.0f;
            p.drag = 1.2f;
            p.life = 0.55f;
        }
        spawn(p);
    } else if (element == Element::Water) {
        const float pick = rand01();
        p.additive = true;
        if (pick < 0.6f) {
            p.vel = -d * 0.9f + glm::vec3(jitterA * 0.8f, jitterB * 0.8f, 0.25f);
            p.size0 = glm::vec2(0.30f, 0.30f);
            p.size1 = glm::vec2(0.07f, 0.07f);
            p.color0 = glm::vec4(0.16f, 0.95f, 1.90f, 0.86f);
            p.color1 = glm::vec4(0.05f, 0.55f, 1.50f, 0.0f);
            p.tex = VfxTex::Glow;
            p.gravity = 1.2f;
            p.life = 0.22f;
        } else if (pick < 0.8f) {
            p.vel = -d * 0.6f + glm::vec3(0.0f, 0.0f, -0.4f);
            p.size0 = glm::vec2(0.14f, 0.30f);
            p.size1 = glm::vec2(0.06f, 0.12f);
            p.color0 = glm::vec4(0.16f, 0.95f, 1.90f, 0.84f);
            p.color1 = withAlpha(col, 0.0f);
            p.tex = VfxTex::Drop;
            p.gravity = 7.0f;
            p.life = 0.34f;
        } else if (pick < 0.92f) {
            p.vel = -d * 0.4f + glm::vec3(jitterA, jitterB, 0.5f);
            p.size0 = glm::vec2(0.14f, 0.14f);
            p.size1 = glm::vec2(0.24f, 0.24f);
            p.color0 = glm::vec4(1.25f, 1.50f, 1.75f, 0.60f);
            p.color1 = withAlpha(col, 0.0f);
            p.tex = VfxTex::Bubble;
            p.life = 0.30f;
        } else {
            p.vel = -d * 0.5f + glm::vec3(jitterA, jitterB, 0.3f);
            p.size0 = glm::vec2(0.40f, 0.40f);
            p.size1 = glm::vec2(0.90f, 0.90f);
            p.color0 = glm::vec4(0.10f, 0.16f, 0.27f, 0.26f);
            p.color1 = glm::vec4(0.12f, 0.18f, 0.30f, 0.0f);
            p.tex = VfxTex::SmokeWisp;
            p.additive = false;
            p.life = 0.45f;
        }
        spawn(p);
    } else {
        const float pick = rand01();
        p.vel = -d * 1.5f + side * jitterA * 2.4f + up * jitterB * 2.0f;
        p.rot = rand01() * kTwoPi;
        p.rotVel = (rand01() - 0.5f) * 8.0f;
        p.additive = true;
        p.drag = 1.1f;
        if (pick < 0.45f) {
            p.size0 = glm::vec2(0.42f, 0.42f);
            p.size1 = glm::vec2(0.12f, 0.12f);
            p.color0 = glm::vec4(0.08f, 0.60f, 0.36f, 0.72f);
            p.color1 = glm::vec4(0.02f, 0.38f, 0.20f, 0.0f);
            p.tex = VfxTex::Twirl;
            p.life = 0.22f;
        } else if (pick < 0.78f) {
            p.size0 = glm::vec2(0.40f, 0.40f);
            p.size1 = glm::vec2(0.14f, 0.14f);
            p.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.70f);
            p.color1 = glm::vec4(0.08f, 0.60f, 0.36f, 0.0f);
            p.tex = VfxTex::Spiral;
            p.life = 0.20f;
        } else if (pick < 0.92f) {
            p.vel = -d * 0.9f + side * jitterA * 2.0f + up * jitterB * 2.0f;
            p.size0 = glm::vec2(0.26f, 0.26f);
            p.size1 = glm::vec2(0.10f, 0.10f);
            p.rotVel = (rand01() - 0.5f) * 10.0f;
            p.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.85f);
            p.color1 = glm::vec4(0.08f, 0.60f, 0.36f, 0.0f);
            p.tex = VfxTex::Leaf;
            p.drag = 0.8f;
            p.life = 0.34f;
        } else {
            p.size0 = glm::vec2(0.50f, 0.50f);
            p.size1 = glm::vec2(0.20f, 0.20f);
            p.color0 = glm::vec4(0.08f, 0.60f, 0.36f, 0.55f);
            p.color1 = glm::vec4(0.02f, 0.38f, 0.20f, 0.0f);
            p.tex = VfxTex::Streak;
            p.life = 0.18f;
        }
        spawn(p);
    }
}

void VfxSystem::projectileImpact(Element element, const glm::vec3& pos, const glm::vec3& normal,
                                 float scale, bool hitEnemy)
{
    if (!enabled_) return;
    const float s = std::clamp(scale, 0.5f, 2.5f);
    const glm::vec4 col = elementColor(element);
    const float nz = std::abs(normal.z);
    const glm::vec3 ringPos = nz > 0.45f ? pos : glm::vec3(pos.x, pos.y, pos.z - 0.05f);

    // P5：命中内环（快）+ 法阵 glyph 爆点（外层元素环在各系分支内保留）→ 双环/粒子/flash。
    ring(ringPos, 0.15f, 0.95f * s, 0.20f, withAlpha(col, 0.85f), VfxTex::Ring);
    {
        VfxGlyph ig;
        ig.pos = pos;
        ig.normal = glm::vec3(0.0f, 0.0f, 1.0f);
        ig.size = 1.25f * s;
        ig.rotation = rand01() * kTwoPi;
        ig.progress = 1.0f;
        ig.alpha = 0.85f;
        ig.color = withAlpha(col, 0.9f);
        ig.layer = 3;
        ig.billboard = true;
        glyph(ig, 0.22f, 3.0f);
    }

    // 中心闪光（三系通用）
    {
        ParticleDesc d;
        d.pos = pos;
        d.size0 = glm::vec2(0.5f, 0.5f) * s;
        d.size1 = glm::vec2(1.4f, 1.4f) * s;
        d.rot = rand01() * kTwoPi;
        d.color0 = withAlpha(col, 0.95f);
        d.color1 = withAlpha(col, 0.0f);
        d.tex = VfxTex::Flash;
        d.life = 0.16f;
        spawn(d);
    }

    if (element == Element::Fire) {
        // 大爆炸：2.4m FireBurst 膨胀 + 16 火星 + 延迟黑烟 + 2 层地面火环 + 残留火舌 + 加重震屏
        {
            ParticleDesc d;
            d.pos = pos;
            d.size0 = glm::vec2(0.70f, 0.70f) * s;
            d.size1 = glm::vec2(2.4f, 2.4f) * s;
            d.rot = rand01() * kTwoPi;
            d.rotVel = 1.2f;
            d.color0 = glm::vec4(0.95f, 0.30f, 0.06f, 0.88f);
            d.color1 = glm::vec4(0.35f, 0.08f, 0.02f, 0.0f);
            d.tex = VfxTex::FireBurst;
            d.additive = false;
            d.life = 0.42f;
            spawn(d);
        }
        {
            ParticleDesc d;
            d.pos = pos;
            d.size0 = glm::vec2(0.60f, 0.60f) * s;
            d.size1 = glm::vec2(2.1f, 2.1f) * s;
            d.rot = rand01() * kTwoPi;
            d.rotVel = 1.5f;
            d.color0 = glm::vec4(1.15f, 0.075f, 0.008f, 0.95f);
            d.color1 = glm::vec4(1.30f, 0.26f, 0.035f, 0.0f);
            d.tex = VfxTex::FireBurst;
            d.additive = true;
            d.life = 0.36f;
            spawn(d);
        }
        for (int i = 0; i < 3; ++i) {   // 残留火舌
            ParticleDesc d;
            d.pos = pos + glm::vec3((rand01() - 0.5f) * 0.8f * s, (rand01() - 0.5f) * 0.8f * s,
                                    0.15f + 0.3f * rand01());
            d.vel = glm::vec3((rand01() - 0.5f) * 1.0f, (rand01() - 0.5f) * 1.0f, 1.2f + 0.8f * rand01());
            d.size0 = glm::vec2(0.55f, 0.72f) * s;
            d.size1 = glm::vec2(0.22f, 0.28f) * s;
            d.rot = rand01() * kTwoPi;
            d.rotVel = (rand01() - 0.5f) * 3.0f;
            d.color0 = glm::vec4(1.30f, 0.26f, 0.035f, 0.85f);
            d.color1 = glm::vec4(0.95f, 0.045f, 0.004f, 0.0f);
            d.tex = i == 0 ? VfxTex::FlameB : VfxTex::Flame;
            d.gravity = -0.8f;
            d.life = 0.45f + 0.20f * rand01();
            spawn(d);
        }
        burst(pos, glm::vec4(1.15f, 0.30f, 0.045f, 0.95f), 16, 4.6f, 0.24f, VfxTex::Sparkle, 0.46f, 2.2f, 0.65f, 1.8f);
        for (int i = 0; i < 4; ++i) {   // 延迟黑烟
            ParticleDesc sm;
            sm.pos = pos + glm::vec3((rand01() - 0.5f) * 0.6f * s, (rand01() - 0.5f) * 0.6f * s, 0.15f);
            sm.vel = glm::vec3((rand01() - 0.5f) * 0.9f, (rand01() - 0.5f) * 0.9f, 1.0f + rand01());
            sm.size0 = glm::vec2(0.55f, 0.55f) * s;
            sm.size1 = glm::vec2(1.3f, 1.3f) * s;
            sm.rot = rand01() * kTwoPi;
            sm.rotVel = (rand01() - 0.5f) * 1.4f;
            sm.color0 = glm::vec4(0.06f, 0.055f, 0.05f, 0.5f);
            sm.color1 = glm::vec4(0.09f, 0.08f, 0.07f, 0.0f);
            sm.tex = VfxTex::SmokeB;
            sm.additive = false;
            sm.drag = 1.2f;
            sm.life = 0.70f + 0.35f * rand01();
            spawn(sm);
        }
        ring(ringPos, 0.35f, 2.4f * s, 0.36f, glm::vec4(1.15f, 0.075f, 0.008f, 0.72f), VfxTex::RingSoft);
        ring(ringPos, 0.20f, 1.5f * s, 0.30f, glm::vec4(1.30f, 0.26f, 0.035f, 0.55f), VfxTex::Ring);
        addShake(hitEnemy ? 0.060f : 0.040f, 0.20f);
    } else if (element == Element::Water) {
        // 短促阵雨：云团上浮 + 14 Drop 从 +1.5m 落下 + 扁平涟漪 + 水雾 + 气泡 + 星爆
        for (int i = 0; i < 3; ++i) {
            ParticleDesc cl;
            cl.pos = pos + glm::vec3((rand01() - 0.5f) * 0.8f, (rand01() - 0.5f) * 0.8f,
                                     0.55f + 0.15f * static_cast<float>(i));
            cl.vel = glm::vec3((rand01() - 0.5f) * 0.5f, (rand01() - 0.5f) * 0.5f, 0.55f);
            cl.size0 = glm::vec2(0.70f, 0.50f) * s;
            cl.size1 = glm::vec2(1.25f, 0.85f) * s;
            cl.rot = rand01() * kTwoPi;
            cl.color0 = glm::vec4(0.14f, 0.20f, 0.32f, 0.62f);
            cl.color1 = glm::vec4(0.10f, 0.15f, 0.26f, 0.0f);
            cl.tex = i == 0 ? VfxTex::SmokeB : VfxTex::Smoke;
            cl.additive = false;
            cl.drag = 1.0f;
            cl.life = 0.65f + 0.15f * rand01();
            spawn(cl);
        }
        for (int i = 0; i < 14; ++i) {
            const glm::vec3 rd = randDir();
            ParticleDesc d;
            d.pos = pos + glm::vec3(rd.x * 0.9f * s, rd.y * 0.9f * s, 1.5f + 0.3f * rand01());
            d.vel = glm::vec3(rd.x * 0.8f, rd.y * 0.8f, -2.0f - 1.5f * rand01());
            d.size0 = glm::vec2(0.14f, 0.34f);
            d.size1 = glm::vec2(0.08f, 0.18f);
            d.color0 = glm::vec4(0.16f, 0.95f, 1.90f, 0.86f);
            d.color1 = glm::vec4(1.25f, 1.50f, 1.75f, 0.0f);
            d.tex = VfxTex::Drop;
            d.gravity = 9.5f;
            d.life = 0.50f + 0.20f * rand01();
            spawn(d);
        }
        ring(ringPos, 0.30f, 1.7f * s, 0.34f, glm::vec4(0.16f, 0.95f, 1.90f, 0.75f), VfxTex::RingSoft);
        ring(ringPos, 0.20f, 1.1f * s, 0.28f, glm::vec4(1.25f, 1.50f, 1.75f, 0.55f), VfxTex::Ring);
        for (int i = 0; i < 4; ++i) {   // 水雾
            ParticleDesc mist;
            mist.pos = pos + glm::vec3((rand01() - 0.5f) * 1.4f * s, (rand01() - 0.5f) * 1.4f * s, 0.15f);
            mist.vel = glm::vec3((rand01() - 0.5f) * 0.8f, (rand01() - 0.5f) * 0.8f, 0.7f + 0.4f * rand01());
            mist.size0 = glm::vec2(0.50f, 0.50f) * s;
            mist.size1 = glm::vec2(1.1f, 1.1f) * s;
            mist.color0 = glm::vec4(0.12f, 0.20f, 0.34f, 0.32f);
            mist.color1 = glm::vec4(0.14f, 0.22f, 0.36f, 0.0f);
            mist.tex = VfxTex::SmokeWisp;
            mist.additive = false;
            mist.drag = 1.0f;
            mist.life = 0.60f + 0.20f * rand01();
            spawn(mist);
        }
        for (int i = 0; i < 3; ++i) {   // 气泡
            ParticleDesc bub;
            bub.pos = pos + glm::vec3((rand01() - 0.5f) * 1.0f * s, (rand01() - 0.5f) * 1.0f * s,
                                      0.2f + 0.3f * rand01());
            bub.vel = glm::vec3(0.0f, 0.0f, 0.9f + 0.5f * rand01());
            bub.size0 = glm::vec2(0.18f, 0.18f);
            bub.size1 = glm::vec2(0.28f, 0.28f);
            bub.color0 = glm::vec4(1.25f, 1.50f, 1.75f, 0.70f);
            bub.color1 = glm::vec4(0.16f, 0.95f, 1.90f, 0.0f);
            bub.tex = VfxTex::Bubble;
            bub.life = 0.45f;
            spawn(bub);
        }
        burst(pos, glm::vec4(0.16f, 0.95f, 1.90f, 0.9f), 6, 3.2f, 0.24f, VfxTex::Sparkle, 0.30f, 5.0f, 0.2f, 2.0f);
        {
            ParticleDesc splash;
            splash.pos = pos;
            splash.size0 = glm::vec2(0.35f, 0.35f) * s;
            splash.size1 = glm::vec2(1.1f, 1.1f) * s;
            splash.rot = rand01() * kTwoPi;
            splash.color0 = glm::vec4(1.25f, 1.50f, 1.75f, 0.85f);
            splash.color1 = withAlpha(col, 0.0f);
            splash.tex = VfxTex::Star;
            splash.life = 0.22f;
            spawn(splash);
        }
        addShake(hitEnemy ? 0.030f : 0.018f, 0.14f);
    } else {
        // 小龙卷崩散：Twirl/Spiral 扩张 + SlashB/C 交叉弧光 + 9 Leaf 抛出 + 尘 + 外扩 RingSoft
        for (int i = 0; i < 2; ++i) {
            ParticleDesc d;
            d.pos = pos;
            d.size0 = glm::vec2(0.70f, 0.70f) * s;
            d.size1 = glm::vec2(2.0f, 2.0f) * s;
            d.rot = rand01() * kTwoPi;
            d.rotVel = (i == 0 ? 7.0f : -6.0f);
            d.color0 = i == 0 ? glm::vec4(0.08f, 0.60f, 0.36f, 0.82f) : glm::vec4(0.02f, 0.38f, 0.20f, 0.78f);
            d.color1 = glm::vec4(0.02f, 0.38f, 0.20f, 0.0f);
            d.tex = i == 0 ? VfxTex::Twirl : VfxTex::Spiral;
            d.life = 0.32f;
            spawn(d);
        }
        for (int i = 0; i < 2; ++i) {
            ParticleDesc arc;
            arc.pos = pos;
            arc.size0 = glm::vec2(0.60f, 0.60f) * s;
            arc.size1 = glm::vec2(1.7f, 1.7f) * s;
            arc.rot = rand01() * kTwoPi;
            arc.rotVel = (i == 0 ? 5.0f : -5.0f);
            arc.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.85f);
            arc.color1 = withAlpha(col, 0.0f);
            arc.tex = i == 0 ? VfxTex::SlashB : VfxTex::SlashC;
            arc.life = 0.26f;
            spawn(arc);
        }
        for (int i = 0; i < 9; ++i) {
            const glm::vec3 rd = randDir();
            ParticleDesc leaf;
            leaf.pos = pos;
            leaf.vel = glm::vec3(rd.x, rd.y, std::abs(rd.z) * 0.8f + 0.4f) * (3.4f + 1.6f * rand01());
            leaf.size0 = glm::vec2(0.30f, 0.30f);
            leaf.size1 = glm::vec2(0.12f, 0.12f);
            leaf.rot = rand01() * kTwoPi;
            leaf.rotVel = (rand01() - 0.5f) * 12.0f;
            leaf.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.92f);
            leaf.color1 = withAlpha(col, 0.0f);
            leaf.tex = VfxTex::Leaf;
            leaf.gravity = 4.5f;
            leaf.drag = 1.7f;
            leaf.life = 0.50f + 0.20f * rand01();
            spawn(leaf);
        }
        for (int i = 0; i < 3; ++i) {
            ParticleDesc dust;
            dust.pos = pos + glm::vec3((rand01() - 0.5f) * 0.6f, (rand01() - 0.5f) * 0.6f, 0.1f);
            dust.vel = glm::vec3((rand01() - 0.5f) * 1.2f, (rand01() - 0.5f) * 1.2f, 0.5f);
            dust.size0 = glm::vec2(0.50f, 0.50f) * s;
            dust.size1 = glm::vec2(1.1f, 1.1f) * s;
            dust.color0 = glm::vec4(0.18f, 0.18f, 0.17f, 0.30f);
            dust.color1 = glm::vec4(0.20f, 0.20f, 0.19f, 0.0f);
            dust.tex = VfxTex::SmokeWisp;
            dust.additive = false;
            dust.life = 0.60f;
            spawn(dust);
        }
        ring(ringPos, 0.25f, 1.7f * s, 0.30f, glm::vec4(0.08f, 0.60f, 0.36f, 0.55f), VfxTex::RingSoft);
        addShake(hitEnemy ? 0.030f : 0.016f, 0.14f);
    }
}

void VfxSystem::channelCharge(Element element, const glm::vec3& origin, float age, float dt)
{
    if (!enabled_) return;
    const glm::vec4 col = elementColor(element, 0.9f);
    const float rate = 46.0f;
    const int n = std::max(1, static_cast<int>(std::round(rate * dt)));
    for (int i = 0; i < n; ++i) {
        const float a = rand01() * kTwoPi;
        const float r = 0.7f + rand01() * 0.9f;
        const glm::vec3 off(std::cos(a) * r, std::sin(a) * r, (rand01() - 0.35f) * 0.9f);
        ParticleDesc d;
        d.pos = origin + off;
        d.vel = -off * 3.0f;   // 向施法点汇聚
        d.size0 = glm::vec2(0.26f, 0.26f);
        d.size1 = glm::vec2(0.05f, 0.05f);
        d.rot = rand01() * kTwoPi;
        d.rotVel = (rand01() - 0.5f) * 8.0f;
        d.color0 = col;
        d.color1 = withAlpha(col, 0.0f);
        if (element == Element::Fire) {
            const float pick = rand01();
            if (pick < 0.45f) {
                d.tex = VfxTex::FlameB;
                d.size0 = glm::vec2(0.30f, 0.38f);
                d.color0 = glm::vec4(1.15f, 0.075f, 0.008f, 0.9f);
            } else if (pick < 0.80f) {
                d.tex = VfxTex::Flame;
            } else {
                d.tex = VfxTex::Sparkle;
                d.color0 = glm::vec4(1.30f, 0.26f, 0.035f, 0.95f);
            }
        } else if (element == Element::Water) {
            const float pick = rand01();
            if (pick < 0.40f) {
                d.tex = VfxTex::Drop;
                d.size0 = glm::vec2(0.18f, 0.34f);
            } else if (pick < 0.75f) {
                d.tex = VfxTex::Bubble;
                d.color0 = glm::vec4(1.25f, 1.50f, 1.75f, 0.85f);
            } else {
                d.tex = VfxTex::Sparkle;
            }
        } else {
            const float pick = rand01();
            if (pick < 0.45f) {
                d.tex = VfxTex::Leaf;
                d.size0 = glm::vec2(0.28f, 0.28f);
                d.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.9f);
            } else if (pick < 0.75f) {
                d.tex = VfxTex::Streak;
                d.size0 = glm::vec2(0.40f, 0.14f);
                d.rot = a + 1.57f;
            } else {
                d.tex = VfxTex::Twirl;
            }
        }
        d.drag = 0.6f;
        d.life = 0.26f + 0.1f * std::min(age, 1.2f);
        spawn(d);
    }
    if (rand01() < std::clamp(dt * 5.0f, 0.0f, 1.0f)) glint(origin, withAlpha(col, 0.72f), 0.30f);
}

void VfxSystem::channelErupt(Element element, const glm::vec3& origin, const glm::vec3& focus, const glm::vec3& dir)
{
    if (!enabled_) return;
    const glm::vec4 col = elementColor(element);
    const glm::vec3 d = glm::length(dir) > 1.0e-5f ? glm::normalize(dir) : glm::vec3(0.0f, 1.0f, 0.0f);
    if (element == Element::Wind) {
        // 大龙卷登场：底部尘环 + 叶片/弧光爆散 + Twirl 气流 + 初始 2 条螺旋
        ring(glm::vec3(focus.x, focus.y, focus.z + 0.02f), 0.5f, 2.3f, 0.40f, glm::vec4(0.08f, 0.60f, 0.36f, 0.70f),
             VfxTex::RingSoft);
        for (int i = 0; i < 12; ++i) {
            const glm::vec3 rd = randDir();
            ParticleDesc leaf;
            leaf.pos = focus + glm::vec3(rd.x, rd.y, 0.4f + std::abs(rd.z) * 2.2f);
            leaf.vel = glm::vec3(rd.x, rd.y, 0.6f) * (3.0f + 2.0f * rand01());
            leaf.size0 = glm::vec2(0.32f, 0.32f);
            leaf.size1 = glm::vec2(0.12f, 0.12f);
            leaf.rot = rand01() * kTwoPi;
            leaf.rotVel = (rand01() - 0.5f) * 12.0f;
            leaf.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.92f);
            leaf.color1 = glm::vec4(0.02f, 0.38f, 0.20f, 0.0f);
            leaf.tex = VfxTex::Leaf;
            leaf.gravity = 4.0f;
            leaf.drag = 1.8f;
            leaf.life = 0.70f + 0.30f * rand01();
            spawn(leaf);
        }
        burst(focus + glm::vec3(0.0f, 0.0f, 0.6f), glm::vec4(0.08f, 0.60f, 0.36f, 0.85f), 8, 4.2f, 0.50f,
              VfxTex::Twirl, 0.42f, 0.4f, 0.5f, 1.6f);
        for (int i = 0; i < 2; ++i) {
            ParticleDesc arc;
            arc.pos = focus + glm::vec3(0.0f, 0.0f, 0.8f + 0.8f * static_cast<float>(i));
            arc.size0 = glm::vec2(1.2f, 1.2f);
            arc.size1 = glm::vec2(2.6f, 2.6f);
            arc.rot = rand01() * kTwoPi;
            arc.rotVel = (i == 0 ? 4.0f : -4.0f);
            arc.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.85f);
            arc.color1 = withAlpha(col, 0.0f);
            arc.tex = i == 0 ? VfxTex::SlashB : VfxTex::SlashC;
            arc.life = 0.32f;
            spawn(arc);
        }
        for (int k = 0; k < 2; ++k) {
            RibbonDesc rd;
            const float phase = static_cast<float>(k) * 3.14159f;
            for (int i = 0; i <= 12; ++i) {
                const float s = static_cast<float>(i) / 12.0f;
                const float ang = phase + s * 10.5f;
                const float rad = (s < 0.55f) ? (0.45f + 0.90f * (s / 0.55f))
                                              : (1.35f - 0.55f * ((s - 0.55f) / 0.45f));
                rd.points.push_back(focus + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad, 0.05f + s * 4.2f));
            }
            rd.widthStart = 0.34f;
            rd.widthEnd = 0.07f;
            rd.color = glm::vec4(0.08f, 0.60f, 0.36f, 0.60f);
            rd.colorEnd = glm::vec4(0.45f, 0.85f, 0.68f, 0.80f);
            rd.coreColor = glm::vec4(0.45f, 0.85f, 0.68f, 0.70f);
            rd.tex = VfxTex::Streak;
            rd.life = 0.25f;
            ribbon(rd);
        }
        addShake(0.045f, 0.22f);
    } else if (element == Element::Water) {
        // 雨云登场：云团 + 首轮雨滴 + 双涟漪
        for (int i = 0; i < 6; ++i) {
            const float ang = static_cast<float>(i) * (kTwoPi / 6.0f);
            ParticleDesc cl;
            cl.pos = focus + glm::vec3(std::cos(ang) * 1.6f, std::sin(ang) * 1.6f, 5.0f + rand01() * 0.4f);
            cl.vel = glm::vec3(0.0f, 0.0f, 0.25f);
            cl.size0 = glm::vec2(1.1f, 0.75f);
            cl.size1 = glm::vec2(2.4f, 1.5f);
            cl.rot = rand01() * kTwoPi;
            cl.color0 = glm::vec4(0.14f, 0.20f, 0.32f, 0.66f);
            cl.color1 = glm::vec4(0.07f, 0.11f, 0.20f, 0.0f);
            cl.tex = i % 2 == 0 ? VfxTex::SmokeB : VfxTex::Smoke;
            cl.additive = false;
            cl.drag = 0.5f;
            cl.life = 0.80f + 0.20f * rand01();
            spawn(cl);
        }
        for (int i = 0; i < 16; ++i) {
            const float ang = rand01() * kTwoPi;
            const float rad = std::sqrt(rand01()) * 2.1f;
            ParticleDesc dr;
            dr.pos = focus + glm::vec3(std::cos(ang) * rad, std::sin(ang) * rad, 4.6f + 0.2f * rand01());
            dr.vel = glm::vec3(0.0f, 0.0f, -4.0f - 2.0f * rand01());
            dr.size0 = glm::vec2(0.14f, 0.42f);
            dr.size1 = glm::vec2(0.08f, 0.24f);
            dr.color0 = glm::vec4(0.16f, 0.95f, 1.90f, 0.80f);
            dr.color1 = glm::vec4(1.25f, 1.50f, 1.75f, 0.0f);
            dr.tex = VfxTex::Drop;
            dr.gravity = 9.0f;
            dr.life = 0.55f + 0.25f * rand01();
            spawn(dr);
        }
        ring(glm::vec3(focus.x, focus.y, focus.z + 0.04f), 0.4f, 2.4f, 0.45f, glm::vec4(0.16f, 0.95f, 1.90f, 0.66f),
             VfxTex::RingSoft);
        ring(glm::vec3(focus.x, focus.y, focus.z + 0.06f), 0.3f, 1.6f, 0.38f, glm::vec4(1.25f, 1.50f, 1.75f, 0.50f),
             VfxTex::Ring);
        addShake(0.040f, 0.20f);
    } else {
        // 火球炎爆登场：Flash + 2.6m 爆炸环 + 火舌 + 18 火星 + 黑烟
        ParticleDesc fl;
        fl.pos = origin + d * 0.5f;
        fl.size0 = glm::vec2(0.8f, 0.8f);
        fl.size1 = glm::vec2(2.0f, 2.0f);
        fl.color0 = glm::vec4(1.35f, 0.62f, 0.18f, 0.95f);
        fl.color1 = glm::vec4(1.15f, 0.075f, 0.008f, 0.0f);
        fl.tex = VfxTex::Flash;
        fl.life = 0.20f;
        spawn(fl);
        ring(glm::vec3(focus.x, focus.y, focus.z + 0.05f), 0.5f, 2.6f, 0.42f, glm::vec4(1.15f, 0.075f, 0.008f, 0.78f),
             VfxTex::RingSoft);
        ring(glm::vec3(focus.x, focus.y, focus.z + 0.07f), 0.3f, 1.8f, 0.36f, glm::vec4(1.30f, 0.26f, 0.035f, 0.60f),
             VfxTex::Ring);
        {
            ParticleDesc bl;
            bl.pos = focus + glm::vec3(0.0f, 0.0f, 1.2f);
            bl.size0 = glm::vec2(1.4f, 1.4f);
            bl.size1 = glm::vec2(2.8f, 2.8f);
            bl.rot = rand01() * kTwoPi;
            bl.color0 = glm::vec4(1.15f, 0.075f, 0.008f, 0.90f);
            bl.color1 = glm::vec4(0.35f, 0.08f, 0.02f, 0.0f);
            bl.tex = VfxTex::FireBurst;
            bl.life = 0.44f;
            spawn(bl);
        }
        for (int i = 0; i < 3; ++i) {
            ParticleDesc tongue;
            tongue.pos = focus + glm::vec3((rand01() - 0.5f) * 1.4f, (rand01() - 0.5f) * 1.4f, 0.5f);
            tongue.vel = glm::vec3(0.0f, 0.0f, 2.6f + 1.5f * rand01());
            tongue.size0 = glm::vec2(1.0f, 1.3f);
            tongue.size1 = glm::vec2(0.4f, 0.5f);
            tongue.rot = rand01() * kTwoPi;
            tongue.rotVel = (rand01() - 0.5f) * 3.0f;
            tongue.color0 = glm::vec4(1.15f, 0.075f, 0.008f, 0.90f);
            tongue.color1 = glm::vec4(1.30f, 0.26f, 0.035f, 0.0f);
            tongue.tex = i == 0 ? VfxTex::FlameB : VfxTex::Flame;
            tongue.gravity = -1.0f;
            tongue.life = 0.50f + 0.25f * rand01();
            spawn(tongue);
        }
        burst(focus + glm::vec3(0.0f, 0.0f, 0.8f), glm::vec4(1.15f, 0.30f, 0.045f, 0.95f), 18, 5.2f, 0.26f,
              VfxTex::Sparkle, 0.55f, 2.2f, 0.7f, 1.7f);
        for (int i = 0; i < 4; ++i) {
            ParticleDesc sm;
            sm.pos = focus + glm::vec3((rand01() - 0.5f) * 1.6f, (rand01() - 0.5f) * 1.6f, 1.4f + rand01());
            sm.vel = glm::vec3((rand01() - 0.5f) * 0.8f, (rand01() - 0.5f) * 0.8f, 1.2f + rand01());
            sm.size0 = glm::vec2(0.8f, 0.8f);
            sm.size1 = glm::vec2(1.8f, 1.8f);
            sm.rot = rand01() * kTwoPi;
            sm.color0 = glm::vec4(0.06f, 0.055f, 0.05f, 0.42f);
            sm.color1 = glm::vec4(0.09f, 0.08f, 0.07f, 0.0f);
            sm.tex = VfxTex::SmokeB;
            sm.additive = false;
            sm.life = 0.85f + 0.30f * rand01();
            spawn(sm);
        }
        addShake(0.075f, 0.30f);
        addFlash(0.14f, glm::vec3(1.0f, 0.6f, 0.25f), 0.18f);
    }
}

void VfxSystem::channelRelease(Element element, const glm::vec3& origin, const glm::vec3& focus,
                               const glm::vec3& dir, float range)
{
    if (!enabled_) return;
    const glm::vec4 col = elementColor(element);
    const glm::vec3 d = glm::length(dir) > 1.0e-5f ? glm::normalize(dir) : glm::vec3(0.0f, 1.0f, 0.0f);
    if (element == Element::Wind) {
        // 龙卷收束：叶片与弧光向外炸散 + 尘环 + 外扩 RingSoft
        ring(glm::vec3(focus.x, focus.y, focus.z + 0.05f), 0.4f, 2.6f, 0.42f, glm::vec4(0.08f, 0.60f, 0.36f, 0.60f),
             VfxTex::RingSoft);
        for (int i = 0; i < 14; ++i) {
            const glm::vec3 rd = randDir();
            ParticleDesc leaf;
            leaf.pos = focus + glm::vec3(rd.x * 0.4f, rd.y * 0.4f, 0.5f + std::abs(rd.z) * 1.6f);
            leaf.vel = glm::vec3(rd.x, rd.y, 0.35f) * (5.5f + 3.0f * rand01());
            leaf.size0 = glm::vec2(0.34f, 0.34f);
            leaf.size1 = glm::vec2(0.12f, 0.12f);
            leaf.rot = rand01() * kTwoPi;
            leaf.rotVel = (rand01() - 0.5f) * 14.0f;
            leaf.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.94f);
            leaf.color1 = glm::vec4(0.02f, 0.38f, 0.20f, 0.0f);
            leaf.tex = VfxTex::Leaf;
            leaf.gravity = 4.2f;
            leaf.drag = 1.6f;
            leaf.life = 0.60f + 0.30f * rand01();
            spawn(leaf);
        }
        for (int i = 0; i < 2; ++i) {
            ParticleDesc arc;
            arc.pos = focus + glm::vec3(0.0f, 0.0f, 0.9f + 0.7f * static_cast<float>(i));
            arc.size0 = glm::vec2(1.4f, 1.4f);
            arc.size1 = glm::vec2(2.8f, 2.8f);
            arc.rot = rand01() * kTwoPi;
            arc.rotVel = (i == 0 ? 6.0f : -6.0f);
            arc.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.88f);
            arc.color1 = withAlpha(col, 0.0f);
            arc.tex = i == 0 ? VfxTex::SlashB : VfxTex::SlashC;
            arc.life = 0.34f;
            spawn(arc);
        }
        for (int i = 0; i < 4; ++i) {
            ParticleDesc dust;
            dust.pos = focus + glm::vec3((rand01() - 0.5f) * 1.2f, (rand01() - 0.5f) * 1.2f, 0.15f);
            dust.vel = glm::vec3((rand01() - 0.5f) * 1.6f, (rand01() - 0.5f) * 1.6f, 0.5f);
            dust.size0 = glm::vec2(0.6f, 0.6f);
            dust.size1 = glm::vec2(1.5f, 1.5f);
            dust.color0 = glm::vec4(0.18f, 0.18f, 0.17f, 0.30f);
            dust.color1 = glm::vec4(0.20f, 0.20f, 0.19f, 0.0f);
            dust.tex = VfxTex::SmokeWisp;
            dust.additive = false;
            dust.life = 0.55f;
            spawn(dust);
        }
        burst(focus + glm::vec3(0.0f, 0.0f, 1.4f), glm::vec4(0.08f, 0.60f, 0.36f, 0.60f), 5, 3.6f, 0.70f,
              VfxTex::Twirl, 0.42f, 0.4f, 0.4f, 1.8f);
        addShake(0.045f, 0.22f);
    } else if (element == Element::Water) {
        // 雨云上抬消散：最后一轮水冠（环形上抛水滴）+ 大涟漪
        for (int i = 0; i < 14; ++i) {
            const float ang = static_cast<float>(i) * (kTwoPi / 14.0f);
            ParticleDesc dr;
            dr.pos = focus + glm::vec3(std::cos(ang) * 1.2f, std::sin(ang) * 1.2f, 0.12f);
            dr.vel = glm::vec3(std::cos(ang) * 1.8f, std::sin(ang) * 1.8f, 4.6f + 1.2f * rand01());
            dr.size0 = glm::vec2(0.16f, 0.36f);
            dr.size1 = glm::vec2(0.08f, 0.18f);
            dr.color0 = glm::vec4(1.25f, 1.50f, 1.75f, 0.85f);
            dr.color1 = glm::vec4(0.16f, 0.95f, 1.90f, 0.0f);
            dr.tex = VfxTex::Drop;
            dr.gravity = 9.5f;
            dr.life = 0.60f + 0.20f * rand01();
            spawn(dr);
        }
        for (int i = 0; i < 5; ++i) {
            ParticleDesc cl;
            cl.pos = focus + glm::vec3((rand01() - 0.5f) * 3.0f, (rand01() - 0.5f) * 2.0f, 5.0f + rand01() * 0.6f);
            cl.vel = glm::vec3(0.0f, 0.0f, 1.4f + 0.6f * rand01());
            cl.size0 = glm::vec2(1.6f, 1.0f);
            cl.size1 = glm::vec2(0.6f, 0.4f);
            cl.rot = rand01() * kTwoPi;
            cl.color0 = glm::vec4(0.14f, 0.20f, 0.32f, 0.50f);
            cl.color1 = glm::vec4(0.10f, 0.15f, 0.26f, 0.0f);
            cl.tex = i % 2 == 0 ? VfxTex::SmokeB : VfxTex::Smoke;
            cl.additive = false;
            cl.drag = 0.8f;
            cl.life = 0.90f + 0.20f * rand01();
            spawn(cl);
        }
        ring(glm::vec3(focus.x, focus.y, focus.z + 0.05f), 0.5f, 3.0f, 0.50f, glm::vec4(1.25f, 1.50f, 1.75f, 0.60f),
             VfxTex::RingSoft);
        ring(glm::vec3(focus.x, focus.y, focus.z + 0.07f), 0.4f, 2.0f, 0.42f, glm::vec4(0.16f, 0.95f, 1.90f, 0.50f),
             VfxTex::Ring);
        addShake(0.040f, 0.20f);
    } else {
        // 炎爆收束：火风暴内收 + 黑烟 + 余烬 + 地面火环扩散 + 强闪光
        ring(glm::vec3(focus.x, focus.y, focus.z + 0.06f), 2.4f, 0.4f, 0.42f, glm::vec4(1.15f, 0.075f, 0.008f, 0.80f),
             VfxTex::RingSoft);
        ring(glm::vec3(focus.x, focus.y, focus.z + 0.08f), 0.4f, 2.8f, 0.50f, glm::vec4(1.30f, 0.26f, 0.035f, 0.60f),
             VfxTex::Ring);
        {
            ParticleDesc fl;
            fl.pos = focus + glm::vec3(0.0f, 0.0f, 1.2f);
            fl.size0 = glm::vec2(3.0f, 3.0f);
            fl.size1 = glm::vec2(0.8f, 0.8f);
            fl.color0 = glm::vec4(1.35f, 0.62f, 0.18f, 0.90f);
            fl.color1 = glm::vec4(1.15f, 0.075f, 0.008f, 0.0f);
            fl.tex = VfxTex::Flash;
            fl.life = 0.26f;
            spawn(fl);
        }
        for (int i = 0; i < 6; ++i) {
            ParticleDesc sm;
            sm.pos = focus + glm::vec3((rand01() - 0.5f) * 2.2f, (rand01() - 0.5f) * 2.2f, 1.0f + rand01() * 1.8f);
            sm.vel = glm::vec3((rand01() - 0.5f) * 0.6f, (rand01() - 0.5f) * 0.6f, 1.0f + 0.8f * rand01());
            sm.size0 = glm::vec2(1.0f, 1.0f);
            sm.size1 = glm::vec2(2.4f, 2.4f);
            sm.rot = rand01() * kTwoPi;
            sm.color0 = glm::vec4(0.05f, 0.045f, 0.04f, 0.50f);
            sm.color1 = glm::vec4(0.08f, 0.07f, 0.06f, 0.0f);
            sm.tex = VfxTex::SmokeB;
            sm.additive = false;
            sm.drag = 0.8f;
            sm.life = 1.0f + 0.4f * rand01();
            spawn(sm);
        }
        burst(focus + glm::vec3(0.0f, 0.0f, 0.8f), glm::vec4(1.15f, 0.30f, 0.045f, 0.95f), 14, 4.4f, 0.24f,
              VfxTex::Sparkle, 0.60f, 2.4f, 0.7f, 1.6f);
        for (int i = 0; i < 2; ++i) {
            ParticleDesc tongue;
            tongue.pos = focus + glm::vec3((rand01() - 0.5f) * 1.6f, (rand01() - 0.5f) * 1.6f,
                                           0.4f + 1.2f * static_cast<float>(i));
            tongue.vel = glm::vec3(0.0f, 0.0f, 2.0f + rand01());
            tongue.size0 = glm::vec2(1.2f, 1.5f);
            tongue.size1 = glm::vec2(0.4f, 0.5f);
            tongue.rot = rand01() * kTwoPi;
            tongue.color0 = glm::vec4(1.15f, 0.075f, 0.008f, 0.85f);
            tongue.color1 = glm::vec4(0.35f, 0.08f, 0.02f, 0.0f);
            tongue.tex = i == 0 ? VfxTex::FlameB : VfxTex::Flame;
            tongue.gravity = -1.0f;
            tongue.life = 0.55f;
            spawn(tongue);
        }
        addShake(0.070f, 0.28f);
        addFlash(0.10f, glm::vec3(1.0f, 0.6f, 0.25f), 0.16f);
    }
    (void)origin;
    (void)d;
    (void)range;
}

void VfxSystem::channelStream(Element element, const glm::vec3& origin, const glm::vec3& dir,
                              const glm::vec3& end, float age, float dt)
{
    if (!enabled_) return;
    const glm::vec3 d = glm::length(dir) > 1.0e-5f ? glm::normalize(dir) : glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec3 side(-d.y, d.x, 0.0f);
    const glm::vec3 up = glm::normalize(glm::cross(side, d) + glm::vec3(1.0e-4f, 0.0f, 0.0f));
    const float length = glm::length(end - origin);
    const glm::vec4 col = elementColor(element);
    const float rate = element == Element::Fire ? 150.0f : (element == Element::Water ? 140.0f : 120.0f);
    const int n = std::max(1, static_cast<int>(std::round(rate * dt)));
    for (int i = 0; i < n; ++i) {
        const float along = rand01() * std::max(0.2f, length);
        const float rad = std::sqrt(rand01()) * (0.25f + along * 0.045f);
        const float ang = rand01() * kTwoPi;
        const glm::vec3 off = side * std::cos(ang) * rad + up * std::sin(ang) * rad;
        ParticleDesc p;
        p.pos = origin + d * along + off;
        p.vel = d * (5.0f + rand01() * 4.0f) + off * 0.8f;
        p.rot = rand01() * kTwoPi;
        p.rotVel = (rand01() - 0.5f) * 6.0f;
        if (element == Element::Fire) {
            const float pick = rand01();
            p.size0 = glm::vec2(0.70f, 0.70f) * (0.8f + 0.4f * rand01());
            p.size1 = glm::vec2(0.22f, 0.22f);
            p.color0 = glm::vec4(1.15f, 0.075f, 0.008f, 0.86f);
            p.color1 = glm::vec4(0.95f, 0.045f, 0.004f, 0.0f);
            p.tex = pick < 0.45f ? VfxTex::Flame : (pick < 0.8f ? VfxTex::FireBurst : VfxTex::FlameB);
            if (pick >= 0.8f) p.color0 = glm::vec4(1.30f, 0.26f, 0.035f, 0.88f);
            p.additive = true;
            p.gravity = -1.5f;
            p.life = 0.22f + 0.12f * rand01();
        } else if (element == Element::Water) {
            const float pick = rand01();
            p.size0 = glm::vec2(0.50f, 0.50f) * (0.8f + 0.5f * rand01());
            p.size1 = glm::vec2(0.14f, 0.14f);
            p.color0 = glm::vec4(0.16f, 0.95f, 1.90f, 0.85f);
            p.color1 = glm::vec4(1.25f, 1.50f, 1.75f, 0.0f);
            if (pick < 0.4f) {
                p.tex = VfxTex::Drop;
                p.size0 = glm::vec2(0.16f, 0.36f);
            } else if (pick < 0.65f) {
                p.tex = VfxTex::Bubble;
                p.color0 = glm::vec4(1.25f, 1.50f, 1.75f, 0.75f);
            } else if (pick < 0.85f) {
                p.tex = VfxTex::Glow;
            } else {
                p.tex = VfxTex::Streak;
                p.size0 = glm::vec2(0.52f, 0.20f);
                p.rot = ang + 1.57f;
            }
            p.additive = true;
            p.gravity = 3.2f;
            p.life = 0.20f + 0.12f * rand01();
        } else {
            const float pick = rand01();
            p.size0 = glm::vec2(0.75f, 0.75f) * (0.8f + 0.5f * rand01());
            p.size1 = glm::vec2(0.20f, 0.20f);
            p.color0 = glm::vec4(0.08f, 0.60f, 0.36f, 0.80f);
            p.color1 = glm::vec4(0.02f, 0.38f, 0.20f, 0.0f);
            if (pick < 0.4f) {
                p.tex = VfxTex::Twirl;
            } else if (pick < 0.68f) {
                p.tex = VfxTex::Spiral;
            } else if (pick < 0.88f) {
                p.tex = VfxTex::Leaf;
                p.size0 = glm::vec2(0.34f, 0.34f);
                p.color0 = glm::vec4(0.45f, 0.85f, 0.68f, 0.86f);
            } else {
                p.tex = VfxTex::Streak;
                p.size0 = glm::vec2(0.4f, 0.14f);
                p.rot = ang + 1.57f;
            }
            p.additive = true;
            p.drag = 0.8f;
            p.life = 0.22f + 0.10f * rand01();
        }
        spawn(p);
    }
    // 火焰通道的烟；水流/气流的末端冲击火花
    if (element == Element::Fire && rand01() < 0.5f) {
        ParticleDesc sm;
        sm.pos = origin + d * (rand01() * std::max(0.4f, length * 0.8f));
        sm.vel = glm::vec3(0.0f, 0.0f, 1.2f) + d * 1.0f;
        sm.size0 = glm::vec2(0.5f, 0.5f);
        sm.size1 = glm::vec2(1.1f, 1.1f);
        sm.color0 = glm::vec4(0.06f, 0.055f, 0.05f, 0.26f);
        sm.color1 = glm::vec4(0.09f, 0.08f, 0.07f, 0.0f);
        sm.tex = VfxTex::SmokeB;
        sm.additive = false;
        sm.life = 0.50f;
        spawn(sm);
    }
    if (age > 0.05f && rand01() < 0.65f) {
        // 末端命中火花
        const glm::vec3 back = -d * 2.4f;
        ParticleDesc s;
        s.pos = end;
        s.vel = back + randDir() * 2.6f;
        s.size0 = glm::vec2(0.34f, 0.34f);
        s.size1 = glm::vec2(0.08f, 0.08f);
        s.rot = rand01() * kTwoPi;
        s.color0 = withAlpha(col, 0.95f);
        s.color1 = withAlpha(col, 0.0f);
        s.tex = VfxTex::Sparkle;
        s.gravity = 1.5f;
        s.life = 0.28f;
        spawn(s);
    }
}

void VfxSystem::blockSpark(const glm::vec3& pos, const glm::vec3& facing)
{
    if (!enabled_) return;
    const glm::vec3 f = glm::length(facing) > 1.0e-5f ? glm::normalize(facing) : glm::vec3(0.0f, 1.0f, 0.0f);
    const glm::vec3 tangent(-f.y, f.x, 0.0f);
    burst(pos, glm::vec4(1.9f, 1.5f, 0.55f, 0.95f), 8, 4.2f, 0.24f, VfxTex::Sparkle, 0.32f, 4.5f, 0.4f, 2.0f);
    {
        ParticleDesc f2;
        f2.pos = pos;
        f2.size0 = glm::vec2(0.4f, 0.4f);
        f2.size1 = glm::vec2(1.0f, 1.0f);
        f2.rot = rand01() * kTwoPi;
        f2.color0 = glm::vec4(1.8f, 1.5f, 0.7f, 0.9f);
        f2.color1 = glm::vec4(1.2f, 0.8f, 0.2f, 0.0f);
        f2.tex = VfxTex::Flash;
        f2.life = 0.14f;
        spawn(f2);
    }
    addShake(0.018f, 0.12f);
    (void)tangent;
}

void VfxSystem::ignitableAmbient(const glm::vec3& pos, float radius, int state, float dt)
{
    if (!enabled_ || !(dt > 0.0f)) return;
    const float r = std::max(0.25f, radius * 0.75f);
    if (state == 1) {
        // 燃烧：向上升腾的火舌（~16/s）+ 火星（~6/s）+ 黑烟（~4/s）。
        if (rand01() < 16.0f * dt) {
            const float a = rand01() * kTwoPi;
            const float rr = std::sqrt(rand01()) * r;
            ParticleDesc d;
            d.pos = pos + glm::vec3(std::cos(a) * rr, std::sin(a) * rr, 0.15f + rand01() * 0.35f);
            d.vel = glm::vec3((rand01() - 0.5f) * 0.5f, (rand01() - 0.5f) * 0.5f, 1.3f + rand01() * 1.2f);
            d.size0 = glm::vec2(0.5f, 0.65f);
            d.size1 = glm::vec2(0.16f, 0.22f);
            d.rot = rand01() * kTwoPi;
            d.rotVel = (rand01() - 0.5f) * 3.0f;
            d.color0 = glm::vec4(1.8f, 0.62f, 0.14f, 0.88f);
            d.color1 = glm::vec4(0.9f, 0.16f, 0.03f, 0.0f);
            d.tex = rand01() < 0.6f ? VfxTex::Flame : VfxTex::FireBurst;
            d.additive = true;
            d.gravity = -0.8f;
            d.life = 0.34f + rand01() * 0.22f;
            spawn(d);
        }
        if (rand01() < 6.0f * dt) {
            ParticleDesc e;
            e.pos = pos + glm::vec3((rand01() - 0.5f) * r * 1.4f, (rand01() - 0.5f) * r * 1.4f, 0.4f);
            e.vel = glm::vec3((rand01() - 0.5f) * 1.2f, (rand01() - 0.5f) * 1.2f, 1.8f + rand01() * 1.4f);
            e.size0 = glm::vec2(0.12f, 0.12f);
            e.size1 = glm::vec2(0.04f, 0.04f);
            e.color0 = glm::vec4(2.0f, 1.1f, 0.35f, 0.95f);
            e.color1 = glm::vec4(1.2f, 0.3f, 0.05f, 0.0f);
            e.tex = VfxTex::Sparkle;
            e.gravity = -0.4f;
            e.life = 0.5f + rand01() * 0.3f;
            spawn(e);
        }
        if (rand01() < 4.0f * dt) {
            ParticleDesc sm;
            sm.pos = pos + glm::vec3((rand01() - 0.5f) * r, (rand01() - 0.5f) * r, 0.6f);
            sm.vel = glm::vec3((rand01() - 0.5f) * 0.5f, (rand01() - 0.5f) * 0.5f, 1.0f + rand01() * 0.6f);
            sm.size0 = glm::vec2(0.45f, 0.45f);
            sm.size1 = glm::vec2(1.1f, 1.1f);
            sm.rot = rand01() * kTwoPi;
            sm.color0 = glm::vec4(0.15f, 0.13f, 0.12f, 0.3f);
            sm.color1 = glm::vec4(0.2f, 0.18f, 0.17f, 0.0f);
            sm.tex = VfxTex::SmokeWisp;
            sm.additive = false;
            sm.drag = 1.0f;
            sm.life = 0.7f + rand01() * 0.4f;
            spawn(sm);
        }
    } else if (state == 2) {
        // 余烬：稀疏暗红火星 + 轻烟。
        if (rand01() < 3.5f * dt) {
            const float a = rand01() * kTwoPi;
            const float rr = std::sqrt(rand01()) * r;
            ParticleDesc sm;
            sm.pos = pos + glm::vec3(std::cos(a) * rr, std::sin(a) * rr, 0.2f);
            sm.vel = glm::vec3((rand01() - 0.5f) * 0.3f, (rand01() - 0.5f) * 0.3f, 0.7f + rand01() * 0.5f);
            sm.size0 = glm::vec2(0.3f, 0.3f);
            sm.size1 = glm::vec2(0.75f, 0.75f);
            sm.rot = rand01() * kTwoPi;
            sm.color0 = glm::vec4(0.16f, 0.14f, 0.13f, 0.24f);
            sm.color1 = glm::vec4(0.2f, 0.18f, 0.17f, 0.0f);
            sm.tex = VfxTex::SmokeWisp;
            sm.additive = false;
            sm.drag = 0.9f;
            sm.life = 0.6f + rand01() * 0.3f;
            spawn(sm);
        }
        if (rand01() < 2.0f * dt) {
            ParticleDesc e;
            e.pos = pos + glm::vec3((rand01() - 0.5f) * r, (rand01() - 0.5f) * r, 0.15f);
            e.vel = glm::vec3((rand01() - 0.5f) * 0.4f, (rand01() - 0.5f) * 0.4f, 0.6f + rand01() * 0.5f);
            e.size0 = glm::vec2(0.1f, 0.1f);
            e.size1 = glm::vec2(0.03f, 0.03f);
            e.color0 = glm::vec4(1.5f, 0.55f, 0.15f, 0.8f);
            e.color1 = glm::vec4(0.6f, 0.15f, 0.03f, 0.0f);
            e.tex = VfxTex::Sparkle;
            e.life = 0.6f + rand01() * 0.3f;
            spawn(e);
        }
    } else if (state == 3) {
        // 焦痕：偶发一缕淡烟提示仍在冷却淡出。
        if (rand01() < 0.8f * dt) {
            ParticleDesc sm;
            sm.pos = pos + glm::vec3((rand01() - 0.5f) * r, (rand01() - 0.5f) * r, 0.1f);
            sm.vel = glm::vec3(0.0f, 0.0f, 0.45f);
            sm.size0 = glm::vec2(0.3f, 0.3f);
            sm.size1 = glm::vec2(0.8f, 0.8f);
            sm.rot = rand01() * kTwoPi;
            sm.color0 = glm::vec4(0.14f, 0.12f, 0.11f, 0.18f);
            sm.color1 = glm::vec4(0.18f, 0.16f, 0.15f, 0.0f);
            sm.tex = VfxTex::SmokeWisp;
            sm.additive = false;
            sm.drag = 0.8f;
            sm.life = 0.8f + rand01() * 0.4f;
            spawn(sm);
        }
    }
}

void VfxSystem::scorchMark(const glm::vec3& pos, const glm::vec4& color, float radius, float life)
{
    if (!enabled_ || life <= 0.0f) return;
    if (scorches_.size() >= kMaxScorch) scorches_.erase(scorches_.begin());
    ScorchFx sc;
    sc.pos = pos;
    sc.color = color;
    sc.radius = std::max(0.1f, radius);
    sc.rot = rand01() * kTwoPi;
    sc.life = life;
    sc.maxLife = life;
    scorches_.push_back(sc);
}

void VfxSystem::enemyDeath(Element element, const glm::vec3& pos, bool physical)
{
    if (!enabled_) return;
    const glm::vec4 col = physical ? glm::vec4(1.55f, 1.38f, 0.85f, 0.95f) : elementColor(element, 0.95f);
    const glm::vec3 center = pos + glm::vec3(0.0f, 0.0f, 0.85f);
    // 元素色粒子爆散
    const VfxTex mainTex = physical ? VfxTex::Star
                                    : (element == Element::Fire ? VfxTex::Flame
                                       : (element == Element::Water ? VfxTex::Sparkle : VfxTex::Twirl));
    burst(center, col, 18, 4.4f, 0.34f, mainTex, 0.55f, 2.2f, 0.7f, 1.6f);
    burst(center, withAlpha(col, 0.85f), 8, 2.8f, 0.24f, VfxTex::Sparkle, 0.45f, 1.2f, 0.5f, 1.8f);
    // 外扩环
    ring(pos, 0.35f, 2.4f, 0.42f, withAlpha(col, 0.75f));
    // 内收环（大 → 小）
    {
        ParticleDesc d;
        d.pos = glm::vec3(pos.x, pos.y, pos.z + 0.07f);
        d.size0 = glm::vec2(4.4f, 4.4f);
        d.size1 = glm::vec2(0.4f, 0.4f);
        d.color0 = withAlpha(col, 0.68f);
        d.color1 = withAlpha(col, 0.0f);
        d.tex = VfxTex::RingSoft;
        d.flat = true;
        d.additive = true;
        d.life = 0.34f;
        spawn(d);
    }
    // 元素专属补充
    if (!physical) {
        if (element == Element::Fire) {
            burst(center, glm::vec4(1.8f, 0.62f, 0.14f, 0.9f), 8, 2.6f, 0.3f, VfxTex::FireBurst, 0.45f,
                  -0.7f, 0.5f, 1.8f);
        } else if (element == Element::Water) {
            burst(center, glm::vec4(0.25f, 0.62f, 1.4f, 0.9f), 8, 2.8f, 0.22f, VfxTex::Sparkle, 0.42f, 6.0f,
                  0.4f, 1.6f);
        } else {
            burst(center, glm::vec4(0.16f, 1.05f, 0.88f, 0.9f), 8, 3.4f, 0.26f, VfxTex::StarFour, 0.42f, 0.8f,
                  0.3f, 2.2f);
        }
    }
    // 约 20s 渐淡焦痕
    scorchMark(pos, glm::vec4(0.055f, 0.048f, 0.042f, 0.58f), 1.15f, 20.0f);
    addFlash(0.045f, glm::vec3(std::clamp(col.r * 0.55f, 0.0f, 1.0f),
                               std::clamp(col.g * 0.55f, 0.0f, 1.0f),
                               std::clamp(col.b * 0.55f, 0.0f, 1.0f)),
             0.16f);
}

void VfxSystem::statusAmbient(int kind, const glm::vec3& pos, float dt)
{
    if (!enabled_ || !(dt > 0.0f)) return;
    if (kind == 0) {
        // 燃烧：小火苗上浮（~9/s）+ 红色脉冲光（~2.5/s）
        if (rand01() < 9.0f * dt) {
            ParticleDesc d;
            d.pos = pos + glm::vec3((rand01() - 0.5f) * 0.35f, (rand01() - 0.5f) * 0.35f, 0.05f);
            d.vel = glm::vec3((rand01() - 0.5f) * 0.4f, (rand01() - 0.5f) * 0.4f, 1.4f + rand01() * 0.8f);
            d.size0 = glm::vec2(0.32f, 0.42f);
            d.size1 = glm::vec2(0.1f, 0.14f);
            d.rot = rand01() * kTwoPi;
            d.rotVel = (rand01() - 0.5f) * 3.0f;
            d.color0 = glm::vec4(1.75f, 0.58f, 0.12f, 0.85f);
            d.color1 = glm::vec4(0.9f, 0.16f, 0.03f, 0.0f);
            d.tex = VfxTex::Flame;
            d.additive = true;
            d.gravity = -0.7f;
            d.life = 0.34f + rand01() * 0.2f;
            spawn(d);
        }
        if (rand01() < 2.5f * dt) {
            ParticleDesc p;
            p.pos = pos + glm::vec3(0.0f, 0.0f, 0.1f);
            p.size0 = glm::vec2(0.75f, 0.75f);
            p.size1 = glm::vec2(1.5f, 1.5f);
            p.rot = rand01() * kTwoPi;
            p.color0 = glm::vec4(1.4f, 0.22f, 0.08f, 0.42f);
            p.color1 = glm::vec4(0.8f, 0.08f, 0.02f, 0.0f);
            p.tex = VfxTex::Glow;
            p.additive = true;
            p.life = 0.45f;
            spawn(p);
        }
    } else if (kind == 1) {
        // 水湿：蓝色水滴下落（~6/s）+ 高光星点（~1.8/s）
        if (rand01() < 6.0f * dt) {
            ParticleDesc d;
            d.pos = pos + glm::vec3((rand01() - 0.5f) * 0.6f, (rand01() - 0.5f) * 0.6f, 0.25f + rand01() * 0.6f);
            d.vel = glm::vec3((rand01() - 0.5f) * 0.4f, (rand01() - 0.5f) * 0.4f, -1.2f - rand01() * 0.8f);
            d.size0 = glm::vec2(0.14f, 0.22f);
            d.size1 = glm::vec2(0.05f, 0.08f);
            d.color0 = glm::vec4(0.3f, 0.68f, 1.5f, 0.78f);
            d.color1 = glm::vec4(0.2f, 0.5f, 1.2f, 0.0f);
            d.tex = VfxTex::Sparkle;
            d.additive = true;
            d.gravity = 5.0f;
            d.life = 0.32f + rand01() * 0.15f;
            spawn(d);
        }
        if (rand01() < 1.8f * dt) {
            ParticleDesc p;
            p.pos = pos + glm::vec3((rand01() - 0.5f) * 0.7f, (rand01() - 0.5f) * 0.7f, 0.2f);
            p.size0 = glm::vec2(0.25f, 0.25f);
            p.size1 = glm::vec2(0.65f, 0.65f);
            p.rot = rand01() * kTwoPi;
            p.color0 = glm::vec4(0.45f, 0.82f, 1.7f, 0.7f);
            p.color1 = glm::vec4(0.25f, 0.55f, 1.2f, 0.0f);
            p.tex = VfxTex::StarSparkle;
            p.additive = true;
            p.life = 0.30f;
            spawn(p);
        }
    }
}

void VfxSystem::shieldFragments(const glm::vec3& pos, const glm::vec4& color)
{
    if (!enabled_) return;
    // 元素色碎片（棱角星形/斜线）向外飞散 + 内收环
    burst(pos, color, 14, 4.2f, 0.30f, VfxTex::Star, 0.52f, 3.0f, 0.5f, 1.5f);
    burst(pos, glm::vec4(color.r * 1.2f, color.g * 1.2f, color.b * 1.2f, color.a), 8, 3.0f, 0.22f,
          VfxTex::Slash, 0.38f, 1.2f, 0.4f, 1.8f);
    ParticleDesc d;
    d.pos = glm::vec3(pos.x, pos.y, pos.z + 0.06f);
    d.size0 = glm::vec2(3.6f, 3.6f);
    d.size1 = glm::vec2(0.35f, 0.35f);
    d.color0 = glm::vec4(color.r, color.g, color.b, color.a * 0.8f);
    d.color1 = glm::vec4(color.r, color.g, color.b, 0.0f);
    d.tex = VfxTex::RingSoft;
    d.flat = true;
    d.additive = true;
    d.life = 0.32f;
    spawn(d);
}

void VfxSystem::enemyStatusBurst(Element element, const glm::vec3& pos)
{
    if (!enabled_) return;
    const glm::vec4 col = elementColor(element);
    ring(glm::vec3(pos.x, pos.y, pos.z), 0.35f, 1.5f, 0.32f, withAlpha(col, 0.65f));
    burst(pos + glm::vec3(0.0f, 0.0f, 0.90f), withAlpha(col, 0.8f), 6, 2.8f, 0.24f,
          element == Element::Fire ? VfxTex::Flame : VfxTex::Sparkle, 0.4f,
          element == Element::Water ? 3.5f : -0.4f, 0.35f, 2.2f);
}

void VfxSystem::playerHurt(const glm::vec3& pos, float yaw)
{
    if (!enabled_) return;
    const glm::vec3 center = pos + glm::vec3(0.0f, 0.0f, 1.0f);
    const glm::vec4 red(1.8f, 0.28f, 0.22f, 0.9f);
    burst(center, red, 10, 3.6f, 0.28f, VfxTex::Sparkle, 0.38f, 3.5f, 0.3f, 2.0f);
    ParticleDesc d;
    d.pos = center;
    d.size0 = glm::vec2(0.6f, 0.6f);
    d.size1 = glm::vec2(1.5f, 1.5f);
    d.rot = rand01() * kTwoPi;
    d.color0 = glm::vec4(1.6f, 0.2f, 0.16f, 0.8f);
    d.color1 = glm::vec4(1.0f, 0.1f, 0.08f, 0.0f);
    d.tex = VfxTex::Flash;
    d.life = 0.2f;
    spawn(d);
    addShake(0.16f, 0.32f);
    addFlash(0.10f, glm::vec3(1.0f, 0.15f, 0.1f), 0.22f);
    (void)yaw;
}

void VfxSystem::rollDust(const glm::vec3& pos, const glm::vec3& dir)
{
    if (!enabled_) return;
    const glm::vec3 back = -glm::normalize(glm::vec3(dir.x, dir.y, 0.0f) + glm::vec3(1.0e-4f, 0.0f, 0.0f));
    for (int i = 0; i < 2; ++i) {
        ParticleDesc d;
        d.pos = pos + back * 0.2f + glm::vec3((rand01() - 0.5f) * 0.3f, (rand01() - 0.5f) * 0.3f, 0.12f);
        d.vel = back * 0.8f + glm::vec3((rand01() - 0.5f) * 0.6f, (rand01() - 0.5f) * 0.6f, 0.5f);
        d.size0 = glm::vec2(0.35f, 0.35f);
        d.size1 = glm::vec2(0.8f, 0.8f);
        d.rot = rand01() * kTwoPi;
        d.color0 = glm::vec4(0.55f, 0.52f, 0.48f, 0.28f);
        d.color1 = glm::vec4(0.6f, 0.58f, 0.55f, 0.0f);
        d.tex = VfxTex::Smoke;
        d.additive = false;
        d.drag = 2.0f;
        d.life = 0.38f;
        spawn(d);
    }
}

void VfxSystem::landDust(const glm::vec3& pos, float fallSpeed)
{
    if (!enabled_) return;
    const float scale = std::clamp(fallSpeed / 8.0f, 0.5f, 1.5f);
    for (int i = 0; i < 4; ++i) {
        const float a = rand01() * kTwoPi;
        ParticleDesc d;
        d.pos = glm::vec3(pos.x + std::cos(a) * 0.25f, pos.y + std::sin(a) * 0.25f, pos.z + 0.1f);
        d.vel = glm::vec3(std::cos(a) * 1.4f, std::sin(a) * 1.4f, 0.5f) * scale;
        d.size0 = glm::vec2(0.3f, 0.3f) * scale;
        d.size1 = glm::vec2(0.75f, 0.75f) * scale;
        d.rot = rand01() * kTwoPi;
        d.color0 = glm::vec4(0.58f, 0.55f, 0.5f, 0.3f);
        d.color1 = glm::vec4(0.62f, 0.6f, 0.56f, 0.0f);
        d.tex = VfxTex::Smoke;
        d.additive = false;
        d.drag = 2.4f;
        d.life = 0.4f;
        spawn(d);
    }
}

void VfxSystem::orbPickup(const glm::vec3& pos)
{
    if (!enabled_) return;
    const glm::vec4 gold(2.0f, 1.55f, 0.55f, 0.95f);
    ParticleDesc f;
    f.pos = pos;
    f.size0 = glm::vec2(0.6f, 0.6f);
    f.size1 = glm::vec2(2.4f, 2.4f);
    f.rot = rand01() * kTwoPi;
    f.color0 = gold;
    f.color1 = glm::vec4(1.5f, 1.0f, 0.3f, 0.0f);
    f.tex = VfxTex::Flash;
    f.life = 0.36f;
    spawn(f);
    ring(pos, 0.4f, 2.6f, 0.5f, withAlpha(gold, 0.8f));
    burst(pos, gold, 18, 4.5f, 0.3f, VfxTex::Star, 0.7f, 1.2f, 0.6f, 1.4f);
    addShake(0.030f, 0.2f);
    addFlash(0.10f, glm::vec3(1.0f, 0.85f, 0.5f), 0.24f);
}

void VfxSystem::steamBurst(const glm::vec3& pos, float scale)
{
    if (!enabled_) return;
    const float s = std::clamp(scale, 0.5f, 2.0f);
    for (int i = 0; i < 6; ++i) {
        ParticleDesc d;
        d.pos = pos + randDir() * 0.3f * s;
        d.vel = glm::vec3((rand01() - 0.5f) * 1.4f, (rand01() - 0.5f) * 1.4f, 1.4f + rand01() * 1.2f) * s;
        d.size0 = glm::vec2(0.4f, 0.4f) * s;
        d.size1 = glm::vec2(1.2f, 1.2f) * s;
        d.rot = rand01() * kTwoPi;
        d.rotVel = (rand01() - 0.5f) * 1.5f;
        d.color0 = glm::vec4(0.78f, 0.82f, 0.86f, 0.5f);
        d.color1 = glm::vec4(0.85f, 0.88f, 0.92f, 0.0f);
        d.tex = VfxTex::SmokeWisp;
        d.additive = false;
        d.drag = 1.6f;
        d.life = 0.65f + 0.3f * rand01();
        spawn(d);
    }
    ring(pos, 0.3f, 1.5f * s, 0.36f, glm::vec4(0.7f, 0.85f, 1.0f, 0.5f));
}

void VfxSystem::splashBurst(const glm::vec3& pos, float scale)
{
    if (!enabled_) return;
    const float s = std::clamp(scale, 0.5f, 2.0f);
    const glm::vec4 col = elementColor(Element::Water, 0.9f);
    ring(pos, 0.25f, 1.3f * s, 0.32f, withAlpha(col, 0.6f));
    for (int i = 0; i < 8; ++i) {
        const glm::vec3 rd = randDir();
        ParticleDesc d;
        d.pos = pos;
        d.vel = glm::vec3(rd.x, rd.y, std::abs(rd.z) + 0.4f) * 3.0f * s;
        d.size0 = glm::vec2(0.22f, 0.22f);
        d.size1 = glm::vec2(0.05f, 0.05f);
        d.color0 = col;
        d.color1 = glm::vec4(0.25f, 0.55f, 1.2f, 0.0f);
        d.tex = VfxTex::Sparkle;
        d.gravity = 9.0f;
        d.life = 0.45f;
        spawn(d);
    }
}

} // namespace game

#include "game/village_props.h"

#include <algorithm>
#include <cmath>

#include "game/prop_anim.h"

namespace game {

namespace {

constexpr float kPi = 3.14159265358979323846f;
constexpr float kTwoPi = 6.28318530717958647692f;

float smooth01(float t)
{
    t = std::clamp(t, 0.0f, 1.0f);
    return t * t * (3.0f - 2.0f * t);
}

float normalizeAngleDiff(float from, float to)
{
    float d = std::fmod(to - from + kPi, 2.0f * kPi);
    if (d < 0.0f) d += 2.0f * kPi;
    return d - kPi;
}

} // namespace

// ---------------------------------------------------------------------------
// ChestCollection
// ---------------------------------------------------------------------------

ChestRuntime* ChestCollection::find(const std::string& id)
{
    for (ChestRuntime& c : chests_) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

const ChestRuntime* ChestCollection::find(const std::string& id) const
{
    for (const ChestRuntime& c : chests_) {
        if (c.id == id) return &c;
    }
    return nullptr;
}

void ChestCollection::addChest(const std::string& id, float openAngleDeg)
{
    if (find(id)) return;
    ChestRuntime c;
    c.id = id;
    c.openAngleDeg = openAngleDeg;
    chests_.push_back(c);
}

bool ChestCollection::open(const std::string& id)
{
    ChestRuntime* c = find(id);
    if (!c || c->opened) return false;
    c->opened = true;
    return true;
}

bool ChestCollection::isOpened(const std::string& id) const
{
    const ChestRuntime* c = find(id);
    return c && c->opened;
}

void ChestCollection::restoreOpened(const std::string& id)
{
    ChestRuntime* c = find(id);
    if (!c) return;
    c->opened = true;
    c->openProgress = 1.0f;
}

void ChestCollection::tick(float dt)
{
    if (!(dt > 0.0f)) return;
    for (ChestRuntime& c : chests_) {
        if (c.opened && c.openProgress < 1.0f)
            c.openProgress = std::min(1.0f, c.openProgress + dt / kOpenAnimSeconds);
    }
}

float ChestCollection::lidAngleDeg(const std::string& id) const
{
    const ChestRuntime* c = find(id);
    if (!c) return 0.0f;
    return c->openAngleDeg * smooth01(c->openProgress);
}

// ---------------------------------------------------------------------------
// HeartShardWallet
// ---------------------------------------------------------------------------

bool HeartShardWallet::addShard()
{
    ++shards;
    if (shards >= 4) {
        shards -= 4;
        ++bonusHearts;
        return true;
    }
    return false;
}

// ---------------------------------------------------------------------------
// PracticeYard
// ---------------------------------------------------------------------------

PracticeEvents PracticeYard::react(const std::string& targetId, const std::string& action,
                                   bool charged, float dtChannel)
{
    PracticeEvents ev;
    if (targetId == fireTargetId && (action == "burn" || action == "ignite" || action == "burn_crate")) {
        // 正在燃烧或尚未复原的焦木不重复点燃；复原后可再次练习
        if (fireRespawnTimer_ <= 0.0f) {
            fireBurnTimer_ = 3.0f;
            fireRespawnTimer_ = 6.0f;
            fireCharred_ = std::max(fireCharred_, 0.25f);
            learnedFire_ = true;
            ev.fireStarted = true;
        }
        return ev;
    }
    if (targetId == windTargetId && (action == "turn" || action == "push" || action == "sway")) {
        const float inc = charged ? std::max(0.08f, dtChannel * 1.2f) : 0.34f;
        windProgress_ = std::min(1.0f, windProgress_ + inc);
        windSpinSpeed_ = std::max(windSpinSpeed_, charged ? 11.0f : 7.5f);
        if (!windDone_ && windProgress_ >= 1.0f - 1.0e-4f) {
            windProgress_ = 1.0f;
            windDone_ = true;
            learnedWind_ = true;
            ev.windDoneJustNow = true;
        }
        return ev;
    }
    if (targetId == waterTargetId && (action == "adjust_water_level" || action == "water_fill")) {
        const float inc = charged ? std::max(0.06f, dtChannel * 0.8f) : 0.34f;
        waterLevel_ = std::min(1.0f, waterLevel_ + inc);
        if (!waterDone_ && waterLevel_ >= 1.0f - 1.0e-4f) {
            waterLevel_ = 1.0f;
            waterDone_ = true;
            learnedWater_ = true;
            ev.waterDoneJustNow = true;
        }
        return ev;
    }
    return ev;
}

void PracticeYard::tick(float dt)
{
    if (!(dt > 0.0f)) return;
    if (fireBurnTimer_ > 0.0f) {
        fireBurnTimer_ = std::max(0.0f, fireBurnTimer_ - dt);
        fireCharred_ = std::min(1.0f, fireCharred_ + dt * 2.0f);
    }
    if (fireRespawnTimer_ > 0.0f) {
        fireRespawnTimer_ -= dt;
        if (fireRespawnTimer_ <= 0.0f) {
            fireRespawnTimer_ = 0.0f;
            fireBurnTimer_ = 0.0f;
            fireCharred_ = 0.0f;
        }
    }
    const float targetSpin = windDone_ ? 5.0f : 0.0f;
    if (windSpinSpeed_ > targetSpin)
        windSpinSpeed_ = std::max(targetSpin, windSpinSpeed_ - dt * 6.0f);
    else if (windSpinSpeed_ < targetSpin)
        windSpinSpeed_ = std::min(targetSpin, windSpinSpeed_ + dt * 4.0f);
    windSpinAngle_ += windSpinSpeed_ * dt;
    if (std::fabs(windSpinAngle_) > kTwoPi * 128.0f) windSpinAngle_ = std::fmod(windSpinAngle_, kTwoPi);
    if (waterDisplayLevel_ < waterLevel_)
        waterDisplayLevel_ = std::min(waterLevel_, waterDisplayLevel_ + dt * 2.5f);
    else if (waterDisplayLevel_ > waterLevel_)
        waterDisplayLevel_ = std::max(waterLevel_, waterDisplayLevel_ - dt * 2.5f);
}

// ---------------------------------------------------------------------------
// VillageNpcActor
// ---------------------------------------------------------------------------

void VillageNpcActor::configureHome(const glm::vec3& home, float initialYaw)
{
    homeFoot = home;
    currentFoot = home;
    goalFoot = home;
    baseYaw = initialYaw;
    yaw = initialYaw;
}

void VillageNpcActor::requestMoveTo(const glm::vec3& target, float speed)
{
    goalFoot = target;
    if (speed > 0.0f) walkSpeed = speed;
    relocateRequested = true;
}

void VillageNpcActor::snapToGoal()
{
    currentFoot = goalFoot;
    moving_ = false;
}

bool VillageNpcActor::isAtGoal(float eps) const
{
    return glm::length(glm::vec2(goalFoot.x - currentFoot.x, goalFoot.y - currentFoot.y)) <= eps;
}

void VillageNpcActor::tick(float dt, const glm::vec3& playerFoot, float facePlayerDist)
{
    if (!(dt > 0.0f)) return;
    animPhase_ += dt;
    if (talkTimer_ > 0.0f) {
        talkTimer_ = std::max(0.0f, talkTimer_ - dt);
        talkElapsed_ += dt;
    }

    glm::vec2 toGoal(goalFoot.x - currentFoot.x, goalFoot.y - currentFoot.y);
    const float distGoal = glm::length(toGoal);
    moving_ = false;
    if (relocateRequested && distGoal > 0.05f) {
        const float step = std::min(distGoal, walkSpeed * dt);
        const glm::vec2 dir = toGoal / distGoal;
        currentFoot.x += dir.x * step;
        currentFoot.y += dir.y * step;
        // 保留起始脚底与地形接地由调用方通过高度采样做（这里在 goal.z 与当前 z 间按水平进度线性过渡）
        const float totalXY = glm::length(glm::vec2(goalFoot.x - homeFoot.x, goalFoot.y - homeFoot.y));
        if (totalXY > 0.1f) {
            const float frac = std::clamp(1.0f - (distGoal - step) / totalXY, 0.0f, 1.0f);
            currentFoot.z = homeFoot.z + (goalFoot.z - homeFoot.z) * frac;
        }
        const float desiredYaw = std::atan2(dir.x, -dir.y);
        const float dy = normalizeAngleDiff(yaw, desiredYaw);
        yaw += dy * std::min(1.0f, dt * 10.0f);
        moving_ = true;
    } else if (relocateRequested && distGoal <= 0.05f) {
        currentFoot.x = goalFoot.x;
        currentFoot.y = goalFoot.y;
        currentFoot.z = goalFoot.z;
        moving_ = false;
    }

    const glm::vec2 toPlayer(playerFoot.x - currentFoot.x, playerFoot.y - currentFoot.y);
    const float distP = glm::length(toPlayer);
    if (!moving_ && distP <= facePlayerDist && distP > 0.3f) {
        const float desiredYaw = std::atan2(toPlayer.x, -toPlayer.y);
        yaw += normalizeAngleDiff(yaw, desiredYaw) * std::min(1.0f, dt * 6.0f);
    }
}

std::string VillageNpcActor::desiredClip() const
{
    if (talkTimer_ > 0.0f)
        return talkElapsed_ < kWaveSeconds ? std::string("wave") : std::string("talk_loop");
    if (moving_) return "walk_loop";
    return idleClip.empty() ? std::string("idle_loop") : idleClip;
}

std::vector<NpcPartDelta> VillageNpcActor::computeDeltas(const NpcPosePivots& piv, float timeSec) const
{
    std::vector<NpcPartDelta> out;
    const float rootYaw = yaw - baseYaw;
    const float bob = moving_ ? std::fabs(std::sin(animPhase_ * 11.0f)) * 0.05f
                              : std::sin(timeSec * 2.4f + baseYaw) * 0.012f;
    const glm::mat4 root = glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, bob)) *
                           actorRootDelta(homeFoot, currentFoot, rootYaw);
    out.push_back(NpcPartDelta{"Body", root});

    const glm::vec3 rightAxis = glm::length(rightDir()) > 1.0e-5f ? glm::normalize(rightDir())
                                                                 : glm::vec3(-1.0f, 0.0f, 0.0f);
    const glm::vec3 fwdAxis = forwardDir();

    // 头与帽：绕当前颈部枢轴轻微点头
    const glm::vec3 neckWorld = glm::vec3(root * glm::vec4(piv.neckPivotWorld, 1.0f));
    const float nod = talkTimer_ > 0.0f ? std::sin(timeSec * 9.0f) * 0.10f : std::sin(timeSec * 1.7f) * 0.025f;
    const glm::mat4 headDelta = pivotRotateAround(neckWorld, rightAxis, nod) * root;
    out.push_back(NpcPartDelta{"Head", headDelta});
    if (piv.hasHat) out.push_back(NpcPartDelta{"Hat", headDelta});

    if (piv.hasLimbs) {
        // 下垂手臂绕 rightAxis 正角向角色前下方摆动（右手定则 rightDir × (-Z) = 前向）。
        const float walkSwing = moving_ ? std::sin(animPhase_ * 11.0f) * 0.5f
                                        : std::sin(timeSec * 2.4f) * 0.03f;
        float armLAng = walkSwing;
        float armRAng = -walkSwing;
        const glm::vec3 shoulderLWorld = glm::vec3(root * glm::vec4(piv.shoulderLWorld, 1.0f));
        const glm::vec3 shoulderRWorld = glm::vec3(root * glm::vec4(piv.shoulderRWorld, 1.0f));
        glm::mat4 armLDelta = pivotRotateAround(shoulderLWorld, rightAxis, armLAng) * root;
        glm::mat4 armRDelta = pivotRotateAround(shoulderRWorld, rightAxis, armRAng) * root;
        if (talkTimer_ > 0.0f && !moving_) {
            // 说话时右手绕前向轴向外上方抬起并挥动（用负角测试验证手臂末端 Z 升高、向右侧外移）。
            const float waveAng = -(1.15f + std::sin(timeSec * 10.0f) * 0.22f);
            armRDelta = pivotRotateAround(shoulderRWorld, fwdAxis, waveAng) * root;
            (void)armLAng;
        }
        out.push_back(NpcPartDelta{"ArmL", armLDelta});
        out.push_back(NpcPartDelta{"ArmR", armRDelta});
    }
    return out;
}

} // namespace game

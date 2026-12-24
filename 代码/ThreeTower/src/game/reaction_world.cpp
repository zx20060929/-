#include "game/reaction_world.h"

#include <algorithm>

namespace game {

void ReactionWorld::clear()
{
    for (auto& kv : entries_) {
        const ReactionRulesTarget keepRules = kv.second.rules;
        kv.second = Entry{};
        kv.second.rules = keepRules;
    }
}

ReactionWorld::Entry& ReactionWorld::ensure(const std::string& id)
{
    return entries_[id];
}

ReactionWorld::Entry* ReactionWorld::find(const std::string& id)
{
    auto it = entries_.find(id);
    return it == entries_.end() ? nullptr : &it->second;
}

bool ReactionWorld::consumeToast(Entry& e)
{
    if (e.toastCooldown > 0.0f) return false;
    e.toastCooldown = cfg_.toastCooldownSeconds;
    return true;
}

void ReactionWorld::setTargetRules(const std::string& targetId, const ReactionRulesTarget& rules)
{
    ensure(targetId).rules = rules;
}

ReactionRulesTarget ReactionWorld::targetRules(const std::string& targetId) const
{
    auto it = entries_.find(targetId);
    return it == entries_.end() ? ReactionRulesTarget{} : it->second.rules;
}

const ReactionTargetState* ReactionWorld::findState(const std::string& targetId) const
{
    auto it = entries_.find(targetId);
    return it == entries_.end() ? nullptr : &it->second.state;
}

ReactionTargetState& ReactionWorld::mutableState(const std::string& targetId)
{
    return ensure(targetId).state;
}

void ReactionWorld::setTargetLit(const std::string& targetId, bool lit)
{
    ensure(targetId).state.lit = lit;
}

ReactionDecision ReactionWorld::onReaction(const ReactionEvent& ev, const glm::vec2& windDirNow)
{
    ReactionDecision d;
    Entry& e = ensure(ev.targetId);
    const bool isBrazier = (ev.reactionId == "brazier_lamp");
    const bool isCrate = (ev.reactionId == "light_crate");
    const bool isBarrier = isCrate || (ev.reactionId == "flammable_barrier") ||
                           (ev.reactionId == "hay_windfire") || (ev.reactionId == "grass");
    const float tickInterval = std::max(0.01f, cfg_.channelTickInterval);

    // 1. 火盆类：吹旺 / 熄灭 / 点亮（水熄灭后可立即用火重新点亮，不被湿阻燃卡住火盆机关）。
    if (isBrazier) {
        if (ev.action == "fan_flame") {
            e.state.fanBoost = std::min(0.8f, e.state.fanBoost + 0.2f);
            e.state.fanLeanRad = std::min(0.38f, e.state.fanLeanRad + 0.10f);
            e.state.fanDir = (glm::length(windDirNow) > 1.0e-4f) ? glm::normalize(windDirNow)
                                                                  : glm::vec2(0.94f, 0.34f);
            d.fanFlameVisual = true;
            return d;
        }
        if (ev.action == "extinguish") {
            e.state.lit = false;
            e.state.fanBoost = 0.0f;
            e.state.fanLeanRad = 0.0f;
            e.state.wetRemaining = 0.0f; // 允许紧接着用火球重新点亮火盆
            d.extinguishRollbackSequence = true;
            return d;
        }
        if (ev.action == "light") {
            e.state.lit = true;
            e.state.fanBoost = 0.0f;
            e.state.fanLeanRad = 0.0f;
            e.state.wetRemaining = 0.0f;
            d.brazierJustLit = true;
            return d;
        }
        return d;
    }

    // 2. 可燃障碍/木箱已烧毁期间：一切反应无效（不会重复扣血/推动/重复弹提示）。
    if (isCrate && e.state.crateBurned) {
        d.suppress = true;
        return d;
    }

    // 3. 水浇湿：湿阻燃持续 wetPropSeconds，厚藤已累积的烧穿进度清零。
    if (ev.action == "wet") {
        e.state.wetRemaining = cfg_.wetPropSeconds;
        e.state.thickAccum = 0.0f;
        d.showWetSteam = true;
        return d;
    }

    // 4. 火属性燃烧类动作：湿阻燃、厚藤强化火门控、木箱烧毁重生。
    const bool fireBurnAction = (ev.action == "burn" || ev.action == "ignite_spread" ||
                                 ev.action == "ignite_downwind" || ev.action == "ignite");
    if ((isBarrier || e.rules.thick) && fireBurnAction) {
        if (e.state.wetRemaining > 0.0f) {
            d.suppress = true;
            d.showWetSteam = true; // 火上浇油不成，冒水汽
            d.showWetBlockedToast = consumeToast(e);
            return d;
        }
        if (e.rules.thick) {
            if (ev.tier == CastTier::Basic) {
                d.suppress = true;
                d.showThickBasicHint = consumeToast(e);
                return d;
            }
            // 强化火持续喷射烧穿
            if (e.state.thickBurnedLatch) {
                d.suppress = true;
                d.thickProgress01 = 1.0f;
                return d;
            }
            e.state.thickAccum += tickInterval;
            d.thickProgress01 = std::clamp(e.state.thickAccum / std::max(0.05f, cfg_.thickBurnSeconds),
                                           0.0f, 1.0f);
            if (e.state.thickAccum + 1.0e-5f >= cfg_.thickBurnSeconds) {
                e.state.thickBurnedLatch = true;
                d.thickProgress01 = 1.0f;
                d.suppress = false; // 烧穿一刻：放行唯一一次 burn 事件给谜题/染色
            } else {
                d.suppress = true;  // 尚未烧穿：不放行谜题进度或立即隐藏部件
                d.thickProgressTick = true;
            }
            return d;
        }
        if (isCrate) {
            e.state.crateBurned = true;
            e.state.crateRespawnRemaining =
                e.rules.respawnOnBurn ? cfg_.crateRespawnSeconds : 0.0f;
            d.crateJustBurned = true;
            d.suppress = true; // 由会话执行烧毁显隐与重生，不进入谜题/通用燃烧染色分支
            return d;
        }
    }

    return d;
}

std::vector<std::string> ReactionWorld::tick(float dt)
{
    std::vector<std::string> respawned;
    if (!(dt > 0.0f)) return respawned;
    for (auto& kv : entries_) {
        Entry& e = kv.second;
        if (e.toastCooldown > 0.0f) e.toastCooldown = std::max(0.0f, e.toastCooldown - dt);
        if (e.state.wetRemaining > 0.0f) e.state.wetRemaining = std::max(0.0f, e.state.wetRemaining - dt);
        if (!e.state.thickBurnedLatch && e.state.thickAccum > 0.0f)
            e.state.thickAccum = std::max(0.0f, e.state.thickAccum - dt * 0.4f); // 中断后缓慢冷却
        if (e.state.fanBoost > 0.0f) e.state.fanBoost = std::max(0.0f, e.state.fanBoost - dt * 0.2f);
        if (e.state.fanLeanRad > 0.0f) e.state.fanLeanRad = std::max(0.0f, e.state.fanLeanRad - dt * 0.12f);
        if (e.state.crateBurned && e.state.crateRespawnRemaining > 0.0f) {
            e.state.crateRespawnRemaining -= dt;
            if (e.state.crateRespawnRemaining <= 1.0e-5f) {
                e.state.crateRespawnRemaining = 0.0f;
                e.state.crateBurned = false;
                respawned.push_back(kv.first);
            }
        }
    }
    return respawned;
}

} // namespace game

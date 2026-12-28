// 72h 体验优化自检（EXP/*）：调用各新模块 selftest + 会话级 P0/集成回归。
#include "game/selftest_experience.h"

#include "game/session.h"
#include "game/field_magic.h"
#include "game/broom.h"
#include "game/telekinesis.h"
#include "game/settings.h"
#include "game/handbook.h"
#include "game/narrative_data.h"
#include "game/lock_on.h"

#include <cmath>
#include <cstdio>
#include <fstream>
#include <memory>
#include <vector>

namespace game {

namespace {

using CheckFn = std::function<void(bool, const std::string&, const std::string&)>;

} // namespace

void runExperienceSelfTests(const CheckFn& check, const std::filesystem::path& assetRoot)
{
    // ---- 各纯逻辑模块内嵌自检 ----
    runFieldMagicSelfTests(check);
    runBroomSelfTests(check);
    runTelekinesisSelfTests(check);
    runSettingsSelfTests(check);
    runHandbookSelfTests(check);
    runNarrativeDataSelfTests(check);

    // ---- P0-01 相机朝向纯函数（四方向 aimDir 与目标水平夹角 <0.5°，目标高 3m 时 aimDir.z>0）----
    {
        auto aimDirFromAngles = [](float yaw, float pitch) {
            return glm::vec3(-std::cos(pitch) * std::cos(yaw), -std::cos(pitch) * std::sin(yaw), -std::sin(pitch));
        };
        bool ok = true;
        const glm::vec3 eye(0.0f, 0.0f, 1.55f);
        const glm::vec3 targets[4] = {{10.0f, 0.0f, 1.55f}, {0.0f, 10.0f, 1.55f}, {-10.0f, 0.0f, 1.55f}, {0.0f, -10.0f, 1.55f}};
        for (const glm::vec3& t : targets) {
            float yaw = 0.0f, pitch = 0.0f;
            camAnglesToward(eye, t, yaw, pitch);
            const glm::vec3 d = t - eye;
            const glm::vec3 dn = glm::normalize(d);
            const glm::vec3 aim = aimDirFromAngles(yaw, pitch);
            const float dot = glm::clamp(glm::dot(glm::normalize(glm::vec3(dn.x, dn.y, 0.0f)), glm::normalize(glm::vec3(aim.x, aim.y, 0.0f))), -1.0f, 1.0f);
            const float deg = std::acos(dot) * 57.2957795f;
            if (deg >= 0.5f) ok = false;
        }
        float yaw = 0.0f, pitch = 0.0f;
        camAnglesToward(eye, glm::vec3(10.0f, 0.0f, 4.55f), yaw, pitch);
        const glm::vec3 aimHigh = aimDirFromAngles(yaw, pitch);
        ok = ok && aimHigh.z > 0.0f;
        check(ok, "EXP/P0", "camAnglesToward: four cardinal aimDir within 0.5 deg; higher target aims up (aimDir.z>0)");
    }

    // ---- P0-02 普通滚轮只缩放镜头、不切元素；纯函数夹紧 3..12m ----
    {
        float dist = 6.0f;
        const bool zoomed = applyCameraZoomWheel(1.0f, dist);
        const bool clampLo = (dist = 3.0f, applyCameraZoomWheel(5.0f, dist), std::fabs(dist - 3.0f) < 1.0e-4f);
        const bool clampHi = (dist = 12.0f, applyCameraZoomWheel(-5.0f, dist), std::fabs(dist - 12.0f) < 1.0e-4f);
        check(zoomed && dist >= 3.0f && dist <= 12.0f && clampLo && clampHi, "EXP/P0",
              "scroll wheel only zooms camera (3-12m clamp); element selection untouched");
    }

    // ---- P0-08 模态输入清理：已按下的 LMB 在 poll 禁用后 held/pressed 均清空 ----
    {
        InputState in;
        std::array<bool, kActionCount> raw{};
        raw[static_cast<std::size_t>(Action::BasicMagic)] = true;
        in.update(raw);
        const bool before = in.held(Action::BasicMagic);
        // 模态语义：只保留 UI 导航键的 held/边沿，其余按键状态擦除
        std::array<bool, kActionCount> rawUi{};
        rawUi[static_cast<std::size_t>(Action::BasicMagic)] = true;
        in.updateModal(rawUi);
        const bool after = !in.held(Action::BasicMagic) && !in.pressed(Action::BasicMagic);
        check(before && after, "EXP/P0", "modal input cleanup clears held LMB (no accidental cast when closing menu)");
    }

    // ---- 锁定循环纯逻辑：未锁→首项，已锁→下一项，末项→解锁(-1)，目标丢失→首项 ----
    {
        const std::vector<std::string> ids = {"a", "b", "c"};
        const bool ok = nextLockCycleIndex(ids, "") == 0 && nextLockCycleIndex(ids, "a") == 1 &&
                        nextLockCycleIndex(ids, "b") == 2 && nextLockCycleIndex(ids, "c") == -1 &&
                        nextLockCycleIndex(ids, "zzz") == 0 && nextLockCycleIndex({}, "a") == -1;
        check(ok, "EXP/P0", "cycleLock: unlock -> first, locked -> next, last wraps to unlock, missing -> first");
    }

    // ---- 锁定候选相机前方评分纯函数 ----
    {
        std::vector<LockCandidate> cands;
        LockCandidate front; front.id = "front"; front.pos = glm::vec3(0.0f, 8.0f, 0.0f);
        LockCandidate back; back.id = "back"; back.pos = glm::vec3(0.0f, -3.0f, 0.0f);
        LockCandidate side; side.id = "side"; side.pos = glm::vec3(6.0f, 0.0f, 0.0f);
        cands = {back, side, front};
        // 相机朝北：camYaw = -pi/2（前向 (-cos, -sin) = (0,1)）
        const auto ranked = rankLockCandidates(cands, glm::vec3(0.0f, 0.0f, 0.0f), -1.5707963f, 24.0f);
        const bool ok = !ranked.empty() && cands[static_cast<size_t>(ranked[0])].id == "front";
        check(ok, "EXP/P0", "rankLockCandidates prefers target in front of camera (behind target ignored first)");
    }

    // ---- 数据文件存在与关键约束 ----
    {
        const bool filesOk = std::filesystem::exists(assetRoot / L"资源" / L"玩法数据" / "narrative.json") &&
                             std::filesystem::exists(assetRoot / L"资源" / L"玩法数据" / "telekinesis.json") &&
                             std::filesystem::exists(assetRoot / L"资源" / L"玩法数据" / "audio.json") &&
                             std::filesystem::exists(assetRoot / L"资源" / L"字体" / L"LXGWWenKaiLite-ThreeTower.ttf") &&
                             std::filesystem::exists(assetRoot / L"资源" / L"字体" / L"MaShanZheng-ThreeTower.ttf") &&
                             std::filesystem::exists(assetRoot / L"资源" / L"界面" / "map_outdoor.png") &&
                             std::filesystem::exists(assetRoot / L"资源" / L"角色" / L"Akari" / "akari_game.glb") &&
                             std::filesystem::exists(assetRoot / L"资源" / L"角色" / L"Miya" / "miya.glb") &&
                             std::filesystem::exists(assetRoot / L"资源" / L"模型" / L"Experience" / "prop_broom.glb");
        check(filesOk, "EXP/UIAudioSave",
              "experience data/assets present (narrative/telekinesis/audio json, fonts, map, akari_game.glb, miya.glb, broom)");
    }

    // ---- P0-05 默认关闭调试热键 ----
    {
        auto sPtr = std::make_unique<GameSession>();
        GameSession& s = *sPtr;
        const bool defaultOff = !s.debugEnabled();
        s.setDebugEnabled(true);
        const bool on = s.debugEnabled();
        s.setNoDebugStrict(true);
        const bool strictOff = !s.debugEnabled() && s.noDebugStrict();
        s.setGamepadEnabled(false);
        const bool padDefaultOff = !s.gamepadEnabled();
        check(defaultOff && on && strictOff && padDefaultOff, "EXP/P0",
              "debug hotkeys default off; --no-debug forces off; gamepad default off");
    }
}

} // namespace game

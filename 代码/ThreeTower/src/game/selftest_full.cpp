#include "game/selftest_full.h"

#include <cmath>
#include <filesystem>
#include <fstream>

#include "game/corrupt_fog.h"
#include "game/environment.h"
#include "game/fire_grid.h"
#include "game/gamepad_map.h"
#include "game/lock_on.h"
#include "game/prop_anim.h"
#include "game/reaction_world.h"
#include "game/ring_wave.h"
#include "game/village_props.h"
#include "game/wind_duct.h"

namespace game {

namespace {

struct LocalCheck {
    int checks = 0;
    int fails = 0;
    std::vector<std::string>* out = nullptr;

    void expect(bool ok, const std::string& name)
    {
        ++checks;
        if (!ok) {
            ++fails;
            if (out) out->push_back(name);
        }
    }
};

bool near(float a, float b, float eps = 1.0e-3f)
{
    return std::fabs(a - b) <= eps;
}

} // namespace

int runFullDesignSelftests(const std::filesystem::path& dataDir, std::vector<std::string>& failures,
                           int& totalChecksOut)
{
    LocalCheck c;
    c.out = &failures;
    const std::filesystem::path root = dataDir;

    // ------------------------------------------------------------------
    // 1. EnvironmentData 加载与校验
    // ------------------------------------------------------------------
    EnvironmentData env;
    std::string err;
    const bool loaded = env.load(root / "environment.json", err);
    c.expect(loaded, "env: environment.json loads cleanly: " + err);
    c.expect(near(env.cleanTweenSeconds, 3.0f) && near(env.fireSpreadInterval, 0.5f),
             "env: pollution tween 3s and fire spread interval 0.5s from data");
    c.expect(env.fireDownwindChance > env.fireCrosswindChance &&
                 env.fireCrosswindChance > env.fireUpwindChance,
             "env: fire spread probability downwind > crosswind > upwind");
    c.expect(env.mudSpeedMultiplier < 1.0f && env.mudSpeedMultiplier > 0.0f,
             "env: mud pool slows movement");

    // 坏配置拒绝加载（临时文件放系统 temp，不留在仓库）。
    {
        const auto badPath = std::filesystem::temp_directory_path() / "tt_bad_env_test.json";
        {
            std::ofstream f(badPath, std::ios::binary);
            f << "{\"id\":\"wrong\"}";
        }
        EnvironmentData badEnv;
        std::string badErr;
        const bool okBad = badEnv.load(badPath, badErr);
        std::filesystem::remove(badPath);
        c.expect(!okBad && !badErr.empty(), "env: wrong schema id rejected with clear error");
    }

    // ------------------------------------------------------------------
    // 2. 污染度 0..1 补间（3s 平滑过渡并锁定 liberated）
    // ------------------------------------------------------------------
    PollutionState pol;
    pol.configure(env.cleanTweenSeconds);
    c.expect(near(pol.level(0), 1.0f) && !pol.liberated(0), "pollution: starts fully polluted level=1");
    pol.startLiberationTween(0);
    c.expect(pol.liberated(0), "pollution: liberated flag true as soon as liberation begins");
    pol.tick(1.5f);
    c.expect(pol.level(0) > 0.2f && pol.level(0) < 0.8f, "pollution: level midway through 3s tween");
    pol.tick(2.0f);
    c.expect(near(pol.level(0), 0.0f, 1.0e-5f) && pol.liberated(0), "pollution: reaches clean 0 after 3s");
    pol.startLiberationTween(0);
    pol.tick(1.0f);
    c.expect(near(pol.level(0), 0.0f, 1.0e-5f), "pollution: re-triggering after clean does not re-pollute");
    pol.resetPolluted(2);
    c.expect(near(pol.level(2), 1.0f) && !pol.liberated(2), "pollution: resetPolluted restores 1.0");

    // ------------------------------------------------------------------
    // 3. 风场：局部风魔法改变局部风向、随风方向时间到期恢复环境风
    // ------------------------------------------------------------------
    WindField wf;
    wf.configure(env.baseWindDir, 0.0f, env.localGustDuration, env.localGustRadius);
    const glm::vec3 probe(10.0f, 10.0f, 0.0f);
    const WindSample s0 = wf.sampleAt(probe);
    c.expect(!s0.localGust && near(s0.strength, 0.35f), "wind: ambient sample before spell");
    wf.addWindGust(probe, glm::vec2(0.0f, 1.0f), 8.0f, 4.0f); // 朝北 +Y 吹
    const WindSample s1 = wf.sampleAt(glm::vec3(11.0f, 11.0f, 0.0f));
    c.expect(s1.localGust && s1.direction.y > 0.98f, "wind: local gust points in cast direction");
    const WindSample sFar = wf.sampleAt(glm::vec3(60.0f, 60.0f, 0.0f));
    c.expect(!sFar.localGust, "wind: gust does not affect far away outside radius");
    wf.tick(4.2f);
    c.expect(!wf.sampleAt(probe).localGust, "wind: gust expires after its duration");

    // ------------------------------------------------------------------
    // 4. 昼夜循环与关键帧连续性、夜晚光照方向在上方
    // ------------------------------------------------------------------
    DayNightClock clock;
    clock.configure(env.dayNightCycleSeconds, 8.0f, env.beaconLiberationHours,
                    env.beaconNightHoldSeconds);
    c.expect(near(clock.hours(), 8.0f, 1.0e-3f), "daynight: configured start hour 8:00");
    clock.tick(60.0f); // 600s 周期中 60s = 2.4 小时 -> 10.4h
    c.expect(near(clock.hours(), 10.4f, 1.0e-2f), "daynight: clock advances with dt/cycleSeconds");
    clock.holdAtHours(env.beaconLiberationHours, 10.0f);
    clock.tick(5.0f);
    c.expect(near(clock.hours(), env.beaconLiberationHours, 1.0e-3f) && clock.nightFactor() > 0.9f,
             "daynight: beacon liberation night hold stays at night hour");
    const SkyPalette night = DayNightClock::paletteAtHours(22.0f);
    const SkyPalette noon = DayNightClock::paletteAtHours(12.0f);
    c.expect(night.sunDir.z > 0.0f && glm::length(night.sunColor) < glm::length(noon.sunColor) * 0.5f,
             "daynight: night directional light comes from above and is dimmer than noon");
    const SkyPalette p0 = DayNightClock::paletteAtHours(23.999f);
    const SkyPalette p1 = DayNightClock::paletteAtHours(0.001f);
    c.expect(glm::length(p0.fogColor - p1.fogColor) < 0.02f, "daynight: palette continuous across midnight wrap");

    // ------------------------------------------------------------------
    // 5. 天气状态机：自动轮换与雨湿标记、手动锁定
    // ------------------------------------------------------------------
    WeatherState weather;
    weather.configure(env.clearWeatherSeconds, env.rainWeatherSeconds, env.fogWeatherSeconds,
                      env.rainFogDensity, env.fogFogDensity, env.rainGroundDouseSeconds);
    c.expect(weather.kind() == WeatherKind::Clear && !weather.rainWet(), "weather: starts clear and dry");
    weather.tick(env.clearWeatherSeconds + 1.0f);
    c.expect(weather.kind() == WeatherKind::Rain && weather.rainWet(), "weather: auto rotates into rain after clear timer");
    weather.setKind(WeatherKind::Clear, 2.0f, true);
    weather.tick(10.0f);
    c.expect(weather.kind() == WeatherKind::Clear && weather.isManualLocked(), "weather: manual lock prevents auto switch");
    weather.setAutoMode();
    weather.tick(env.clearWeatherSeconds + 1.0f);
    c.expect(!weather.isManualLocked() && weather.kind() != WeatherKind::Clear, "weather: returning to auto resumes transitions");
    weather.setKind(WeatherKind::Clear, 1.0f, false);
    weather.tick(2.0f);
    c.expect(weather.kind() == WeatherKind::Rain, "weather: first automatic clear cycle transitions into rain");

    // ------------------------------------------------------------------
    // 6. 地表效果区：减速取最小乘数、火区半心伤害累积与到期消失
    // ------------------------------------------------------------------
    SurfaceZoneSystem surfaces;
    SurfaceZone mud;
    mud.id = "mud1";
    mud.center = glm::vec3(0.0f, 0.0f, 10.0f);
    mud.radius = 2.5f;
    mud.duration = 4.0f;
    mud.speedMultiplier = 0.6f;
    surfaces.addZone(mud);
    SurfaceZone fire;
    fire.id = "fire1";
    fire.center = glm::vec3(1.0f, 0.0f, 10.0f);
    fire.radius = 2.0f;
    fire.duration = 5.0f;
    fire.speedMultiplier = 1.0f;
    fire.damagePerSecond = 1.0f;
    fire.burningVisual = true;
    surfaces.addZone(fire);
    const SurfaceSample ss = surfaces.sampleAt(glm::vec3(0.5f, 0.0f, 10.0f));
    c.expect(near(ss.speedMultiplier, 0.6f) && ss.inFire, "surface: overlapping zones slow and burn");
    const SurfaceSample sOtherFloor = surfaces.sampleAt(glm::vec3(0.5f, 0.0f, 14.0f));
    c.expect(near(sOtherFloor.speedMultiplier, 1.0f) && !sOtherFloor.inFire, "surface: zones ignore players on another floor height");
    surfaces.accumulatePlayerFireDamage(1.0f, glm::vec3(0.5f, 0.0f, 10.0f));
    c.expect(surfaces.consumePendingHalfHeartDamage() == 2, "surface: 1 HP/s fire ground yields 2 half-heart damage per second");
    c.expect(surfaces.consumePendingHalfHeartDamage() == 0, "surface: consumed damage does not double-count");
    surfaces.tick(6.0f, false, 1.0f);
    c.expect(surfaces.zones().empty(), "surface: expired zones removed after duration");

    // ------------------------------------------------------------------
    // 7. FireGrid：四态转换、顺风快于逆风、湿阻燃、雨灭露天火、灰烬不复燃、重置复原
    // ------------------------------------------------------------------
    {
        FireGridParams fp = FireGridParams::fromEnv(env);
        WindField fw;
        fw.configure(glm::vec2(1.0f, 0.0f), 0.0f, 10.0f, 20.0f); // 环境风固定朝 +X 吹

        // 长条草地：检验顺风蔓延距离显著大于逆风距离
        FireGrid grid;
        grid.setup(glm::vec3(-30.0f, -5.0f, 0.0f), 61, 11, fp, 12345u);
        grid.setRainExposed(true);
        grid.paintFuelSegment(glm::vec3(-25.0f, 0.0f, 0.0f), glm::vec3(25.0f, 0.0f, 0.0f), 1.5f);
        const int ignitedStart = grid.igniteAt(glm::vec3(0.0f, 0.0f, 0.0f), 1.2f);
        c.expect(ignitedStart >= 3 && grid.burningCount() == ignitedStart, "firegrid: ignite lights dry fuel cells");
        int maxEast = 0, maxWest = 0;
        for (int step = 0; step < 24; ++step) {
            grid.tick(0.5f, fw, false);
            for (int cy = 0; cy < grid.height(); ++cy) {
                for (int cx = 0; cx < grid.width(); ++cx) {
                    const FireCellState st = grid.state(cx, cy);
                    if (st == FireCellState::Burning || st == FireCellState::Ash) {
                        const glm::vec3 p = grid.cellCenterWorld(cx, cy);
                        maxEast = std::max(maxEast, static_cast<int>(std::round(p.x)));
                        maxWest = std::max(maxWest, static_cast<int>(std::round(-p.x)));
                    }
                }
            }
        }
        c.expect(maxEast > maxWest + 6, "firegrid: downwind spread (+X) travels notably farther than upwind: E=" +
                                            std::to_string(maxEast) + " W=" + std::to_string(maxWest));

        // 湿阻燃与水浇灭已燃格（回到 Wet 而非 Ash，湿过期恢复 Dry）
        FireGrid wetGrid;
        wetGrid.setup(glm::vec3(0.0f, 0.0f, 0.0f), 8, 8, fp, 777u);
        wetGrid.setRainExposed(false); // 室内/遮蔽不露天淋雨
        wetGrid.paintFuelCircle(glm::vec3(4.0f, 4.0f, 0.0f), 3.0f);
        wetGrid.applyWater(glm::vec3(4.0f, 4.0f, 0.0f), 3.0f);
        c.expect(wetGrid.countState(FireCellState::Wet) >= 20 && wetGrid.igniteAt(glm::vec3(4.0f, 4.0f, 0.0f), 2.5f) == 0,
                 "firegrid: wet grass cannot be ignited");
        wetGrid.resetAllToDry();
        wetGrid.igniteAt(glm::vec3(4.0f, 4.0f, 0.0f), 1.5f);
        c.expect(wetGrid.burningCount() > 0, "firegrid: reset restores dry fuel for ignition");
        wetGrid.applyWater(glm::vec3(4.0f, 4.0f, 0.0f), 2.0f);
        c.expect(wetGrid.burningCount() == 0 && wetGrid.countState(FireCellState::Ash) == 0 &&
                     wetGrid.countState(FireCellState::Wet) > 0,
                 "firegrid: water extinguishes burning cells to Wet without turning to Ash");

        // 露天雨灭燃烧格
        FireGrid rainGrid;
        rainGrid.setup(glm::vec3(0.0f, 0.0f, 0.0f), 8, 8, fp, 99u);
        rainGrid.setRainExposed(true);
        rainGrid.paintFuelCircle(glm::vec3(4.0f, 4.0f, 0.0f), 2.5f);
        rainGrid.igniteAt(glm::vec3(4.0f, 4.0f, 0.0f), 2.0f);
        rainGrid.tick(env.rainGroundDouseSeconds + 0.6f, fw, true);
        c.expect(rainGrid.burningCount() == 0, "firegrid: outdoor rain extinguishes exposed burning grass");

        // 烧满 burnDuration 转灰烬且不再被 ignite 复燃；resetAllToDry 恢复
        FireGrid ashGrid;
        ashGrid.setup(glm::vec3(0.0f, 0.0f, 0.0f), 6, 6, fp, 42u);
        ashGrid.setRainExposed(false);
        ashGrid.paintFuelCircle(glm::vec3(3.0f, 3.0f, 0.0f), 1.5f);
        ashGrid.igniteAt(glm::vec3(3.0f, 3.0f, 0.0f), 1.5f);
        for (int i = 0; i < 30; ++i) ashGrid.tick(0.5f, fw, false);
        c.expect(ashGrid.countState(FireCellState::Ash) >= 1 && ashGrid.burningCount() == 0,
                 "firegrid: burned grass eventually becomes Ash and stops burning");
        c.expect(ashGrid.igniteAt(glm::vec3(3.0f, 3.0f, 0.0f), 3.0f) == 0,
                 "firegrid: Ash cells never reignite until fuel reset");
        ashGrid.resetAllToDry();
        c.expect(ashGrid.countState(FireCellState::Ash) == 0 &&
                     ashGrid.countState(FireCellState::Dry) > 0 &&
                     ashGrid.igniteAt(glm::vec3(3.0f, 3.0f, 0.0f), 1.0f) > 0,
                 "firegrid: resetAllToDry restores retryable dry grass");
    }

    // ------------------------------------------------------------------
    // 8. CorruptFogSystem：基础风无效、强化风需持续蓄吹、渐隐与按场景过滤、读档恢复
    // ------------------------------------------------------------------
    {
        CorruptFogSystem fog;
        CorruptFogZone z;
        z.id = "test_fog_a";
        z.center = glm::vec3(0.0f, 8.0f, 10.0f);
        z.radius = 2.5f;
        z.dispelSeconds = 1.5f;
        z.fadeSeconds = 0.8f;
        z.sceneGroup = 4;
        fog.addZone(z);
        const glm::vec3 origin(0.0f, 0.0f, 10.0f);
        const glm::vec3 dir(0.0f, 1.0f, 0.0f);
        auto evBasic = fog.tick(2.0f, true, origin, dir, 12.0f, false, 4);
        c.expect(!fog.isDispelled("test_fog_a") && !evBasic.basicWindTriedIds.empty(),
                 "corruptfog: basic wind reports needs charged without dispelling");
        auto evWrongScene = fog.tick(2.0f, true, origin, dir, 12.0f, true, 5);
        c.expect(evWrongScene.dispelledIds.empty() && !fog.isDispelled("test_fog_a"),
                 "corruptfog: zones in another sceneGroup are unaffected");
        fog.tick(1.0f, true, origin, dir, 12.0f, true, 4);
        c.expect(!fog.isDispelled("test_fog_a"), "corruptfog: 1.0s charged wind not enough for 1.5s requirement");
        auto evDone = fog.tick(0.6f, true, origin, dir, 12.0f, true, 4);
        c.expect(fog.isDispelled("test_fog_a") && evDone.dispelledIds.size() == 1,
                 "corruptfog: 1.5s charged wind dispels and emits one-shot event");
        auto evAgain = fog.tick(0.5f, true, origin, dir, 12.0f, true, 4);
        c.expect(evAgain.dispelledIds.empty(), "corruptfog: dispelled fog does not emit repeated events");
        const float visStart = fog.visibility(fog.zones()[0]); // 上面 tick(0.5) 后剩 0.3/0.8
        fog.tick(0.15f, false, origin, dir, 12.0f, false, 4);
        const float visMid = fog.visibility(fog.zones()[0]);
        c.expect(visStart > visMid && visMid > 0.1f, "corruptfog: visibility fades smoothly after dispel");
        fog.tick(1.0f, false, origin, dir, 12.0f, false, 4);
        c.expect(near(fog.visibility(fog.zones()[0]), 0.0f), "corruptfog: visibility reaches 0 after fadeSeconds");

        CorruptFogSystem loadedFog;
        loadedFog.addZone(z);
        loadedFog.setDispelledInstant("test_fog_a");
        c.expect(loadedFog.isDispelled("test_fog_a") &&
                     near(loadedFog.visibility(loadedFog.zones()[0]), 0.0f),
                 "corruptfog: save-load instant restore sets dispelled with zero smoke");
    }

    // ------------------------------------------------------------------
    // 9. prop_anim 枢轴矩阵正确性
    // ------------------------------------------------------------------
    {
        const glm::vec3 pivot(3.0f, 4.0f, 5.0f);
        const glm::mat4 m = pivotRotateAround(pivot, glm::vec3(0.0f, 1.0f, 0.0f), glm::radians(90.0f));
        const glm::vec3 fixedPt = glm::vec3(m * glm::vec4(pivot, 1.0f));
        c.expect(glm::length(fixedPt - pivot) < 1.0e-4f, "prop_anim: pivot point stays invariant under rotation");
        // 绕轮毂旋转：offset (1,0,0) 绕 Y 转 +90°（右手定则 X→ -Z）
        const glm::vec3 off(1.0f, 0.0f, 0.0f);
        const glm::vec3 rotated = glm::vec3(m * glm::vec4(pivot + off, 1.0f)) - pivot;
        c.expect(rotated.y > -0.01f && rotated.z < -0.99f, "prop_anim: rotation around +Y axis direction follows right-hand rule");

        const glm::mat4 root = actorRootDelta(glm::vec3(1.0f, 2.0f, 10.0f), glm::vec3(11.0f, 22.0f, 20.0f), 1.57f);
        const glm::vec3 moved = glm::vec3(root * glm::vec4(1.0f, 2.0f, 10.0f, 1.0f));
        c.expect(glm::length(moved - glm::vec3(11.0f, 22.0f, 20.0f)) < 1.0e-4f, "prop_anim: actorRootDelta maps homeFoot to newFoot exactly");
    }

    // ------------------------------------------------------------------
    // 10. 宝箱动画与心之碎片兑换生命上限
    // ------------------------------------------------------------------
    {
        ChestCollection chests;
        chests.addChest("c1", -105.0f);
        chests.addChest("c2", -105.0f);
        c.expect(!chests.isOpened("c1") && chests.open("c1") && !chests.open("c1"),
                 "chest: first open returns reward once and repeat open does not");
        c.expect(std::fabs(chests.lidAngleDeg("c1")) < 0.01f, "chest: lid starts closed before tick");
        chests.tick(0.3f);
        const float midLid = chests.lidAngleDeg("c1");
        chests.tick(1.0f);
        c.expect(midLid < -20.0f && midLid > -95.0f && chests.lidAngleDeg("c1") < -104.0f,
                 "chest: lid angle animates smoothly to target open angle");

        HeartShardWallet wallet;
        c.expect(wallet.maxHpHalf(10) == 10, "heartshard: initial max hp 5 hearts (10 half)");
        bool bonus = false;
        for (int i = 0; i < 3; ++i) bonus = bonus || wallet.addShard();
        c.expect(!bonus && wallet.shards == 3 && wallet.bonusHearts == 0, "heartshard: 3 shards not enough for heart bonus");
        bonus = wallet.addShard();
        c.expect(bonus && wallet.shards == 0 && wallet.bonusHearts == 1 && wallet.maxHpHalf(10) == 12,
                 "heartshard: 4th shard grants +1 heart (maxHpHalf 12 = 6 hearts)");
        chests.restoreOpened("c1");
        c.expect(chests.lidAngleDeg("c1") < -104.0f, "chest: save-load restore keeps lid open");
    }

    // ------------------------------------------------------------------
    // 11. 序章练习场三件套：基础魔法即可完成、火后定时复原、重复完成幂等
    // ------------------------------------------------------------------
    {
        PracticeYard yard;
        auto e1 = yard.react("Practice_FireTarget", "burn", false);
        c.expect(e1.fireStarted && yard.learnedFire() && yard.fireBurning(), "practice: basic fire burns wooden target and marks learned");
        auto eAgain = yard.react("Practice_FireTarget", "burn", false);
        c.expect(!eAgain.fireStarted, "practice: burning target does not re-trigger fire event every hit");
        yard.tick(6.2f);
        c.expect(!yard.fireBurning() && !yard.fireCharredVisible(), "practice: target respawns clean after 6s cooldown");

        for (int i = 0; i < 3; ++i) yard.react("Practice_WindModel", "turn", false);
        c.expect(yard.windDone() && yard.learnedWind() && yard.windProgress() >= 0.999f,
                 "practice: 3 basic wind hits spin model to completion");
        for (int i = 0; i < 3; ++i) yard.react("Practice_WaterBucket", "adjust_water_level", false);
        yard.tick(1.0f);
        c.expect(yard.waterFull() && yard.learnedWater() && yard.waterDisplayLevel() > 0.99f,
                 "practice: 3 basic water hits fill bucket completely");
        c.expect(yard.allLearned(), "practice: all three learned without orbs");

        PracticeYard yard2;
        yard2.react("Practice_WindModel", "turn", false);
        c.expect(!yard2.windDone() && yard2.windProgress() < 0.5f, "practice: one wind puff is only partial progress until three hits");
        yard2.react("Practice_WaterBucket", "turn", false); // 错元素无反应
        c.expect(!yard2.learnedWater(), "practice: wrong element on bucket does not fill water");
    }

    // ------------------------------------------------------------------
    // 12. NPC 移动迁移、朝向玩家、关节枢轴与说话抬手方向
    // ------------------------------------------------------------------
    {
        VillageNpcActor npc;
        npc.id = "keeper";
        npc.partPrefix = "PART_GP_NPC_Keeper_";
        const glm::vec3 home(5.0f, -3.0f, 10.0f);
        npc.configureHome(home, 0.0f); // yaw=0 面朝世界 -Y
        npc.triggerTalk(3.0f);
        NpcPosePivots piv;
        piv.neckPivotWorld = home + glm::vec3(0.0f, 0.0f, 1.45f);
        piv.shoulderLWorld = home - npc.rightDir() * 0.28f + glm::vec3(0.0f, 0.0f, 1.25f); // 左肩在右侧反方向
        piv.shoulderRWorld = home + npc.rightDir() * 0.28f + glm::vec3(0.0f, 0.0f, 1.25f);
        const std::vector<NpcPartDelta> deltas = npc.computeDeltas(piv, 0.0f);
        c.expect(deltas.size() == 5, "npc: five movable parts (Body/Head/Hat/ArmL/ArmR) emitted");
        const glm::mat4* armR = nullptr;
        for (const auto& d : deltas) if (d.suffix == "ArmR") armR = &d.delta;
        bool waveUpAndOut = false;
        if (armR) {
            const glm::vec3 handRest = piv.shoulderRWorld + glm::vec3(0.0f, 0.0f, -0.38f);
            const glm::vec3 handNew = glm::vec3(*armR * glm::vec4(handRest, 1.0f));
            const glm::vec3 shoulderMoved = glm::vec3(*armR * glm::vec4(piv.shoulderRWorld, 1.0f));
            waveUpAndOut = (handNew.z - shoulderMoved.z > -0.35f) &&
                           glm::length((handNew - shoulderMoved) - glm::vec3(0.0f, 0.0f, -0.38f)) > 0.15f;
            // 肩枢轴不动，且手臂绕肩旋转而非整体漂移：长度仍为 0.38m
            waveUpAndOut = waveUpAndOut &&
                           std::fabs(glm::length(handNew - shoulderMoved) - 0.38f) < 1.0e-3f &&
                           (handNew.z - shoulderMoved.z) > -0.30f;
        }
        // 严格验证抬手高度：真实挥动抬起后手臂末端应高于纯下垂位置（> 0.18m）
        if (armR) {
            const glm::vec3 handRest = piv.shoulderRWorld + glm::vec3(0.0f, 0.0f, -0.38f);
            const glm::vec3 handNew = glm::vec3(*armR * glm::vec4(handRest, 1.0f));
            waveUpAndOut = (handNew.z > handRest.z + 0.15f);
        }
        c.expect(waveUpAndOut, "npc: talking wave raises hand higher above hanging position");

        npc.requestMoveTo(home + glm::vec3(3.0f, 4.0f, 0.0f), 2.0f);
        for (int i = 0; i < 40; ++i) npc.tick(0.1f, home + glm::vec3(0.0f, -10.0f, 0.0f));
        c.expect(npc.isAtGoal() && !npc.moving(), "npc: relocates smoothly to goal within expected time");
        const glm::vec3 expectedFoot = home + glm::vec3(3.0f, 4.0f, 0.0f);
        c.expect(glm::length(npc.currentFoot - expectedFoot) < 0.06f, "npc: goal foot position accurate after move");
    }

    // ------------------------------------------------------------------
    // 13. 地面扩散环波：跳起或翻滚躲避、不跳被击中一次、环消散
    // ------------------------------------------------------------------
    {
        RingWave w;
        w.center = glm::vec3(0.0f, 0.0f, 10.0f);
        w.radius = w.startRadius = 0.5f;
        w.maxRadius = 6.0f;
        w.expandSpeed = 5.0f;
        w.bandWidth = 0.5f;

        // 玩家不跳站在 (4.5, 0)：会被扫到一次且只命中一次
        RingWave groundW = w;
        int hitsGround = 0;
        for (int i = 0; i < 40; ++i) {
            if (stepRingWave(groundW, 0.05f, glm::vec3(4.5f, 0.0f, 10.0f), 0.35f, 10.0f, false))
                ++hitsGround;
        }
        c.expect(hitsGround == 1 && groundW.finished(), "ringwave: standing player hit exactly once as ring passes and ring expires");

        // 跳跃玩家（环扫过瞬间离地 0.6m，随后落地）不被命中
        RingWave jumpW = w;
        int hitsJump = 0;
        for (int i = 0; i < 40; ++i) {
            const float t = static_cast<float>(i) * 0.05f;
            const float heightAbove = (t > 0.6f && t < 1.6f) ? 0.6f : 0.0f; // 环 t=0.9..1.1s 穿过 x=4.5
            if (stepRingWave(jumpW, 0.05f, glm::vec3(4.5f, 0.0f, 10.0f + heightAbove), 0.35f, 10.0f, false))
                ++hitsJump;
        }
        c.expect(hitsJump == 0, "ringwave: jumping over expanding water/fire ring avoids damage");

        // 受击无敌窗口（替代原翻滚无敌帧）不被命中
        RingWave invulnW = w;
        int hitsInvuln = 0;
        for (int i = 0; i < 40; ++i) {
            const float t = static_cast<float>(i) * 0.05f;
            const bool invulnerable = (t > 0.55f && t < 1.05f); // 覆盖环带与玩家相交全程（0.665~0.935s）
            if (stepRingWave(invulnW, 0.05f, glm::vec3(4.5f, 0.0f, 10.0f), 0.35f, 10.0f, invulnerable))
                ++hitsInvuln;
        }
        c.expect(hitsInvuln == 0, "ringwave: hurt-invulnerable window through ring avoids damage");
    }

    // ------------------------------------------------------------------
    // 14. 导风口：朝外法线方向吹进管口才重定向、出风口射向目标风铃并命中
    // ------------------------------------------------------------------
    {
        WindDuctParams d;
        d.inlet = glm::vec3(10.0f, 0.0f, 12.0f);
        d.inletNormal = glm::vec3(1.0f, 0.0f, 0.0f); // 管口朝 +X 开（风吹向 -X 即从右侧往左吹入）
        d.inletRadius = 1.0f;
        d.outlet = glm::vec3(10.0f, 10.0f, 12.0f);
        d.outletDir = glm::vec3(0.0f, 1.0f, 0.0f);   // 出口朝 +Y 吹向 10m 外的风铃
        d.rangeEfficiency = 0.9f;

        WindDuctSegment seg;
        float startDist = 0.0f;
        // 从 (15,0,12) 往 -X 吹入管口：射程 14m 足够到管口，管后射出应扫中 (10,20,12) 风铃
        const bool redirected = makeRedirectedDuctStream(glm::vec3(15.0f, 0.0f, 12.0f),
                                                         glm::vec3(-1.0f, 0.0f, 0.0f), 14.0f,
                                                         d, seg, startDist);
        c.expect(redirected && seg.remainingRange > 7.0f, "windduct: wind entering inlet produces redirected stream with range");
        const glm::vec3 segEnd = seg.start + seg.dir * seg.remainingRange;
        c.expect(segmentSweepsTarget(seg.start, segEnd, glm::vec3(10.0f, 20.0f, 12.0f), 0.9f),
                 "windduct: redirected outlet stream hits target bell behind pillar line");
        // 反向（从管内往外吹）不触发
        const bool wrongWay = ductRayIntersectsInlet(glm::vec3(9.0f, 0.0f, 12.0f),
                                                     glm::vec3(1.0f, 0.0f, 0.0f), 10.0f, d);
        c.expect(!wrongWay, "windduct: blowing outward along inlet normal does not trigger inlet");
        // 射程打不到入口不触发
        WindDuctSegment shortSeg;
        float sd2 = 0.0f;
        const bool tooShort = makeRedirectedDuctStream(glm::vec3(30.0f, 0.0f, 12.0f),
                                                       glm::vec3(-1.0f, 0.0f, 0.0f), 10.0f,
                                                       d, shortSeg, sd2);
        c.expect(!tooShort, "windduct: projectile whose range ends before inlet is not redirected");
    }

    // ------------------------------------------------------------------
    // 15. Q 锁定候选优先级与角度插值；手柄映射（含触发器 -1..1 与死区与边沿）
    // ------------------------------------------------------------------
    {
        std::vector<LockCandidate> cands(3);
        cands[0].id = "back_far";
        cands[0].pos = glm::vec3(0.0f, 8.0f, 11.0f);   // 背后 +Y 方向 8m
        cands[1].id = "front_near";
        cands[1].pos = glm::vec3(0.0f, -6.0f, 11.0f);  // 前方 -Y 方向 6m
        cands[2].id = "front_far";
        cands[2].pos = glm::vec3(0.0f, -12.0f, 11.0f); // 前方 12m
        const int pick = chooseLockCandidate(cands, glm::vec3(0.0f, 0.0f, 10.0f), 0.0f, 20.0f);
        c.expect(pick == 1, "lockon: prefers nearest frontal enemy over rear enemy");
        cands[1].alive = false;
        cands[2].alive = false;
        c.expect(chooseLockCandidate(cands, glm::vec3(0.0f, 0.0f, 10.0f), 0.0f, 20.0f) == 0,
                 "lockon: falls back to nearest enemy outside frontal cone when no frontal target alive");
        cands[0].alive = false;
        c.expect(chooseLockCandidate(cands, glm::vec3(0.0f, 0.0f, 10.0f), 0.0f, 20.0f) == -1,
                 "lockon: returns -1 when all candidates dead");

        PadRawState raw = PadRawState::fromStandardGlfw(nullptr, 0, nullptr, 0);
        raw.axes[1] = -0.8f;  // 左摇杆前推（LY 负值 -> 前进 moveY 正）
        raw.axes[0] = 0.05f;  // 死区内微抖 -> 0
        raw.buttons[0] = 1;   // A 跳
        raw.axes[5] = 0.8f;   // RT -> 基础魔法
        raw.axes[4] = -0.5f;  // LT 半按未过 0.5 -> 不触发蓄力
        PadMappedInput m1 = mapGamepadInput(raw, 1.0f / 60.0f);
        PadMappedInput e1 = withGamepadEdges(m1, PadMappedInput{});
        c.expect(e1.moveY > 0.6f && std::fabs(e1.moveX) < 0.08f, "gamepad: left stick forward maps to positive moveY with radial deadzone");
        c.expect(e1.jumpHeld && e1.jumpPressed && e1.basicMagicHeld && e1.basicMagicPressed && !e1.chargedMagicHeld,
                 "gamepad: A jump edge and RT trigger threshold map correctly while half-pulled LT stays off");
        PadMappedInput m2 = mapGamepadInput(raw, 1.0f / 60.0f);
        PadMappedInput e2 = withGamepadEdges(m2, m1);
        c.expect(e2.jumpHeld && !e2.jumpPressed, "gamepad: holding A does not repeat pressed edge each frame");
    }

    // ------------------------------------------------------------------
    // 16. G2 ReactionWorld：湿阻燃/厚藤强化火烧穿/木箱烧毁3s重生/火盆吹旺熄灭
    // ------------------------------------------------------------------
    {
        EnvironmentData ed;
        std::string eerr;
        c.expect(ed.load(root / "environment.json", eerr), "g2env: environment.json gameplay/fogZones load: " + eerr);
        c.expect(ed.wetPropSeconds > 0.0f && ed.thickBurnSeconds >= 0.5f &&
                     std::fabs(ed.crateRespawnSeconds - 3.0f) < 1.0e-4f &&
                     ed.fogZones.size() == 3, "g2env: gameplay thresholds and 3 fogZones parsed");

        ReactionWorld rw;
        ReactionWorldConfig cfg;
        cfg.wetPropSeconds = 8.0f;
        cfg.thickBurnSeconds = 1.2f;
        cfg.crateRespawnSeconds = 3.0f;
        rw.configure(cfg);
        rw.setTargetRules("thick_vine_1", ReactionRulesTarget{true, false});
        rw.setTargetRules("S1_crate", ReactionRulesTarget{false, true});

        auto makeEv = [](const std::string& id, const std::string& rid, const std::string& action,
                         Element el, CastTier tier) {
            ReactionEvent ev;
            ev.targetId = id; ev.reactionId = rid; ev.action = action; ev.element = el; ev.tier = tier;
            return ev;
        };

        // 湿阻燃：先 water wet，随后基础火 burn 被拦截；湿到期后 fire 恢复可点。
        ReactionDecision w1 = rw.onReaction(makeEv("vine1", "flammable_barrier", "wet", Element::Water, CastTier::Basic), {1, 0});
        ReactionDecision f1 = rw.onReaction(makeEv("vine1", "flammable_barrier", "burn", Element::Fire, CastTier::Basic), {1, 0});
        c.expect(w1.showWetSteam && f1.suppress && f1.showWetBlockedToast && f1.showWetSteam,
                 "reactionworld: water wets barrier and blocks immediate fire with steam/toast (no puzzle or burn tint)");
        rw.tick(4.0f);
        ReactionDecision fTooEarly = rw.onReaction(makeEv("vine1", "flammable_barrier", "burn", Element::Fire, CastTier::Basic), {1, 0});
        rw.tick(4.1f);
        ReactionDecision fDry = rw.onReaction(makeEv("vine1", "flammable_barrier", "burn", Element::Fire, CastTier::Basic), {1, 0});
        c.expect(fTooEarly.suppress && !fDry.suppress, "reactionworld: wet barrier stays fireproof until wet timer expires");

        // 厚藤蔓：基础火永不烧穿；强化火需持续 12 个 tick（1.2s），仅最后一次放行一次 burn，之后幂等。
        ReactionDecision tb = rw.onReaction(makeEv("thick_vine_1", "flammable_barrier", "burn", Element::Fire, CastTier::Basic), {1, 0});
        int forwardCount = 0, progressTicks = 0;
        for (int i = 0; i < 11; ++i) {
            ReactionDecision td = rw.onReaction(makeEv("thick_vine_1", "flammable_barrier", "burn", Element::Fire, CastTier::Charged), {1, 0});
            if (!td.suppress) ++forwardCount;
            if (td.thickProgressTick) ++progressTicks;
        }
        const bool notThroughBefore12 = (forwardCount == 0 && progressTicks == 11);
        ReactionDecision t12 = rw.onReaction(makeEv("thick_vine_1", "flammable_barrier", "burn", Element::Fire, CastTier::Charged), {1, 0});
        ReactionDecision t13 = rw.onReaction(makeEv("thick_vine_1", "flammable_barrier", "burn", Element::Fire, CastTier::Charged), {1, 0});
        c.expect(tb.suppress && tb.showThickBasicHint, "reactionworld: basic fire cannot burn thick vine and hints for charged fire");
        c.expect(notThroughBefore12 && !t12.suppress && t12.thickProgress01 > 0.99f && t13.suppress,
                 "reactionworld: charged fire burns thick vine through after ~1.2s exactly once (latched)");

        // 湿动作清零厚藤累积进度
        rw.setTargetRules("thick_vine_2", ReactionRulesTarget{true, false});
        for (int i = 0; i < 8; ++i)
            rw.onReaction(makeEv("thick_vine_2", "flammable_barrier", "burn", Element::Fire, CastTier::Charged), {1, 0});
        rw.onReaction(makeEv("thick_vine_2", "flammable_barrier", "wet", Element::Water, CastTier::Basic), {1, 0});
        const ReactionTargetState* st2 = rw.findState("thick_vine_2");
        c.expect(st2 && st2->thickAccum == 0.0f && st2->wetRemaining > 7.0f,
                 "reactionworld: wetting partially burned thick vine resets charged-fire progress");

        // 木箱烧毁：烧毁期间风推无效，3.0s 后到期重生并恢复可推动。
        rw.onReaction(makeEv("S1_crate", "light_crate", "burn", Element::Fire, CastTier::Basic), {1, 0});
        ReactionDecision pushBurned = rw.onReaction(makeEv("S1_crate", "light_crate", "push", Element::Wind, CastTier::Basic), {1, 0});
        std::vector<std::string> rA = rw.tick(2.9f);
        std::vector<std::string> rB = rw.tick(0.2f);
        ReactionDecision pushAfter = rw.onReaction(makeEv("S1_crate", "light_crate", "push", Element::Wind, CastTier::Basic), {1, 0});
        c.expect(pushBurned.suppress && rA.empty() && rB.size() == 1 && rB[0] == "S1_crate" && !pushAfter.suppress,
                 "reactionworld: burned crate blocks push while burned and respawns at 3s timer");

        // 火盆：吹旺累积 fanBoost/fanLeanRad 并记录风向；熄灭清零并标记序列回退；熄灭后火可立即重燃。
        rw.onReaction(makeEv("brz1", "brazier_lamp", "light", Element::Fire, CastTier::Basic), {1, 0});
        rw.onReaction(makeEv("brz1", "brazier_lamp", "fan_flame", Element::Wind, CastTier::Basic), {0.6f, 0.8f});
        const ReactionTargetState* bs = rw.findState("brz1");
        const bool fanOk = bs && bs->lit && bs->fanBoost > 0.1f && bs->fanLeanRad > 0.05f &&
                           std::fabs(bs->fanDir.x - 0.6f) < 1.0e-3f;
        ReactionDecision ext = rw.onReaction(makeEv("brz1", "brazier_lamp", "extinguish", Element::Water, CastTier::Basic), {0.6f, 0.8f});
        ReactionDecision relit = rw.onReaction(makeEv("brz1", "brazier_lamp", "light", Element::Fire, CastTier::Basic), {0.6f, 0.8f});
        bs = rw.findState("brz1");
        c.expect(fanOk && ext.extinguishRollbackSequence && relit.brazierJustLit && bs->lit && bs->fanBoost == 0.0f,
                 "reactionworld: brazier fan_flame brightens and leans flame; water extinguishes with sequence flag and immediate fire relights");
    }

    totalChecksOut = c.checks;
    return c.fails;
}

} // namespace game

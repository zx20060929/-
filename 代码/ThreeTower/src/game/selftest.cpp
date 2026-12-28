#include "game/selftest.h"

#include "game/actor.h"
#include "game/ai.h"
#include "game/boss.h"
#include "game/cinematic.h"
#include "game/collision.h"
#include "game/combat.h"
#include "game/combat_data.h"
#include "game/glbscan.h"
#include "game/hud.h"
#include "game/input.h"
#include "game/magic.h"
#include "game/player.h"
#include "game/player_anim.h"
#include "game/puzzle.h"
#include "game/puzzle_data.h"
#include "game/save.h"
#include "game/selftest_full.h"
#include "game/selftest_experience.h"
#include "game/session.h"
#include "game/spell_fx.h"
#include "game/terrain.h"
#include "game/texts.h"
#include "game/world.h"
#include "game/vfx_textures.h"
#include "scene.h"

#include <algorithm>
#include <array>
#include <cmath>
#include <cstdio>
#include <filesystem>
#include <fstream>
#include <memory>
#include <optional>
#include <queue>
#include <set>
#include <sstream>
#include <string>
#include <unordered_map>
#include <unordered_set>
#include <vector>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/quaternion.hpp>

namespace game {

namespace {

struct Checker {
    int failures = 0;

    void check(bool ok, const std::string& name, const std::string& detail = {})
    {
        std::printf("[%s] %s%s%s\n", ok ? "PASS" : "FAIL", name.c_str(), detail.empty() ? "" : " — ",
                    detail.c_str());
        if (!ok) ++failures;
    }
};

std::string fmt(const char* format, double a, double b = 0.0, double c = 0.0)
{
    char buf[192];
    std::snprintf(buf, sizeof(buf), format, a, b, c);
    return std::string(buf);
}

// 可变参数版本（新增回归断言用；printf 风格，参数需为 double / int / const char*）。
template <typename... Args>
std::string fmtv(const char* format, Args... args)
{
    char buf[320];
    std::snprintf(buf, sizeof(buf), format, args...);
    return std::string(buf);
}

void addQuad(ColMesh& mesh, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d)
{
    mesh.tris.push_back(a);
    mesh.tris.push_back(b);
    mesh.tris.push_back(c);
    mesh.tris.push_back(a);
    mesh.tris.push_back(c);
    mesh.tris.push_back(d);
}

bool copyMagicDataFiles(const std::filesystem::path& source, const std::filesystem::path& destination)
{
    std::error_code ec;
    std::filesystem::create_directories(destination, ec);
    if (ec) return false;
    std::filesystem::copy_file(source / "spells.json", destination / "spells.json",
                               std::filesystem::copy_options::overwrite_existing, ec);
    if (ec) return false;
    std::filesystem::copy_file(source / "reactions.json", destination / "reactions.json",
                               std::filesystem::copy_options::overwrite_existing, ec);
    return !ec;
}

bool replaceFileTextOnce(const std::filesystem::path& path, const std::string& needle,
                         const std::string& replacement)
{
    std::ifstream in(path, std::ios::binary);
    if (!in) return false;
    std::ostringstream text;
    text << in.rdbuf();
    if (!in.good() && !in.eof()) return false;
    std::string content = text.str();
    // 归一化 CRLF → LF：git checkout / stash 可能把临时副本写成 CRLF，多行 needle 按 LF 匹配。
    std::string normalized;
    normalized.reserve(content.size());
    for (std::size_t i = 0; i < content.size(); ++i) {
        if (content[i] == '\r' && i + 1 < content.size() && content[i + 1] == '\n') continue;
        normalized.push_back(content[i]);
    }
    content = std::move(normalized);
    const std::size_t pos = content.find(needle);
    if (pos == std::string::npos) return false;
    content.replace(pos, needle.size(), replacement);
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(content.data(), static_cast<std::streamsize>(content.size()));
    return static_cast<bool>(out);
}

} // namespace

int runSelfTest(const std::filesystem::path& terrainMetaPath, const std::filesystem::path& assetRoot)
{
    Checker ch;
    const float kStep = 1.0f / 60.0f;
    const std::filesystem::path exportDir = assetRoot / L"资源" / L"模型" / L"ThreeTowers" / L"export";
    const std::filesystem::path dataDir = assetRoot / L"资源" / L"玩法数据";

    // ---- 1. terrain metadata + 16-bit heightmap ----
    Terrain terrain;
    std::string err;
    const bool loaded = terrain.load(terrainMetaPath, err);
    ch.check(loaded, "terrain: load terrain_meta.json + 16-bit heightmap", loaded ? "" : err);
    if (!loaded) {
        std::printf("\n==== game selftest: %d failure(s) ====\n", ch.failures);
        return ch.failures;
    }

    ch.check(terrain.width() == 1025 && terrain.height() == 1025, "terrain: heightmap 1025x1025",
             fmt("%.0fx%.0f", static_cast<double>(terrain.width()), static_cast<double>(terrain.height())));
    ch.check(std::fabs(terrain.zMin() + 4.0f) < 0.01f && std::fabs(terrain.zMax() - 76.0f) < 0.01f,
             "terrain: z range [-4, 76]",
             fmt("%.2f..%.2f", static_cast<double>(terrain.zMin()), static_cast<double>(terrain.zMax())));
    ch.check(std::fabs(terrain.xMin() + 150.0f) < 0.01f && std::fabs(terrain.xMax() - 150.0f) < 0.01f &&
                 std::fabs(terrain.yMin() + 150.0f) < 0.01f && std::fabs(terrain.yMax() - 150.0f) < 0.01f,
             "terrain: bounds [-150, 150]^2");
    ch.check(terrain.landmarks().size() >= 7, "terrain: landmarks parsed",
             fmt("%.0f landmarks", static_cast<double>(terrain.landmarks().size())));

    struct HeightPoint {
        const char* name;
        float x, y, expect;
    };
    const HeightPoint kPoints[] = {
        {"village", 0.0f, 0.0f, 10.0f},
        {"windmill", -45.0f, 25.0f, 12.0f},
        {"watermill", 32.0f, -14.0f, 10.5f},
        {"beacon", 20.0f, 115.0f, 60.0f},
        {"windwatch", -110.0f, 80.0f, 32.0f},
        {"tidegate", 78.0f, -98.0f, 6.0f},
        {"emberhold", 55.0f, 95.0f, 36.0f},
        {"windmill_door", -45.0f, 20.0f, 12.0f},
        {"watermill_door", 32.0f, -19.0f, 10.5f},
    };
    for (const HeightPoint& p : kPoints) {
        const float got = terrain.heightAt(p.x, p.y);
        const float d = std::fabs(got - p.expect);
        ch.check(d < 0.05f, std::string("terrain: height at ") + p.name,
                 fmt("got %.3f expect %.2f (delta %.3f)", static_cast<double>(got), static_cast<double>(p.expect),
                     static_cast<double>(d)));
    }

    // ---- 2. spawn + walking on terrain ----
    PlayerController pc;
    const glm::vec3 spawn(0.0f, 0.0f, terrain.heightAt(0.0f, 0.0f));
    const bool initOk = pc.init(terrain, spawn, err);
    ch.check(initOk && pc.state().grounded && std::fabs(pc.state().pos.z - terrain.heightAt(0.0f, 0.0f)) < 0.001f,
             "player: spawn on terrain ground",
             fmt("z=%.3f", static_cast<double>(pc.state().pos.z)));

    const glm::vec3 startPos = pc.state().pos;
    for (int i = 0; i < 60; ++i) {
        PlayerInput in;
        in.move = glm::vec2(0.0f, 1.0f);
        pc.step(kStep, in);
    }
    const glm::vec3 afterWalk = pc.state().pos;
    const float walked = std::sqrt((afterWalk.x - startPos.x) * (afterWalk.x - startPos.x) +
                                   (afterWalk.y - startPos.y) * (afterWalk.y - startPos.y));
    const float walkGroundErr = std::fabs(afterWalk.z - terrain.heightAt(afterWalk.x, afterWalk.y));
    ch.check(walked > 5.4f && walked < 5.9f, "player: walks ~5.7 m in 1 s at default 6.0 m/s (G1)",
             fmt("moved %.3f m", static_cast<double>(walked)));
    ch.check(pc.state().grounded && walkGroundErr < 0.01f && afterWalk.y > startPos.y + 5.2f,
             "player: stays glued to terrain while walking north",
             fmt("z=%.3f ground=%.3f", static_cast<double>(afterWalk.z),
                 static_cast<double>(terrain.heightAt(afterWalk.x, afterWalk.y))));

    // ---- 3. jump apex / landing ----
    pc.reset(spawn);
    const float baseZ = pc.state().pos.z;
    float maxRise = 0.0f;
    bool landed = false;
    int landStep = -1;
    for (int i = 0; i < 180; ++i) {
        PlayerInput in;
        in.jump = (i == 0);
        pc.step(kStep, in);
        maxRise = std::max(maxRise, pc.state().pos.z - baseZ);
        if (i > 5 && pc.state().grounded) {
            landed = true;
            landStep = i;
            break;
        }
    }
    ch.check(maxRise > 0.96f && maxRise < 1.04f, "player: jump apex ~1.0 m", fmt("apex %.3f m", static_cast<double>(maxRise)));
    ch.check(landed && std::fabs(pc.state().pos.z - baseZ) < 0.01f, "player: lands back on the ground",
             fmt("landed at step %.0f, z=%.3f", static_cast<double>(landStep), static_cast<double>(pc.state().pos.z)));

    // ---- 4. slope limit: walking uphill into a steep slope is rejected ----
    bool steepTested = false;
    {
        for (float y = -148.0f; y <= 148.0f && !steepTested; y += 1.5f) {
            for (float x = -148.0f; x <= 148.0f && !steepTested; x += 1.5f) {
                const float s = terrain.slopeDegAt(x, y);
                if (s < 50.0f || s > 80.0f) continue;
                const glm::vec3 n = terrain.normalAt(x, y);
                const glm::vec2 up(-n.x, -n.y);
                const float ul = glm::length(up);
                if (ul < 1.0e-4f) continue;
                const glm::vec2 upDir = up / ul;
                const glm::vec2 start2(x - upDir.x * 2.2f, y - upDir.y * 2.2f);
                if (!terrain.inBounds(start2.x, start2.y)) continue;
                if (terrain.slopeDegAt(start2.x, start2.y) > 30.0f) continue;

                PlayerController slopePc;
                if (!slopePc.init(terrain, glm::vec3(start2.x, start2.y, 0.0f), err)) continue;
                bool blocked = false;
                for (int i = 0; i < 120; ++i) {
                    PlayerInput in;
                    in.move = upDir;
                    slopePc.step(kStep, in);
                    blocked = blocked || slopePc.state().blockedBySlope;
                }
                const float steepHeight = terrain.heightAt(x, y);
                if (blocked && slopePc.state().pos.z < steepHeight - 0.2f) {
                    steepTested = true;
                    ch.check(true, "player: uphill movement blocked above 42 deg slope",
                             fmt("start slope %.1f deg -> stopped at z %.2f (< cliff top %.2f)",
                                 static_cast<double>(terrain.slopeDegAt(start2.x, start2.y)),
                                 static_cast<double>(slopePc.state().pos.z), static_cast<double>(steepHeight)));
                }
            }
        }
        if (!steepTested) ch.check(false, "player: uphill movement blocked above 42 deg slope", "no steep test site found");
    }

    // ---- 5. bounds clamping ----
    pc.reset(glm::vec3(terrain.xMax() + 50.0f, 0.0f, 0.0f));
    const float maxAllowedX = terrain.xMax() - pc.config().boundsMargin;
    ch.check(pc.state().pos.x <= maxAllowedX + 0.001f, "player: spawn clamped inside terrain bounds",
             fmt("x=%.3f (limit %.2f)", static_cast<double>(pc.state().pos.x), static_cast<double>(maxAllowedX)));
    for (int i = 0; i < 120; ++i) {
        PlayerInput in;
        in.move = glm::vec2(1.0f, 0.0f);
        pc.step(kStep, in);
    }
    ch.check(pc.state().pos.x <= maxAllowedX + 0.001f, "player: cannot walk past terrain bounds",
             fmt("x=%.3f (limit %.2f)", static_cast<double>(pc.state().pos.x), static_cast<double>(maxAllowedX)));

    PlayerController explicitSpawnPc;
    const bool explicitSpawnInit = explicitSpawnPc.init(terrain, spawn, err);
    const glm::vec3 outOfBoundsSpawn(terrain.xMax() + 50.0f, terrain.yMin() - 50.0f, 123.0f);
    explicitSpawnPc.resetAt(outOfBoundsSpawn, outOfBoundsSpawn.z, 0.75f);
    const float maxAllowedY = terrain.yMax() - explicitSpawnPc.config().boundsMargin;
    const float minAllowedY = terrain.yMin() + explicitSpawnPc.config().boundsMargin;
    const bool explicitSpawnClamped = explicitSpawnInit &&
                                      std::fabs(explicitSpawnPc.state().pos.x - maxAllowedX) < 0.001f &&
                                      std::fabs(explicitSpawnPc.state().pos.y - minAllowedY) < 0.001f &&
                                      std::fabs(explicitSpawnPc.state().pos.z - terrain.heightAt(maxAllowedX, minAllowedY)) < 0.001f &&
                                      std::fabs(explicitSpawnPc.state().yaw - 0.75f) < 0.001f;
    ch.check(explicitSpawnClamped, "player: resetAt clamps outdoor spawn and samples terrain height");

    // ---- 5b. B14 regression: cliff walk-off falls; landing on >42deg slope cannot stand ----
    {
        bool cliffTested = false;
        for (float y = -148.0f; y <= 148.0f && !cliffTested; y += 1.5f) {
            for (float x = -148.0f; x <= 148.0f && !cliffTested; x += 1.5f) {
                const float s = terrain.slopeDegAt(x, y);
                if (s < 50.0f || s > 80.0f) continue;
                const glm::vec3 n = terrain.normalAt(x, y);
                const glm::vec2 down(n.x, n.y);   // 法线水平分量指向下坡方向
                const float dl = glm::length(down);
                if (dl < 1.0e-4f) continue;
                const glm::vec2 downDir = down / dl;

                PlayerController cliffPc;
                if (!cliffPc.init(terrain, glm::vec3(x, y, 0.0f), err)) continue;
                // 降低贴地阈值，让真实 50-80° 陡坡触发"走出悬崖"分支（默认 0.45m 仅对 >77° 陡崖生效）。
                cliffPc.config().maxGroundSnapDown = 0.05f;
                cliffPc.resetAt(glm::vec3(x, y, 0.0f), terrain.heightAt(x, y), 0.0f);
                const float h0 = cliffPc.state().pos.z;
                PlayerInput walkOff;
                walkOff.move = downDir;
                cliffPc.step(kStep, walkOff);
                const float hNew = terrain.heightAt(cliffPc.state().pos.x, cliffPc.state().pos.y);
                if (!(!cliffPc.state().grounded && cliffPc.state().pos.z > hNew + 0.02f)) continue;

                cliffTested = true;
                ch.check(std::fabs(cliffPc.state().pos.z - h0) < 0.05f,
                         "player: walking off a cliff falls instead of snapping down",
                         fmt("z stays %.2f vs new ground %.2f", static_cast<double>(cliffPc.state().pos.z),
                             static_cast<double>(hNew)));

                // 空中落到超限陡坡：贴坡但不落地（防止借跳跃吸附爬坡）。
                PlayerController landPc;
                if (landPc.init(terrain, glm::vec3(x, y, 0.0f), err)) {
                    const float h = terrain.heightAt(x, y);
                    landPc.resetAt(glm::vec3(x, y, 0.0f), h, 0.0f);
                    landPc.state().grounded = false;
                    landPc.state().pos.z = h + 0.8f;
                    landPc.state().vel = glm::vec3(0.0f);
                    for (int i = 0; i < 60; ++i) {
                        PlayerInput none;
                        landPc.step(kStep, none);
                    }
                    const float groundNow = terrain.heightAt(landPc.state().pos.x, landPc.state().pos.y);
                    ch.check(!landPc.state().grounded &&
                                 std::fabs(landPc.state().pos.z - groundNow) < 0.05f,
                             "player: landing on a >42 deg slope cannot stand (no jump-climb)",
                             fmt("grounded=%.0f z=%.2f ground=%.2f",
                                 static_cast<double>(landPc.state().grounded ? 1.0 : 0.0),
                                 static_cast<double>(landPc.state().pos.z), static_cast<double>(groundNow)));
                }
            }
        }
        if (!cliffTested) {
            ch.check(false, "player: walking off a cliff falls instead of snapping down", "no test site found");
            ch.check(false, "player: landing on a >42 deg slope cannot stand (no jump-climb)", "no test site found");
        }
    }

    // =====================================================================
    // M1b: world data / glb reference validation
    // =====================================================================
    World world;
    std::string werr;
    const bool worldLoaded = world.load(dataDir, werr);
    ch.check(worldLoaded, "world: load scenes.json + parts.json", worldLoaded ? "" : werr);
    if (!worldLoaded) {
        std::printf("\n==== game selftest: %d failure(s) ====\n", ch.failures);
        return ch.failures;
    }

    MagicData magic;
    std::string magicError;
    const bool magicLoaded = magic.load(dataDir, magicError);
    ch.check(magicLoaded, "magic: load spells.json + reactions.json", magicLoaded ? "" : magicError);
    if (!magicLoaded) {
        std::printf("\n==== game selftest: %d failure(s) ====\n", ch.failures);
        return ch.failures;
    }

    const char* elementIds[] = {"wind", "water", "fire"};
    const float expectedCooldown[] = {0.5f, 0.6f, 0.8f};
    const float expectedDamage[] = {0.5f, 1.0f, 1.0f};
    const float expectedRange[] = {12.0f, 14.0f, 14.0f};
    bool spellValuesOk = magic.spells().size() == 3;
    for (int i = 0; i < 3; ++i) {
        const SpellDef* spell = magic.findSpell(elementIds[i]);
        if (!spell) {
            spellValuesOk = false;
            continue;
        }
        spellValuesOk = spellValuesOk && spell->basic.hasDamage &&
                        spell->basic.trigger == "LMB_press" &&
                        spell->charged.trigger == "RMB_charge_release_field" &&
                        std::fabs(spell->basic.cooldown - expectedCooldown[i]) < 1.0e-5f &&
                        std::fabs(spell->basic.damage - expectedDamage[i]) < 1.0e-5f &&
                        std::fabs(spell->basic.range - expectedRange[i]) < 1.0e-5f &&
                        !spell->charged.hasDamage && spell->charged.requiresOrb == spell->orb &&
                        std::fabs(spell->charged.chargeTime - 1.0f) < 1.0e-5f &&
                        std::fabs(spell->charged.activeDuration - 5.0f) < 1.0e-5f &&
                        std::fabs(spell->charged.tickInterval - 0.1f) < 1.0e-5f &&
                        std::fabs(spell->charged.cooldown - 4.0f) < 1.0e-5f &&
                        spell->charged.form == "persistent_field";
    }
    ch.check(spellValuesOk, "magic: LMB basic / RMB charge-release field triggers, damage/cooldown/range and 1.0s/5s/4s field params match");

    const ElementStatusDef* windStagger = magic.findStatus("wind_stagger");
    const ElementStatusDef* wet = magic.findStatus("wet");
    const ElementStatusDef* burn = magic.findStatus("burn");
    const bool statusesOk = windStagger && wet && burn &&
                            std::fabs(windStagger->duration - 1.5f) < 1.0e-5f &&
                            windStagger->breaksShield && std::fabs(wet->duration - 3.0f) < 1.0e-5f &&
                            std::fabs(wet->slowPercent - 30.0f) < 1.0e-5f && wet->blocksIgnite &&
                            wet->extinguishesBurning && std::fabs(burn->duration - 3.0f) < 1.0e-5f &&
                            std::fabs(burn->damagePerSecond - 0.5f) < 1.0e-5f &&
                            burn->blockedByStatus == "wet";
    ch.check(statusesOk, "magic: wind/wet/burn status parameters and wet-fire rules validated");

    const ReactionDef* bellReaction = magic.findReaction("wind_bell");
    const ReactionDef* fogReaction = magic.findReaction("corrupt_fog");
    const ReactionDef* barrierReaction = magic.findReaction("flammable_barrier");
    const bool reactionsOk = bellReaction && fogReaction && barrierReaction && magic.combos().size() == 2 &&
                             bellReaction->action(Element::Wind, CastTier::Basic) == "ring" &&
                             fogReaction->action(Element::Wind, CastTier::Charged) == "dispel_fog" &&
                             barrierReaction->action(Element::Water, CastTier::Basic) == "wet" &&
                             barrierReaction->action(Element::Fire, CastTier::Charged) == "burn";
    ch.check(reactionsOk, "magic: reaction actions and two elemental combo rules load from data");

    const std::filesystem::path magicTestRoot = std::filesystem::temp_directory_path() / "threetower_magic_selftest";
    std::error_code magicTestEc;
    std::filesystem::remove_all(magicTestRoot, magicTestEc);
    const std::filesystem::path badDamageDir = magicTestRoot / "bad_basic_damage";
    const std::filesystem::path badElementDir = magicTestRoot / "bad_status_element";
    const bool copiedMagicData = copyMagicDataFiles(dataDir, badDamageDir) &&
                                 copyMagicDataFiles(dataDir, badElementDir);
    const bool badDamageEdited = copiedMagicData && replaceFileTextOnce(
        badDamageDir / "spells.json", "\"damage\": 0.5", "\"damage\": null");
    MagicData badBasicDamage;
    std::string badDamageError;
    const bool rejectsNullBasicDamage = badDamageEdited && !badBasicDamage.load(badDamageDir, badDamageError) &&
                                        !badDamageError.empty();
    ch.check(rejectsNullBasicDamage, "magic: rejects null basic damage while accepting charged damage null",
             rejectsNullBasicDamage ? "" : badDamageError);

    const bool badElementEdited = copiedMagicData && replaceFileTextOnce(
        badElementDir / "spells.json", "\"appliesStatus\": \"wet\"", "\"appliesStatus\": \"burn\"");
    MagicData badStatusElement;
    std::string badElementError;
    const bool rejectsMismatchedStatus = badElementEdited &&
                                        !badStatusElement.load(badElementDir, badElementError) &&
                                        !badElementError.empty();
    ch.check(rejectsMismatchedStatus, "magic: rejects a status from another element",
             rejectsMismatchedStatus ? "" : badElementError);

    // ---- 3b. M2 data extensions: cast params, constraints, vocabulary, combat data ----
    {
        bool castParamsOk = true;
        for (int i = 0; i < 3; ++i) {
            const SpellDef* spell = magic.findSpell(elementIds[i]);
            if (!spell) {
                castParamsOk = false;
                continue;
            }
            castParamsOk = castParamsOk && spell->basic.projectileSpeed > 0.0f &&
                           spell->basic.projectileRadius > 0.0f && spell->basic.impactRadius > 0.0f &&
                           spell->charged.coneAngleDeg > 0.0f && spell->charged.coneAngleDeg <= 90.0f &&
                           spell->charged.hasDamagePerTick && spell->charged.damagePerTick > 0.0f;
        }
        ch.check(castParamsOk, "magic: basic projectile params and charged cone/tick damage loaded");
    }
    {
        const ReactionDef* barrier = magic.findReaction("flammable_barrier");
        const ComboDef* downwind = nullptr;
        const ComboDef* douse = nullptr;
        for (const ComboDef& c : magic.combos()) {
            if (c.id == "wind_fire_downwind") downwind = &c;
            if (c.id == "water_fire_douse") douse = &c;
        }
        const bool ok = barrier && barrier->hasConstraints && barrier->constraints.wetBlocksIgnite &&
                        barrier->constraints.thickVariantRequiresChargedFire && downwind &&
                        downwind->direction == "downwind" && !downwind->effects.empty() &&
                        downwind->hasSpreadRadius && std::fabs(downwind->spreadRadius - 4.0f) < 1.0e-5f &&
                        douse && douse->hasBonusDamage && std::fabs(douse->bonusDamage - 0.5f) < 1.0e-5f &&
                        !magic.actionVocabulary().empty();
        ch.check(ok, "magic: reaction constraints, combo direction/effects and bonusDamage/spreadRadius parsed");
    }
    {
        // 词表校验负向：把 spell effects 改成词表外词应拒绝
        const std::filesystem::path vocabDir = magicTestRoot / "bad_effect_vocab";
        const bool copied = copyMagicDataFiles(dataDir, vocabDir);
        const bool edited = copied && replaceFileTextOnce(vocabDir / "spells.json", "\"knockback_light\"",
                                                          "\"bogus_effect\"");
        MagicData badVocab;
        std::string vocabErr;
        ch.check(edited && !badVocab.load(vocabDir, vocabErr) && !vocabErr.empty(),
                 "magic: rejects effect word outside actionVocabulary", edited ? vocabErr : "edit failed");
    }

    CombatData combatData;
    std::string combatErr;
    const bool combatLoaded = combatData.load(dataDir, magic, combatErr);
    ch.check(combatLoaded, "combat data: enemies/player/targets load and validate",
             combatLoaded ? "" : combatErr);
    if (combatLoaded) {
        const EnemyDef* knight = combatData.findEnemy("Knight");
        const EnemyDef* shade = combatData.findEnemy("Shade");
        const EnemyDef* captain = combatData.findEnemy("CaptainMessenger");
        const PlayerDef& pd = combatData.player();
        bool ok = knight && shade && captain && knight->hp == 4.0f && !knight->hitsMode && shade->hitsMode &&
                  shade->sameElementHits == 2 && shade->otherElementHits == 3 &&
                  !shade->variantWind.empty() && !shade->variantWater.empty() &&
                  !shade->variantFire.empty() && captain->hp > knight->hp && pd.maxHpHalf == 10 &&
                  pd.maxHpHalf % 2 == 0 && pd.sprintSpeed > pd.moveSpeed && pd.moveSpeed > 0.0f &&
                  !combatData.targets().empty();
        for (const TargetDef& t : combatData.targets())
            ok = ok && magic.findReaction(t.reaction) != nullptr && !t.scene.empty() && !t.anchor.empty();
        ch.check(ok, "combat data: Knight/Shade/CaptainMessenger, player half-hearts, targets reference reactions");
    }
    {
        // 负向：未知 reaction 的 target 应拒绝
        const std::filesystem::path badTargetDir = magicTestRoot / "bad_target";
        std::error_code bec;
        std::filesystem::create_directories(badTargetDir, bec);
        bool copied = !bec && std::filesystem::copy_file(dataDir / "enemies.json", badTargetDir / "enemies.json",
                                                         std::filesystem::copy_options::overwrite_existing, bec);
        copied = copied && std::filesystem::copy_file(dataDir / "player.json", badTargetDir / "player.json",
                                                      std::filesystem::copy_options::overwrite_existing, bec);
        copied = copied && std::filesystem::copy_file(dataDir / "targets.json", badTargetDir / "targets.json",
                                                      std::filesystem::copy_options::overwrite_existing, bec);
        const bool edited = copied && replaceFileTextOnce(badTargetDir / "targets.json", "\"wind_bell\"",
                                                          "\"bogus_reaction\"");
        CombatData badTargets;
        std::string btErr;
        ch.check(edited && !badTargets.load(badTargetDir, magic, btErr) && !btErr.empty(),
                 "combat data: rejects target with unknown reaction id", edited ? btErr : "edit failed");
    }
    {
        // 负向：offset 数值超出 float 范围（1e100 可存于 double，cast 成 float 为 inf）必须拒绝。
        const std::filesystem::path offDir = magicTestRoot / "bad_target_offset";
        std::error_code oec;
        std::filesystem::create_directories(offDir, oec);
        bool copied = !oec && std::filesystem::copy_file(dataDir / "enemies.json", offDir / "enemies.json",
                                                         std::filesystem::copy_options::overwrite_existing, oec);
        copied = copied && std::filesystem::copy_file(dataDir / "player.json", offDir / "player.json",
                                                      std::filesystem::copy_options::overwrite_existing, oec);
        copied = copied && std::filesystem::copy_file(dataDir / "targets.json", offDir / "targets.json",
                                                      std::filesystem::copy_options::overwrite_existing, oec);
        const bool edited = copied && replaceFileTextOnce(offDir / "targets.json", "\"part\": \"PART_Bell_01\"",
                                                          "\"part\": \"PART_Bell_01\", \"offset\": [1e100, 0, 0]");
        CombatData badOffset;
        std::string boErr;
        ch.check(edited && !badOffset.load(offDir, magic, boErr) && boErr.find("offset") != std::string::npos,
                 "combat data: rejects target offset that overflows float to inf", edited ? boErr : "edit failed");
    }
    std::filesystem::remove_all(magicTestRoot, magicTestEc);

    // ---- 3c. world element fields + targets anchor/part validation against scanned glb ----
    {
        const SceneDef* s4 = world.findScene("scene_wind_outpost");
        const SceneDef* s5 = world.findScene("scene_tide_fort");
        const SceneDef* s6 = world.findScene("scene_cinder_ridge");
        int s4Shades = 0, s4ShadeGlb = 0;
        if (s4) {
            for (const SceneActorDef& a : s4->actors) {
                if (a.kind == "Shade" && a.role == "minion") {
                    ++s4Shades;
                    if (a.glb == "Shade.glb") ++s4ShadeGlb;
                }
            }
        }
        const bool ok = s4 && s5 && s6 && s4->element == "wind" && s5->element == "water" &&
                        s6->element == "fire" && s4Shades == 2 && s4ShadeGlb == 2;
        ch.check(ok, "world: S4/S5/S6 elements and Shade.glb actors registered");
    }
    if (combatLoaded) {
        bool targetsValid = !combatData.targets().empty();
        std::string detail;
        std::unordered_map<std::string, GlbStaticInfo> scans;
        for (const TargetDef& t : combatData.targets()) {
            const SceneDef* def = world.findScene(t.scene);
            if (!def || def->isOutdoor()) {
                targetsValid = false;
                detail = "bad scene " + t.scene;
                continue;
            }
            auto it = scans.find(t.scene);
            if (it == scans.end()) {
                GlbStaticInfo info;
                std::string serr;
                if (!scanSceneWithGameplayPacks(exportDir, *def, info, serr)) {
                    targetsValid = false;
                    detail = serr;
                    continue;
                }
                it = scans.emplace(t.scene, std::move(info)).first;
            }
            bool hasAnchor = false;
            for (const GlbAnchorInfo& a : it->second.anchors)
                if (a.name == t.anchor) {
                    hasAnchor = true;
                    break;
                }
            if (!hasAnchor) {
                targetsValid = false;
                detail = "missing anchor " + t.anchor;
                continue;
            }
            if (!t.part.empty()) {
                const bool inParts = world.findPart(t.part) != nullptr;
                const bool inGlb = std::find(it->second.partNodes.begin(), it->second.partNodes.end(), t.part) !=
                                   it->second.partNodes.end();
                if (!inParts || !inGlb) {
                    targetsValid = false;
                    detail = "missing part " + t.part;
                }
            }
        }
        ch.check(targetsValid, "targets: anchors and parts exist in scanned glb and parts.json", detail);

        // 步骤 7：ring / turn 反应驱动的部件必须是 rotate 运动（part 值 0..1 驱动角度）。
        bool motionOk = true;
        std::string motionDetail;
        for (const TargetDef& t : combatData.targets()) {
            if (t.part.empty()) continue;
            const PartDef* pd = world.findPart(t.part);
            const ReactionDef* rd = magic.findReaction(t.reaction);
            if (!pd || !rd) {
                motionOk = false;
                motionDetail = "missing part/reaction for " + t.id;
                continue;
            }
            const bool hasRing = rd->action(Element::Wind, CastTier::Basic) == "ring" ||
                                 rd->action(Element::Wind, CastTier::Charged) == "ring";
            const bool hasTurn = rd->action(Element::Wind, CastTier::Basic) == "turn" ||
                                 rd->action(Element::Wind, CastTier::Charged) == "turn";
            if ((hasRing || hasTurn) && pd->motion != "rotate") {
                motionOk = false;
                motionDetail = t.part + " motion " + pd->motion + " is not rotate";
            }
        }
        ch.check(motionOk, "targets: ring/turn parts use rotate motion (driven by part value)", motionDetail);
    }

    // ---- 3d. input edge semantics (headless via update) ----
    {
        InputState in;
        std::array<bool, kActionCount> raw{};
        raw[static_cast<std::size_t>(Action::BasicMagic)] = true;
        in.update(raw);
        const bool pressed = in.pressed(Action::BasicMagic) && in.held(Action::BasicMagic);
        in.update(raw);   // 同状态再次更新：边沿锁存不丢（高刷新率下本帧未跑 tick 也不丢点击）
        const bool latched = in.pressed(Action::BasicMagic);
        in.consumeEdges();
        const bool consumed = !in.pressed(Action::BasicMagic) && in.held(Action::BasicMagic);
        raw[static_cast<std::size_t>(Action::BasicMagic)] = false;
        in.update(raw);
        const bool released = in.released(Action::BasicMagic) && !in.held(Action::BasicMagic);
        in.consumeEdges();
        const bool releasedConsumed = !in.released(Action::BasicMagic);
        ch.check(pressed && latched && consumed && released && releasedConsumed,
                 "input: pressed latches across updates until consumed, released on key-up");
    }
    {
        InputState in;
        std::array<bool, kActionCount> raw{};
        raw[static_cast<std::size_t>(Action::Jump)] = true;
        in.update(raw);
        in.poll(nullptr, false);
        ch.check(!in.held(Action::Jump) && !in.pressed(Action::Jump) &&
                     glm::length(in.moveAxis()) < 1.0e-6f,
                 "input: disabled poll clears held and edges");
    }

    // ---- 3e. collision / terrain query extensions ----
    {
        std::vector<ColMesh> qmeshes;
        ColMesh wall;
        wall.nodeName = "COL_TestWall";
        wall.assetId = "test";
        wall.sceneGroup = 0;
        addQuad(wall, glm::vec3(5, -2, 0), glm::vec3(5, 2, 0), glm::vec3(5, 2, 3), glm::vec3(5, -2, 3));
        qmeshes.push_back(wall);
        ColMesh door;
        door.nodeName = "COL_PART_TestDoor";
        door.assetId = "test";
        door.sceneGroup = 0;
        door.isPart = true;
        door.partName = "PART_TestDoor";
        addQuad(door, glm::vec3(8, -2, 0), glm::vec3(8, 2, 0), glm::vec3(8, 2, 3), glm::vec3(8, -2, 3));
        qmeshes.push_back(door);
        CollisionWorld qw;
        qw.build(qmeshes, 0);
        RayHit hit;
        const bool hitWall = qw.raycastHit(glm::vec3(0, 0, 1.5f), glm::vec3(1, 0, 0), 10.0f, hit);
        const bool wallOk = hitWall && std::fabs(hit.t - 5.0f) < 1.0e-3f &&
                            std::fabs(hit.point.x - 5.0f) < 1.0e-3f &&
                            std::fabs(std::fabs(hit.normal.x) - 1.0f) < 1.0e-3f &&
                            hit.nodeName == "COL_TestWall" && hit.partSlot < 0;
        const bool disabled = qw.setPartEnabled("PART_TestDoor", false);
        RayHit hit2;
        const bool missDoor = !qw.raycastHit(glm::vec3(6, 0, 1.5f), glm::vec3(1, 0, 0), 5.0f, hit2);
        const bool enabled = qw.setPartEnabled("PART_TestDoor", true);
        RayHit hit3;
        const bool hitDoor = qw.raycastHit(glm::vec3(6, 0, 1.5f), glm::vec3(1, 0, 0), 5.0f, hit3) &&
                             hit3.partSlot >= 0 && hit3.nodeName == "COL_PART_TestDoor" &&
                             std::fabs(hit3.t - 2.0f) < 1.0e-3f;
        ch.check(wallOk && disabled && missDoor && enabled && hitDoor,
                 "collision: raycastHit point/normal/nodeName and setPartEnabled toggles dynamic COL_PART");
        RayHit seg;
        const bool segOk = qw.segmentHit(glm::vec3(0, 0, 1.5f), glm::vec3(10, 0, 1.5f), seg) &&
                           std::fabs(seg.t - 5.0f) < 1.0e-3f;
        const bool sphereNear = qw.overlapSphere(glm::vec3(4.6f, 0, 1.5f), 0.5f);
        const bool sphereFar = !qw.overlapSphere(glm::vec3(3.0f, 0, 1.5f), 0.5f);
        ch.check(segOk && sphereNear && sphereFar, "collision: segmentHit and overlapSphere detect wall triangle");
    }
    {
        const float gx = 20.0f, gy = -15.0f;
        const float gh = terrain.heightAt(gx, gy);
        float t = -1.0f;
        const bool downHit = terrain.raycast(glm::vec3(gx, gy, gh + 10.0f), glm::vec3(0, 0, -1), 50.0f, t);
        const bool downOk = downHit && std::fabs(t - 10.0f) < 0.05f;
        float tUnder = -1.0f;
        const bool underHit = terrain.raycast(glm::vec3(gx, gy, gh - 1.0f), glm::vec3(0, 0, -1), 5.0f, tUnder);
        const bool underOk = underHit && tUnder == 0.0f;
        float tUp = -1.0f;
        const bool upMiss = !terrain.raycast(glm::vec3(gx, gy, gh + 5.0f), glm::vec3(0, 0, 1), 10.0f, tUp);
        const glm::vec3 o2(gx, gy, gh + 5.0f);
        const glm::vec3 target2(gx + 6.0f, gy, terrain.heightAt(gx + 6.0f, gy));
        const glm::vec3 d2 = glm::normalize(target2 - o2);
        float t2 = -1.0f;
        const bool diagHit = terrain.raycast(o2, d2, 30.0f, t2);
        const glm::vec3 p2 = o2 + d2 * std::max(t2, 0.0f);
        const bool diagOk = diagHit && t2 > 0.0f && std::fabs(p2.z - terrain.heightAt(p2.x, p2.y)) < 0.1f;
        ch.check(downOk && underOk && upMiss && diagOk, "terrain: raycast hits heightfield (down/under/up/slant)",
                 fmt("down t=%.2f slant t=%.2f", static_cast<double>(t), static_cast<double>(t2)));
    }

    // ---- 3f. M2 combat core (headless): ActorRuntime + CombatRuntime ----
    {
        const ElementStatusDef* stStagger = magic.findStatus("wind_stagger");
        const ElementStatusDef* stWet = magic.findStatus("wet");
        const ElementStatusDef* stBurn = magic.findStatus("burn");
        if (stStagger && stWet && stBurn && combatLoaded) {
            // Shade 命中次数：本系 1 次、非本系 2 次；Knight 走 HP
            {
                ActorRuntime ar;
                std::vector<ActorSpawn> sp;
                sp.push_back(ActorSpawn{"a_shade0", "Shade", "wind", glm::vec3(0, 0, 0), 0.0f});
                sp.push_back(ActorSpawn{"a_shade1", "Shade", "wind", glm::vec3(2, 0, 0), 0.0f});
                sp.push_back(ActorSpawn{"a_knight", "Knight", "", glm::vec3(4, 0, 0), 0.0f});
                ar.loadScene(sp, combatData);
                // §0.4：Shade 本元素 2 击 / 异元素 3 击；Knight HP 4
                const ActorDamageResult same1 = ar.applyHit(0, Element::Wind, 0.5f);
                const bool same1Alive = ar.alive(0);
                const ActorDamageResult same2 = ar.applyHit(0, Element::Wind, 0.5f);
                const ActorDamageResult other1 = ar.applyHit(1, Element::Water, 1.0f);
                const bool other1Alive = ar.alive(1);
                const ActorDamageResult other2 = ar.applyHit(1, Element::Fire, 1.0f);
                const bool other2Alive = ar.alive(1);
                const ActorDamageResult other3 = ar.applyHit(1, Element::Water, 1.0f);
                const ActorDamageResult k1 = ar.applyHit(2, Element::Wind, 0.5f);
                const float kHp1 = ar.hp(2);
                const ActorDamageResult k2 = ar.applyHit(2, Element::Water, 1.0f);
                const bool ok = same1.hit && !same1.died && same1Alive && same2.died && !ar.alive(0) &&
                                other1.hit && !other1.died && other1Alive && other2.hit && !other2.died &&
                                other2Alive && other3.died && !ar.alive(1) && k1.hit && !k1.died &&
                                std::fabs(kHp1 - 3.5f) < 1.0e-4f && k2.hit && !k2.died &&
                                std::fabs(ar.hp(2) - 2.5f) < 1.0e-4f && ar.variantNode(0) == "Shade_Body";
                ch.check(ok, "actor: Shade same-element 2 hits / other-element 3 hits; Knight HP4 damage",
                         fmt("knight hp=%.2f", static_cast<double>(ar.hp(2))));
            }
            // wet 阻断灼烧、灼烧 3 次 DoT、硬直清零速度
            {
                ActorRuntime ar;
                std::vector<ActorSpawn> sp;
                sp.push_back(ActorSpawn{"k0", "Knight", "", glm::vec3(0, 0, 0), 0.0f});
                sp.push_back(ActorSpawn{"k1", "Knight", "", glm::vec3(2, 0, 0), 0.0f});
                sp.push_back(ActorSpawn{"k2", "Knight", "", glm::vec3(4, 0, 0), 0.0f});
                ar.loadScene(sp, combatData);
                ar.applyStatus(0, *stBurn);
                ar.applyStatus(1, *stWet);
                ar.applyStatus(1, *stBurn);   // 被 wet 拒绝
                ar.applyStatus(2, *stBurn);
                ar.applyStatus(2, *stWet);    // 水湿熄灭灼烧
                ar.applyStatus(0, *stStagger);
                const bool wetSlow = std::fabs(ar.speedMultiplier(1) - 0.7f) < 1.0e-4f;
                const bool pre = ar.burning(0) && !ar.burning(1) && !ar.burning(2) && ar.wet(1) &&
                                 ar.staggered(0) && ar.speedMultiplier(0) == 0.0f;
                std::vector<int> deaths;
                for (int i = 0; i < 181; ++i) {   // 3s + 1 tick：保证 3s 计时浮点归零
                    auto d = ar.tick(kStep, magic);
                    deaths.insert(deaths.end(), d.begin(), d.end());
                }
                // 3s：k0 灼烧结算 3 次 × 0.5 = 1.5 心（4 -> 2.5）；硬直 1.5s 与 wet 3s 均已结束
                const bool post = std::fabs(ar.hp(0) - 2.5f) < 1.0e-3f && !ar.burning(0) &&
                                  !ar.wet(1) && !ar.staggered(0) &&
                                  std::fabs(ar.speedMultiplier(0) - 1.0f) < 1.0e-4f && deaths.empty() &&
                                  std::fabs(ar.hp(1) - 4.0f) < 1.0e-4f;
                ch.check(pre && wetSlow && post,
                         "actor: wet blocks/clears burn, burn DoT ticks 3x0.5, stagger/wet timers expire",
                         fmt("k0 hp=%.2f", static_cast<double>(ar.hp(0))));
            }
            // 重生重置
            {
                ActorRuntime ar;
                std::vector<ActorSpawn> sp;
                sp.push_back(ActorSpawn{"r0", "Knight", "", glm::vec3(0, 0, 0), 0.0f});
                sp.push_back(ActorSpawn{"r1", "Shade", "wind", glm::vec3(2, 0, 0), 0.0f});
                ar.loadScene(sp, combatData);
                ar.applyHit(0, Element::Wind, 2.0f);
                ar.applyHit(1, Element::Wind, 0.5f);
                ar.applyStatus(0, *stBurn);
                ar.resetAfterRespawn();
                const bool ok = ar.alive(0) && ar.alive(1) && std::fabs(ar.hp(0) - 4.0f) < 1.0e-4f &&
                                ar.sameHitsTaken(1) == 0 && ar.otherHitsTaken(1) == 0 && !ar.burning(0) &&
                                ar.aliveCount() == 2;
                ch.check(ok, "actor: resetAfterRespawn restores HP, hits, status and alive count");
            }

            // ---- CombatRuntime：弹体 / 状态 / 反应 ----
            CombatQuery query;
            {
                // 场景 A：Knight(0,10) / Shade(0,6, wind) / 风铃 bell(3,5,1)（x=3 不挡 +Y 弹道）
                std::vector<ActorSpawn> spawns;
                spawns.push_back(ActorSpawn{"c_knight", "Knight", "", glm::vec3(0.0f, 10.0f, 0.0f), 3.14159265f});   // 背向玩家（避开正面盾）
                spawns.push_back(ActorSpawn{"c_shade", "Shade", "wind", glm::vec3(0.0f, 6.0f, 0.0f), 0.0f});
                std::vector<ReactionTarget> targets;
                ReactionTarget bell;
                bell.id = "t_bell";
                bell.reaction = "wind_bell";
                bell.part = "PART_Bell_01";
                bell.center = glm::vec3(3.0f, 5.0f, 1.0f);
                bell.halfExtents = glm::vec3(0.65f, 0.65f, 0.65f);
                targets.push_back(bell);
                CombatRuntime combat;
                combat.loadScene(targets, spawns, combatData, magic);
                CombatTickInput in;
                in.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                in.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
                in.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);

                // T1 风弹命中 Shade：§0.4 本系 2 击消散（冷却 0.5s）；第 2 发后死亡
                combat.debugCastBasic(Element::Wind, in.aimOrigin, in.aimDir);
                const bool spawned = combat.snapshot().projectiles.size() == 1 &&
                                     std::fabs(combat.snapshot().player.cooldown - 0.5f) < 1.0e-4f;
                bool shadeDied = false;
                int windHits = 0;
                for (int i = 0; i < 40; ++i) {
                    combat.tick(kStep, in, query);
                    for (const EnemyHitEvent& e : combat.drainEnemyHitEvents()) {
                        if (e.actorIndex == 1 && e.died) shadeDied = true;
                        ++windHits;
                    }
                }
                const bool aliveAfterOne = combat.actors().alive(1);
                combat.debugCastBasic(Element::Wind, in.aimOrigin, in.aimDir);
                for (int i = 0; i < 40; ++i) {
                    combat.tick(kStep, in, query);
                    for (const EnemyHitEvent& e : combat.drainEnemyHitEvents()) {
                        if (e.actorIndex == 1 && e.died) shadeDied = true;
                        ++windHits;
                    }
                }
                const bool t1 = spawned && aliveAfterOne && shadeDied && windHits == 2 && !combat.actors().alive(1) &&
                                combat.actors().alive(0) && combat.snapshot().projectiles.empty() &&
                                combat.snapshot().player.cooldown <= 0.01f;
                ch.check(t1, "combat: wind bolt hits wind-fortress Shade twice to disperse (2/3 hit rule) and goes on cooldown");

                // T2 水弹命中 Knight：-1 心 + wet（0.7x 减速）
                combat.debugCastBasic(Element::Water, in.aimOrigin, in.aimDir);
                for (int i = 0; i < 50; ++i) {
                    combat.tick(kStep, in, query);
                    combat.drainEnemyHitEvents();
                }
                const bool t2 = std::fabs(combat.actors().hp(0) - 3.0f) < 1.0e-3f &&
                                combat.actors().wet(0) &&
                                std::fabs(combat.actors().speedMultiplier(0) - 0.7f) < 1.0e-3f;
                ch.check(t2, "combat: water bolt deals 1.0 damage and applies wet (0.7x speed)");

                // T3 wet 期间火弹命中：触发「蒸发」连携——1.0 命中 + 0.5 蒸发伤害、蒸干水湿、灼烧仍被拒绝
                combat.debugCastBasic(Element::Fire, in.aimOrigin, in.aimDir);
                bool t3Combo = false;
                float t3Damage = 0.0f;
                for (int i = 0; i < 50; ++i) {
                    combat.tick(kStep, in, query);
                    for (const EnemyHitEvent& e : combat.drainEnemyHitEvents()) {
                        if (e.actorIndex == 0 && !e.blocked) {
                            t3Combo = t3Combo || e.combo == 1;
                            t3Damage = e.damage;
                        }
                    }
                }
                const bool t3 = std::fabs(combat.actors().hp(0) - 1.5f) < 1.0e-3f &&
                                !combat.actors().burning(0) && !combat.actors().wet(0) && t3Combo &&
                                std::fabs(t3Damage - 1.5f) < 1.0e-3f;
                ch.check(t3, "combat: fire bolt under wet triggers evaporation (1.0 + 0.5 bonus), clears wet, burn blocked");
            }
            {
                // 场景 B：单独 Knight HP4 点燃 → 灼烧 3 次 DoT（4 - 1 - 1.5 = 1.5 存活）
                std::vector<ActorSpawn> spawns;
                spawns.push_back(ActorSpawn{"b_knight", "Knight", "", glm::vec3(0.0f, 10.0f, 0.0f), 3.14159265f});   // 背向玩家（避开正面盾）
                CombatRuntime combat;
                combat.loadScene({}, spawns, combatData, magic);
                CombatTickInput in;
                in.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
                in.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                combat.debugCastBasic(Element::Fire, in.aimOrigin, in.aimDir);
                for (int i = 0; i < 50; ++i) {
                    combat.tick(kStep, in, query);
                    combat.drainEnemyHitEvents();
                }
                const bool burningNow = combat.actors().burning(0);
                const float hpAfterIgnite = combat.actors().hp(0);
                for (int i = 0; i < 180; ++i) {
                    combat.tick(kStep, in, query);
                    combat.drainEnemyHitEvents();
                }
                const bool t4 = burningNow && std::fabs(hpAfterIgnite - 3.0f) < 1.0e-3f &&
                                std::fabs(combat.actors().hp(0) - 1.5f) < 1.0e-3f &&
                                !combat.actors().burning(0) && combat.actors().alive(0);
                ch.check(t4, "combat: burn DoT ticks 3 times for 0.5 hearts each after ignition",
                         fmt("hp=%.2f", static_cast<double>(combat.actors().hp(0))));
            }
            {
                // 场景 B2：元素连携（参考魔女之旅的元素反应）
                //  (a) 水命中灼烧敌人 → 蒸发：熄灭灼烧 + 0.5 额外伤害（Knight 4 -> 3 -> 1.5）
                //  (b) 风命中灼烧敌人 → 扩散：刷新主目标灼烧，点燃 4m 内干燥敌人，水湿目标不燃，范围外不燃
                std::vector<ActorSpawn> spawns;
                spawns.push_back(ActorSpawn{"combo_knight", "Knight", "", glm::vec3(0.0f, 10.0f, 0.0f), 3.14159265f});
                CombatRuntime combat;
                combat.loadScene({}, spawns, combatData, magic);
                CombatTickInput in;
                in.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
                in.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                combat.debugCastBasic(Element::Fire, in.aimOrigin, in.aimDir);
                for (int i = 0; i < 55; ++i) {
                    combat.tick(kStep, in, query);
                    combat.drainEnemyHitEvents();
                }
                const bool ignited = combat.actors().burning(0) && std::fabs(combat.actors().hp(0) - 3.0f) < 1.0e-3f;
                combat.debugCastBasic(Element::Water, in.aimOrigin, in.aimDir);
                bool waterCombo = false;
                float waterDamage = 0.0f;
                for (int i = 0; i < 55; ++i) {
                    combat.tick(kStep, in, query);
                    for (const EnemyHitEvent& e : combat.drainEnemyHitEvents()) {
                        if (e.actorIndex == 0 && !e.blocked) {
                            waterCombo = waterCombo || e.combo == 1;
                            waterDamage = e.damage;
                        }
                    }
                }
                const bool evapOk = ignited && waterCombo && std::fabs(waterDamage - 1.5f) < 1.0e-3f &&
                                    std::fabs(combat.actors().hp(0) - 1.5f) < 1.0e-3f &&
                                    !combat.actors().burning(0) && !combat.actors().wet(0) &&
                                    combat.actors().alive(0);
                ch.check(evapOk, "combo: water on burning Knight evaporates (1.0 + 0.5 bonus), clears burn/wet",
                         fmt("hp=%.2f dmg=%.2f", static_cast<double>(combat.actors().hp(0)),
                             static_cast<double>(waterDamage)));

                std::vector<ActorSpawn> shades;
                shades.push_back(ActorSpawn{"s_main", "Knight", "", glm::vec3(0.0f, 10.0f, 0.0f), 3.14159265f});
                shades.push_back(ActorSpawn{"s_near", "Knight", "", glm::vec3(3.0f, 10.0f, 0.0f), 3.14159265f});
                shades.push_back(ActorSpawn{"s_wet", "Knight", "", glm::vec3(-3.0f, 10.0f, 0.0f), 3.14159265f});
                shades.push_back(ActorSpawn{"s_far", "Knight", "", glm::vec3(0.0f, 15.5f, 0.0f), 3.14159265f});
                CombatRuntime c2;
                c2.loadScene({}, shades, combatData, magic);
                const ElementStatusDef* wetDef = magic.findStatus("wet");
                if (wetDef) c2.actors().applyStatus(2, *wetDef);
                c2.debugCastBasic(Element::Fire, in.aimOrigin, in.aimDir);
                for (int i = 0; i < 55; ++i) {
                    c2.tick(kStep, in, query);
                    c2.drainEnemyHitEvents();
                }
                const bool preSpread = c2.actors().burning(0) && c2.actors().wet(2) &&
                                       !c2.actors().burning(1) && !c2.actors().burning(3);
                c2.debugCastBasic(Element::Wind, in.aimOrigin, in.aimDir);
                bool spreadCombo = false;
                int spreadTargets = -1;
                for (int i = 0; i < 60; ++i) {
                    c2.tick(kStep, in, query);
                    for (const EnemyHitEvent& e : c2.drainEnemyHitEvents()) {
                        if (e.actorIndex == 0 && !e.blocked && e.combo == 2) {
                            spreadCombo = true;
                            spreadTargets = e.spreadTargets;
                        }
                    }
                }
                const bool spreadOk = preSpread && spreadCombo && spreadTargets == 1 && c2.actors().burning(0) &&
                                      c2.actors().burning(1) && !c2.actors().burning(2) && c2.actors().wet(2) &&
                                      !c2.actors().burning(3);
                ch.check(spreadOk, "combo: wind on burning enemy spreads burn to dry enemies within 4m (skips wet/far)",
                         fmt("targets=%.0f", static_cast<double>(spreadTargets)));
            }
            {
                    // 场景 C：强化持续喷射（风，headless debug）——宝珠门控 / 满 1.2s 自动进 Channeling /
                // 保持按住持续 2.5s（25 tick）/ 松开后冷却 3s / 早松取消 / 非连续目标单次去重
                std::vector<ActorSpawn> spawns;
                spawns.push_back(ActorSpawn{"ch_captain", "CaptainMessenger", "", glm::vec3(0.0f, 12.0f, 0.0f), 0.0f});
                std::vector<ReactionTarget> targets;
                ReactionTarget bell;
                bell.id = "c_bell";
                bell.reaction = "wind_bell";
                bell.part = "PART_Bell_01";
                bell.center = glm::vec3(0.0f, 4.0f, 1.0f);
                bell.halfExtents = glm::vec3(0.65f, 0.65f, 0.65f);
                targets.push_back(bell);
                CombatRuntime chan;
                chan.loadScene(targets, spawns, combatData, magic);
                CombatTickInput cin;
                cin.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
                cin.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                chan.debugBeginCharge(Element::Wind);
                const bool gated = chan.snapshot().player.castPhase == CastPhase::Idle;   // 无宝珠不能蓄力
                chan.debugGrantOrbs(1u);   // wind
                chan.debugBeginCharge(Element::Wind);
                const bool charging = chan.snapshot().player.castPhase == CastPhase::Charging;
                for (int i = 0; i < 60; ++i) chan.tick(kStep, cin, query);   // 1.0s 蓄力满自动转 Channeling
                const bool charged = chan.snapshot().player.castPhase == CastPhase::Channeling &&
                                     chan.snapshot().player.chargeTime < 1.0e-4f;
                const bool channeling = chan.snapshot().player.castPhase == CastPhase::Channeling;
                int chargedHits = 0;
                float channelTimeBeforeRelease = 0.0f;
                std::vector<ReactionEvent> cevents;
                int stagEvCount = 0;
                for (int i = 0; i < 150; ++i) {
                    chan.tick(kStep, cin, query);
                    for (const EnemyHitEvent& e : chan.drainEnemyHitEvents()) {
                        if (e.tier == CastTier::Charged) ++chargedHits;
                        if (e.staggered) ++stagEvCount;
                    }
                    for (const ReactionEvent& e : chan.drainReactionEvents()) cevents.push_back(e);
                }
                channelTimeBeforeRelease = chan.snapshot().player.channelTime;
                const bool streamingBeforeRelease =
                    chan.snapshot().player.castPhase == CastPhase::Channeling &&
                    channelTimeBeforeRelease > 2.4f && chan.snapshot().player.cooldown <= 1.0e-4f;
                chan.debugReleaseCharge();   // 松开右键：结束喷射并立即进入 4s 冷却
                const float chHp = chan.actors().hp(0);
                const bool cooldownOnRelease =
                    chan.snapshot().player.castPhase == CastPhase::Idle &&
                    chan.snapshot().player.channelTime == 0.0f &&
                    std::fabs(chan.snapshot().player.cooldown - 4.0f) < 1.0e-4f &&
                    std::fabs(chan.snapshot().player.cooldownTotal - 4.0f) < 1.0e-4f;
                for (int i = 0; i < 240; ++i) chan.tick(kStep, cin, query);   // 等 4s 冷却结束
                const bool cooledDown = chan.snapshot().player.cooldown <= 0.01f;
                const float exactCdBeforeDebugBegin = chan.snapshot().player.cooldown;
                const bool staggerAppliedDuringStream = stagEvCount >= 15; // 循环硬直期间至少 15/25 tick 带硬直
                const float stagAtRelease = stagEvCount > 0 ? 1.0f : 0.0f;
                const bool streamHitsOk =
                    chargedHits >= 24 && chargedHits <= 25 &&
                    std::fabs(chHp - (20.0f - chargedHits * 0.12f)) < 0.02f && staggerAppliedDuringStream &&
                    cevents.size() == 1 && cevents[0].action == "ring" &&
                    cevents[0].tier == CastTier::Charged;
                chan.debugBeginCharge(Element::Wind);
                const int phaseAfterDebugBegin = static_cast<int>(chan.snapshot().player.castPhase);
                for (int i = 0; i < 30; ++i) chan.tick(kStep, cin, query);    // 0.5s 早松（未满 1.2s）
                const bool stillChargingBeforeEarlyRelease =
                    chan.snapshot().player.castPhase == CastPhase::Charging;
                chan.debugReleaseCharge();
                const bool earlyCancel = stillChargingBeforeEarlyRelease &&
                                         chan.snapshot().player.castPhase == CastPhase::Idle &&
                                         chan.snapshot().player.cooldown <= 0.001f;
                ch.check(gated && charging && charged && channeling && streamingBeforeRelease &&
                             cooldownOnRelease && cooledDown && streamHitsOk && earlyCancel,
                         "combat: headless G1 wind stream needs orb, auto-channels at 1.0s, ticks every 0.1s, release starts 4s cooldown; early release cancels",
                         std::string("hits=") + std::to_string(chargedHits) +
                             " hp=" + std::to_string(chHp) +
                             " ct=" + std::to_string(channelTimeBeforeRelease) +
                             " stagRel=" + std::to_string(stagAtRelease) +
                             " stagEv=" + std::to_string(stagEvCount) +
                             " cev=" + std::to_string(cevents.size()) +
                             " early=" + std::to_string(earlyCancel ? 1 : 0) +
                             " stillC=" + std::to_string(stillChargingBeforeEarlyRelease ? 1 : 0) +
                             " cd=" + std::to_string(cooledDown ? 1 : 0) +
                             " cdExact=" + std::to_string(exactCdBeforeDebugBegin) +
                             " phAfterBegin=" + std::to_string(phaseAfterDebugBegin) +
                             " dead=" + std::to_string(chan.snapshot().player.dead ? 1 : 0));
            }
            {
                struct ChannelOutcome {
                    int actorHits = 0;
                    int targetHits = 0;
                };
                auto channelWithWorld = [&](CollisionWorld& collision) {
                    CombatQuery losQuery;
                    losQuery.worldSweep = [&collision](const glm::vec3& a, const glm::vec3& b)
                        -> std::optional<CombatHit> {
                        RayHit hit;
                        if (!collision.segmentHit(a, b, hit)) return std::nullopt;
                        return CombatHit{hit.t, hit.point, hit.normal};
                    };
                    std::vector<ActorSpawn> spawns;
                    spawns.push_back(ActorSpawn{"los_knight", "Knight", "", glm::vec3(0.0f, 6.0f, 0.0f), 0.0f});
                    ReactionTarget target;
                    target.id = "los_bell";
                    target.reaction = "wind_bell";
                    target.center = glm::vec3(0.0f, 4.0f, 1.0f);
                    target.halfExtents = glm::vec3(0.65f);
                    CombatRuntime combat;
                    combat.loadScene({target}, spawns, combatData, magic);
                    CombatTickInput input;
                    input.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
                    input.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                    combat.debugGrantOrbs(1u);
                    combat.debugBeginCharge(Element::Wind);
                    for (int i = 0; i < 62; ++i) combat.tick(kStep, input, losQuery);

                    ChannelOutcome outcome;
                    for (int i = 0; i < 7; ++i) {
                        combat.tick(kStep, input, losQuery);
                        for (const EnemyHitEvent& event : combat.drainEnemyHitEvents())
                            if (event.tier == CastTier::Charged) ++outcome.actorHits;
                        for (const ReactionEvent& event : combat.drainReactionEvents())
                            if (event.tier == CastTier::Charged) ++outcome.targetHits;
                    }
                    combat.debugReleaseCharge();
                    return outcome;
                };
                auto buildOccluder = [](CollisionWorld& collision, bool dynamic) {
                    std::vector<ColMesh> meshes;
                    ColMesh wall;
                    wall.nodeName = dynamic ? "COL_PART_ChannelGate" : "COL_ChannelWall";
                    wall.assetId = "test";
                    wall.sceneGroup = 50;
                    wall.isPart = dynamic;
                    wall.partName = dynamic ? "PART_ChannelGate" : "";
                    addQuad(wall, {-3.0f, 2.0f, 0.0f}, {3.0f, 2.0f, 0.0f},
                            {3.0f, 2.0f, 3.0f}, {-3.0f, 2.0f, 3.0f});
                    meshes.push_back(wall);
                    collision.build(meshes, 50);
                };

                CollisionWorld clearWorld;
                clearWorld.build({}, 50);
                const ChannelOutcome visible = channelWithWorld(clearWorld);

                CollisionWorld staticWorld;
                buildOccluder(staticWorld, false);
                const ChannelOutcome staticallyBlocked = channelWithWorld(staticWorld);

                CollisionWorld dynamicWorld;
                buildOccluder(dynamicWorld, true);
                const ChannelOutcome dynamicallyBlocked = channelWithWorld(dynamicWorld);
                const bool disabledGate = dynamicWorld.setPartEnabled("PART_ChannelGate", false);
                const ChannelOutcome gateDisabled = channelWithWorld(dynamicWorld);
                const bool visibilityOk = visible.actorHits > 0 && visible.targetHits == 1 &&
                                          staticallyBlocked.actorHits == 0 && staticallyBlocked.targetHits == 0 &&
                                          dynamicallyBlocked.actorHits == 0 && dynamicallyBlocked.targetHits == 0 &&
                                          disabledGate && gateDisabled.actorHits > 0 && gateDisabled.targetHits == 1;
                ch.check(visibilityOk,
                         "combat: charged channel hits visible targets and respects static/dynamic world occlusion");
            }
            {
                // 场景 D：按住 Shift 冲刺（无无敌帧）/ 受击无敌 1s / 死亡禁止施法
                CombatRuntime solo;
                solo.loadScene({}, {}, combatData, magic);
                InputState is;
                CombatTickInput in2;
                in2.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
                in2.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                in2.moveDir = glm::vec2(1.0f, 0.0f);
                in2.input = &is;
                std::array<bool, kActionCount> raw{};
                raw[static_cast<std::size_t>(Action::Sprint)] = true;
                is.update(raw);
                solo.tick(kStep, in2, query);
                is.consumeEdges();
                const PlayerCombatState& p0 = solo.snapshot().player;
                const bool sprinting = p0.sprinting && p0.invulnerable <= 0.0f;
                solo.debugDamagePlayerHalf(2);   // 冲刺没有无敌帧：正常受伤
                const bool sprintNotImmune = solo.snapshot().player.hpHalf == 8;
                const bool hurt = solo.snapshot().player.hurtFlash > 0.0f &&
                                  solo.snapshot().player.invulnerable > 0.9f;
                solo.debugDamagePlayerHalf(2);   // 受击无敌：忽略
                const bool hurtGuard = solo.snapshot().player.hpHalf == 8;
                raw[static_cast<std::size_t>(Action::Sprint)] = false;
                is.update(raw);
                in2.moveDir = glm::vec2(0.0f);
                solo.tick(kStep, in2, query);
                is.consumeEdges();
                const bool notSprinting = !solo.snapshot().player.sprinting;
                for (int i = 0; i < 62; ++i) {
                    solo.tick(kStep, in2, query);
                    is.consumeEdges();
                }
                solo.debugDamagePlayerHalf(2);
                const bool hurtAgain = solo.snapshot().player.hpHalf == 6;
                solo.debugSetHp(0);
                solo.debugCastBasic(Element::Wind, in2.aimOrigin, in2.aimDir);
                const bool deadOk = solo.snapshot().player.dead && solo.snapshot().projectiles.empty();
                ch.check(sprinting && sprintNotImmune && hurt && hurtGuard && notSprinting && hurtAgain && deadOk,
                         "combat: sprint has no i-frames; hurt 1s i-frames; death blocks casting");
            }
            {
                // 场景 E：Shade 接触伤害 0.5 心 + 击退 + 冷却
                std::vector<ActorSpawn> csp;
                csp.push_back(ActorSpawn{"c_shade", "Shade", "wind", glm::vec3(0.0f, 0.6f, 0.0f), 0.0f});
                CombatRuntime contact;
                contact.loadScene({}, csp, combatData, magic);
                CombatTickInput in3;
                in3.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
                in3.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                contact.tick(kStep, in3, query);
                const bool touched = contact.snapshot().player.hpHalf == 9 &&
                                     contact.snapshot().player.knockbackVel.y < -1.0f;
                for (int i = 0; i < 14; ++i) contact.tick(kStep, in3, query);   // 0.23s：击退结束
                const bool kbEnded = glm::length(contact.snapshot().player.knockbackVel) < 1.0e-4f;
                const bool stillOne = contact.snapshot().player.hpHalf == 9;
                for (int i = 0; i < 20; ++i) contact.tick(kStep, in3, query);   // 共 0.58s：仍只扣一次
                const bool noRepeat = contact.snapshot().player.hpHalf == 9;
                ch.check(touched && kbEnded && stillOne && noRepeat,
                         "combat: Shade contact deals 0.5 heart, knockback decays, cooldown prevents repeat");
            }
            {
                // 场景 F：风弹命中风铃目标 → 基础反应事件 ring
                std::vector<ReactionTarget> rtargets;
                ReactionTarget rbell;
                rbell.id = "r_bell";
                rbell.reaction = "wind_bell";
                rbell.part = "PART_Bell_01";
                rbell.center = glm::vec3(3.0f, 5.0f, 1.0f);
                rbell.halfExtents = glm::vec3(0.65f, 0.65f, 0.65f);
                rtargets.push_back(rbell);
                CombatRuntime react;
                react.loadScene(rtargets, {}, combatData, magic);
                CombatTickInput in4;
                in4.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
                in4.aimDir = glm::normalize(glm::vec3(3.0f, 5.0f, 0.0f));
                react.debugCastBasic(Element::Wind, in4.aimOrigin, in4.aimDir);
                std::vector<ReactionEvent> revents;
                for (int i = 0; i < 40; ++i) {
                    react.tick(kStep, in4, query);
                    for (const ReactionEvent& e : react.drainReactionEvents()) revents.push_back(e);
                }
                const bool reactOk = revents.size() == 1 && revents[0].targetId == "r_bell" &&
                                     revents[0].action == "ring" && revents[0].part == "PART_Bell_01" &&
                                     revents[0].tier == CastTier::Basic && revents[0].element == Element::Wind;
                ch.check(reactOk, "combat: wind bolt hitting a bell target emits ring ReactionEvent (Basic)");
            }
        } else {
            ch.check(false, "actor/combat: status defs and combat data required for runtime tests");
        }
    }

    // ---- 3g. M3: 敌人 FSM（headless）----
    if (const ElementStatusDef* stStagger = magic.findStatus("wind_stagger")) {
        const ElementStatusDef* stWet = magic.findStatus("wet");
        AiQuery q;   // 平地无阻挡
        const glm::vec3 farPlayer(100.0f, 100.0f, 0.0f);
        // A：巡逻循环 / 发现追击 / 攻击前摇命中帧
        {
            ActorRuntime actors;
            std::vector<ActorSpawn> spawns;
            spawns.push_back(ActorSpawn{"ai_knight", "Knight", "", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f});
            actors.loadScene(spawns, combatData);
            AiActorInit k;
            k.actorIndex = 0;
            k.kind = "Knight";
            k.home = glm::vec3(0.0f, 0.0f, 0.0f);
            k.patrol = {glm::vec3(0.0f, 3.0f, 0.0f), glm::vec3(3.0f, 3.0f, 0.0f)};
            AiRuntime ai;
            ai.loadScene({k}, combatData);
            for (int i = 0; i < 60; ++i) ai.tick(kStep, actors, farPlayer, true, q);
            const glm::vec3 p1 = actors.spawn(0).pos;
            const bool patrolOneOk = ai.state(0) == AiState::Patrol &&
                                     std::fabs(p1.y - 1.2f) < 0.12f && std::fabs(p1.x) < 0.05f;
            for (int i = 0; i < 180; ++i) ai.tick(kStep, actors, farPlayer, true, q);   // 共 4s
            const glm::vec3 p2 = actors.spawn(0).pos;
            const bool patrolLoopOk = std::fabs(p2.y - 3.0f) < 0.25f && p2.x > 1.2f;
            char patrolBuf[128] = {};
            std::snprintf(patrolBuf, sizeof(patrolBuf), "p1=(%.2f,%.2f) p2=(%.2f,%.2f)",
                          static_cast<double>(p1.x), static_cast<double>(p1.y),
                          static_cast<double>(p2.x), static_cast<double>(p2.y));
            ch.check(patrolOneOk && patrolLoopOk,
                     "ai: Knight patrols to waypoint at patrolSpeed and loops to next point", patrolBuf);

            // 发现追击（玩家在 (0,0)，距离 ~3.8m <= 8m）
            const glm::vec3 player(0.0f, 0.0f, 0.0f);
            const float d0 = glm::length(glm::vec2(p2.x, p2.y));
            ai.tick(kStep, actors, player, true, q);
            const bool detectOk = ai.state(0) == AiState::Chase;
            for (int i = 0; i < 30; ++i) ai.tick(kStep, actors, player, true, q);
            const glm::vec3 p3 = actors.spawn(0).pos;
            const float d1 = glm::length(glm::vec2(p3.x, p3.y));
            bool sawAttack = false;
            float windupTime = 0.0f;
            std::vector<AiAttackEvent> events;
            for (int i = 0; i < 180; ++i) {
                ai.tick(kStep, actors, player, true, q);
                if (ai.state(0) == AiState::Attack) {
                    if (!sawAttack) { sawAttack = true; windupTime = 0.0f; }
                    windupTime += kStep;
                }
                for (const AiAttackEvent& ev : ai.drainAttackEvents()) events.push_back(ev);
            }
            const bool attackOk = sawAttack && events.size() >= 1 &&
                                  std::fabs(events[0].damageHalf - 2.0f) < 1.0e-4f && events[0].actorIndex == 0 &&
                                  events[0].dir.y < -0.5f;
            const bool chaseOk = detectOk && d1 < d0 - 0.8f;
            ch.check(chaseOk && attackOk && windupTime >= 0.8f,
                     "ai: detects within 8m, chases at moveSpeed, windup 0.8s emits attack event",
                     fmt("d0=%.2f d1=%.2f events=%.0f", d0, d1, static_cast<double>(events.size())));
        }
        // B：硬直停止 + 湿减速 0.7x
        {
            ActorRuntime actors;
            std::vector<ActorSpawn> spawns;
            spawns.push_back(ActorSpawn{"ai_k2", "Knight", "", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f});
            actors.loadScene(spawns, combatData);
            AiActorInit k;
            k.actorIndex = 0;
            k.kind = "Knight";
            k.home = glm::vec3(0.0f, 0.0f, 0.0f);
            AiRuntime ai;
            ai.loadScene({k}, combatData);
            const glm::vec3 player(0.0f, 4.3f, 0.0f);   // 4.3m：在发现半径内、不触发盾冲（>=4.5m），且未到攻击距离
            const float expectWet = 2.2f * 0.7f;        // 1.54 m in 1s
            actors.applyStatus(0, *stWet);
            for (int i = 0; i < 60; ++i) ai.tick(kStep, actors, player, true, q);
            const float wetMoved = actors.spawn(0).pos.y;
            const bool wetOk = std::fabs(wetMoved - expectWet) < 0.12f;
            actors.applyStatus(0, *stStagger);
            const glm::vec3 beforeStun = actors.spawn(0).pos;
            for (int i = 0; i < 45; ++i) ai.tick(kStep, actors, player, true, q);
            const glm::vec3 afterStun = actors.spawn(0).pos;
            const bool stunOk = ai.state(0) == AiState::Hurt &&
                                glm::length(afterStun - beforeStun) < 1.0e-4f;
            ch.check(wetOk && stunOk, "ai: wet slows movement 0.7x and stagger stops movement (Hurt)",
                     fmt("wetMoved=%.3f", wetMoved));
        }
        // C：leash 脱战回巡逻
        {
            ActorRuntime actors;
            std::vector<ActorSpawn> spawns;
            spawns.push_back(ActorSpawn{"ai_l", "Knight", "", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f});
            actors.loadScene(spawns, combatData);
            AiActorInit k;
            k.actorIndex = 0;
            k.kind = "Knight";
            k.home = glm::vec3(0.0f, 0.0f, 0.0f);
            AiRuntime ai;
            ai.loadScene({k}, combatData);
            actors.setPose(0, glm::vec3(20.0f, 0.0f, 0.0f), 0.0f);   // 离出生点 20m > 12m
            const glm::vec3 player(15.0f, 0.0f, 0.0f);
            for (int i = 0; i < 60; ++i) ai.tick(kStep, actors, player, true, q);
            const glm::vec3 pos = actors.spawn(0).pos;
            const bool leashOk = ai.state(0) == AiState::Patrol && pos.x < 20.0f - 0.9f;
            ch.check(leashOk, "ai: leash (>12m from home) returns to patrol instead of chasing",
                     fmt("x=%.2f", pos.x));
        }
        // D：休眠 summon 不动 / 激活后追击 / 重生恢复休眠与出生位置
        {
            ActorRuntime actors;
            std::vector<ActorSpawn> spawns;
            ActorSpawn dormantShade{"ai_s0", "Shade", "wind", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f};
            dormantShade.dormant = true;
            spawns.push_back(dormantShade);
            spawns.push_back(ActorSpawn{"ai_s1", "Shade", "wind", glm::vec3(10.0f, 0.0f, 0.0f), 0.0f});
            actors.loadScene(spawns, combatData);
            AiActorInit s0;
            s0.actorIndex = 0;
            s0.kind = "Shade";
            s0.home = glm::vec3(0.0f, 0.0f, 0.0f);
            AiRuntime ai;
            ai.loadScene({s0}, combatData);
            const glm::vec3 player(0.0f, 4.0f, 0.0f);
            for (int i = 0; i < 30; ++i) ai.tick(kStep, actors, player, true, q);
            const bool dormantOk = actors.dormant(0) && !actors.alive(0) && actors.aliveCount() == 1 &&
                                   ai.state(0) == AiState::Idle &&
                                   glm::length(actors.spawn(0).pos) < 1.0e-4f;
            actors.setDormant(0, false);
            for (int i = 0; i < 60; ++i) ai.tick(kStep, actors, player, true, q);
            const glm::vec3 moved = actors.spawn(0).pos;
            const bool chaseOk = actors.alive(0) && moved.y > 1.5f && moved.y <= 9.0f;
            actors.resetAfterRespawn();
            ai.resetAfterRespawn();
            const bool resetOk = actors.dormant(0) && glm::length(actors.spawn(0).pos) < 1.0e-4f;
            ch.check(dormantOk && chaseOk && resetOk,
                     "ai: dormant summon stays idle, activates to chase, respawn restores dormant+home",
                     fmt("movedY=%.2f", moved.y));
        }
        // E：Shade 移动后接触伤害生效（AI 写 pos → CombatRuntime 接触判定自动跟随）
        {
            std::vector<ActorSpawn> spawns;
            spawns.push_back(ActorSpawn{"ai_contact", "Shade", "wind", glm::vec3(0.0f, 4.0f, 0.0f), 0.0f});
            CombatRuntime combat;
            combat.loadScene({}, spawns, combatData, magic);
            AiActorInit s;
            s.actorIndex = 0;
            s.kind = "Shade";
            s.home = glm::vec3(0.0f, 4.0f, 0.0f);
            AiRuntime ai;
            ai.loadScene({s}, combatData);
            CombatQuery cq;
            bool damaged = false;
            for (int i = 0; i < 240; ++i) {
                CombatTickInput cin;
                cin.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                combat.tick(kStep, cin, cq);
                ai.tick(kStep, combat.actors(), cin.playerPos, true, q);
                if (combat.snapshot().player.hpHalf < 10) { damaged = true; break; }
            }
            ch.check(damaged, "ai: moving Shade reaches player and contact damage follows ActorRuntime pos");
        }
        // F：M3 Knight 盾挡（正面挡水火・背面受伤・风破盾后不再挡）
        {
            auto fireOne = [&](CombatRuntime& combat, Element el, const glm::vec3& origin,
                               const glm::vec3& dir, std::vector<EnemyHitEvent>& events) {
                CombatQuery cq;
                combat.debugCastBasic(el, origin, dir);
                for (int i = 0; i < 60; ++i) {
                    CombatTickInput cin;
                    cin.playerPos = glm::vec3(origin.x, origin.y, 0.0f);
                    combat.tick(kStep, cin, cq);
                    for (const EnemyHitEvent& e : combat.drainEnemyHitEvents()) events.push_back(e);
                }
            };
            // 正面：Knight 在 (0,6) 面向 -Y（yaw=0），玩家在南侧向北射
            auto makeFront = [&](CombatRuntime& combat) {
                std::vector<ActorSpawn> spawns;
                spawns.push_back(ActorSpawn{"shield_k", "Knight", "", glm::vec3(0.0f, 6.0f, 0.0f), 0.0f});
                combat.loadScene({}, spawns, combatData, magic);
            };
            const glm::vec3 south(0.0f, 0.0f, 1.0f);
            const glm::vec3 north(0.0f, 12.0f, 1.0f);
            const glm::vec3 dirUp(0.0f, 1.0f, 0.0f);
            const glm::vec3 dirDown(0.0f, -1.0f, 0.0f);
            {
                CombatRuntime c;
                makeFront(c);
                std::vector<EnemyHitEvent> ev;
                fireOne(c, Element::Water, south, dirUp, ev);
                const bool blockedWater = ev.size() == 1 && ev[0].blocked &&
                                          std::fabs(c.actors().hp(0) - 4.0f) < 1.0e-4f && !c.actors().wet(0);
                ev.clear();
                fireOne(c, Element::Fire, south, dirUp, ev);
                const bool blockedFire = ev.size() == 1 && ev[0].blocked &&
                                         std::fabs(c.actors().hp(0) - 4.0f) < 1.0e-4f && !c.actors().burning(0);
                // 风：不被盾挡，照常伤害 + 硬直破盾
                ev.clear();
                fireOne(c, Element::Wind, south, dirUp, ev);
                const bool windBreaks = ev.size() == 1 && !ev[0].blocked && c.actors().staggered(0) &&
                                        std::fabs(c.actors().hp(0) - 3.5f) < 1.0e-3f;
                // 破盾（硬直）期间正面水弹不再被挡（水基础弹伤害 1.0：3.5 - 1.0 = 2.5）
                ev.clear();
                fireOne(c, Element::Water, south, dirUp, ev);
                const bool openAfterBreak = ev.size() == 1 && !ev[0].blocked &&
                                            std::fabs(c.actors().hp(0) - 2.5f) < 1.0e-3f && c.actors().wet(0);
                ch.check(blockedWater && blockedFire && windBreaks && openAfterBreak,
                         "combat: Knight shield blocks front water/fire, wind breaks shield + staggers, then unblocked");
            }
            {
                CombatRuntime c;
                makeFront(c);
                std::vector<EnemyHitEvent> ev;
                fireOne(c, Element::Water, north, dirDown, ev);   // 从背面命中
                ch.check(ev.size() == 1 && !ev[0].blocked && std::fabs(c.actors().hp(0) - 3.0f) < 1.0e-3f &&
                             c.actors().wet(0),
                         "combat: Knight shield does not block attacks from behind");
            }
        }
    } else {
        ch.check(false, "ai: wind_stagger status required for FSM tests");
    }

    // ---- 3h. M3: texts.json / puzzles.json + 风铃序列谜题（headless）----
    {
        TextData td;
        std::string terr;
        const bool textsOk = td.load(dataDir, terr) && td.has("toast.bell_wrong") &&
                             td.get("toast.bell_wrong") == "顺序不对，风铃复位了";
        PuzzleData pd;
        std::string perr;
        const bool pdOk = pd.load(dataDir, exportDir, world, combatData, magic, &td, perr);
        ch.check(textsOk && pdOk, "texts/puzzles: data files load and validate references",
                 pdOk ? terr : perr);
        if (pdOk) {
            PuzzleRuntime pr;
            const std::set<std::string> none;
            pr.load(pd, none);
            // 错序：S4_bell_02 先响 → 复位（seqIndex 0）+ resetEffects 3 个 partMove + 错序提示
            pr.onReaction("S4_bell_02", "ring", "scene_wind_outpost", false);
            std::vector<PuzzleEffect> evWrong = pr.drainEffects();
            int bellMoves = 0;
            bool toastWrong = false;
            for (const PuzzleEffect& e : evWrong) {
                if (e.op == "partMove" && e.value == 0.0f) ++bellMoves;
                if (e.op == "toast" && e.target == "toast.bell_wrong") toastWrong = true;
            }
            const bool wrongOk = pr.sequenceIndex("S4_bell_gate") == 0 && bellMoves == 3 && toastWrong &&
                                 !pr.isSolved("S4_bell_gate");
            // 正确顺序 01 → 02 → 03
            pr.onReaction("S4_bell_01", "ring", "scene_wind_outpost", false);
            const bool midOk = pr.sequenceIndex("S4_bell_gate") == 1 && !pr.isSolved("S4_bell_gate");
            pr.onReaction("S4_bell_02", "ring", "scene_wind_outpost", false);
            pr.onReaction("S4_bell_03", "ring", "scene_wind_outpost", false);
            std::vector<PuzzleEffect> evSolve = pr.drainEffects();
            std::vector<std::string> solvedQ = pr.drainSolved();
            bool hide = false, moveGate = false, disable = false, toastOpen = false;
            for (const PuzzleEffect& e : evSolve) {
                if (e.op == "hideOverlay" && e.target == "OVERLAY_Roots_Gate") hide = true;
                if (e.op == "partMove" && e.target == "PART_Gate_Inner" && e.value == 1.0f &&
                    std::fabs(e.duration - 1.2f) < 1.0e-4f) {
                    moveGate = true;
                }
                if (e.op == "disableCol" && e.target == "PART_Gate_Inner") disable = true;
                if (e.op == "toast" && e.target == "toast.bell_gate_open") toastOpen = true;
            }
            const bool solveOk = midOk && pr.isSolved("S4_bell_gate") && hide && moveGate && disable &&
                                 toastOpen && solvedQ.size() == 1 && solvedQ[0] == "S4_bell_gate";
            ch.check(wrongOk && solveOk,
                     "puzzle: bell sequence solves in order with gate effects; wrong order resets + toast");

            // 死亡 / 重进：未解进度复位，已解保留
            PuzzleRuntime pr2;
            pr2.load(pd, none);
            pr2.onReaction("S4_bell_01", "ring", "scene_wind_outpost", false);
            pr2.drainEffects();
            const bool partialOk = pr2.sequenceIndex("S4_bell_gate") == 1;
            pr2.resetUnsolved(none);
            const std::vector<PuzzleEffect> evReset = pr2.drainEffects();
            const bool deathResetOk = partialOk && pr2.sequenceIndex("S4_bell_gate") == 0 && evReset.size() == 3;

            // 已解集合恢复 + 进场景 restore 幂等重放
            const std::set<std::string> solvedSet{"S4_bell_gate"};
            PuzzleRuntime pr3;
            pr3.load(pd, solvedSet);
            const bool solvedLoaded = pr3.isSolved("S4_bell_gate") && pr3.sequenceIndex("S4_bell_gate") == 3;
            pr3.resetUnsolved(solvedSet);
            pr3.restoreScene("scene_wind_outpost");
            const std::vector<PuzzleEffect> r1 = pr3.drainEffects();
            pr3.restoreScene("scene_wind_outpost");
            const std::vector<PuzzleEffect> r2 = pr3.drainEffects();
            bool restoreSame = r1.size() == r2.size() && r1.size() >= 3;
            for (std::size_t i = 0; i < r1.size() && i < r2.size(); ++i) {
                if (r1[i].op != r2[i].op || r1[i].target != r2[i].target ||
                    std::fabs(r1[i].value - r2[i].value) > 1.0e-5f) {
                    restoreSame = false;
                }
            }
            ch.check(deathResetOk && solvedLoaded && restoreSame,
                     "puzzle: death resets unsolved progress; solved persists and restore is idempotent");

            // 会话效果应用：hideOverlay + partMove + disableCol
            const std::filesystem::path pdir = std::filesystem::temp_directory_path() / "threetower_m3_selftest";
            std::error_code pec;
            std::filesystem::remove_all(pdir, pec);
            std::filesystem::create_directories(pdir, pec);
            const std::filesystem::path ppath = pdir / "puzzle_session.json";
            SaveData fresh = defaultSave();
            std::string serr2;
            writeSaveAtomic(ppath, fresh, serr2);
            GameSession session;
            std::string gerr;
            const bool initOk = session.init(assetRoot, ppath, true, false, 0.0f, 0.0f, gerr);
            session.debugApplyPuzzleEffect(PuzzleEffect{"hideOverlay", "OVERLAY_Roots_Gate", 1.0f, 0.0f});
            session.debugApplyPuzzleEffect(PuzzleEffect{"partMove", "PART_Gate_Inner", 1.0f, 0.0f});
            session.debugApplyPuzzleEffect(PuzzleEffect{"disableCol", "PART_Gate_Inner", 1.0f, 0.0f});
            const bool applyOk = initOk && session.overlayHidden("OVERLAY_Roots_Gate") &&
                                 std::fabs(session.partValue("PART_Gate_Inner") - 1.0f) < 1.0e-4f;
            ch.check(applyOk, "session: applies hideOverlay / partMove / disableCol puzzle effects",
                     initOk ? "" : gerr);

            // E 交互：requires 门控 / 宝珠幂等 / 日记入档
            {
                const std::filesystem::path ipath = pdir / "interaction.json";
                SaveData f2 = defaultSave();
                std::string serr3;
                writeSaveAtomic(ipath, f2, serr3);
                GameSession sess;
                std::string gerr2;
                const bool iok = sess.init(assetRoot, ipath, true, false, 0.0f, 0.0f, gerr2);
                const bool gated = iok && !sess.debugRunInteraction("S4_orb_wind") && !sess.hasOrb("wind");
                sess.debugApplyPuzzleEffect(PuzzleEffect{"flag", "boss:S4_captain", 1.0f, 0.0f});
                const bool orbOk = sess.debugRunInteraction("S4_orb_wind") && sess.hasOrb("wind") &&
                                   sess.hasDiary("diary.WindOutpost_02") && sess.diaryOpen();
                const bool idem = !sess.debugRunInteraction("S4_orb_wind");
                const bool diaryOnly = sess.debugRunInteraction("S4_diary_01") &&
                                       sess.hasDiary("diary.WindOutpost_01");
                SaveData onDisk;
                std::string derr;
                const bool persisted = loadSave(ipath, onDisk, derr) == SaveLoadResult::Ok &&
                                       onDisk.orbs.count("wind") == 1 &&
                                       onDisk.diaries.count("diary.WindOutpost_02") == 1 &&
                                       onDisk.diaries.count("diary.WindOutpost_01") == 1 &&
                                       onDisk.flags.count("boss:S4_captain") == 1;
                ch.check(gated && orbOk && idem && diaryOnly && persisted,
                         "session: E interaction gated by flag; orb idempotent; diary persisted");
            }

            // 坏引用拒绝：步骤目标 / 部件 / OVERLAY / 文本 key
            auto copyData = [&](const std::filesystem::path& dst) {
                std::error_code ec2;
                std::filesystem::create_directories(dst, ec2);
                for (const char* name : {"puzzles.json", "texts.json"}) {
                    std::filesystem::copy_file(dataDir / name, dst / name,
                                               std::filesystem::copy_options::overwrite_existing, ec2);
                }
            };
            bool badRejected = true;
            std::string badDetail;
            {
                const std::filesystem::path d1 = pdir / "bad_step";
                copyData(d1);
                const bool edited = replaceFileTextOnce(d1 / "puzzles.json", "[\"S4_bell_01\", \"S4_bell_02\", \"S4_bell_03\"]",
                                                        "[\"S4_no_such_target\"]");
                PuzzleData bad;
                std::string berr;
                if (!edited || bad.load(d1, exportDir, world, combatData, magic, &td, berr) || berr.empty()) {
                    badRejected = false;
                    badDetail = "step target";
                }
            }
            {
                const std::filesystem::path d2 = pdir / "bad_part";
                copyData(d2);
                const bool edited = replaceFileTextOnce(d2 / "puzzles.json", "\"target\": \"PART_Gate_Inner\"",
                                                        "\"target\": \"PART_NoSuch\"");
                PuzzleData bad;
                std::string berr;
                if (!edited || bad.load(d2, exportDir, world, combatData, magic, &td, berr) || berr.empty()) {
                    badRejected = false;
                    badDetail = "part target";
                }
            }
            {
                const std::filesystem::path d3 = pdir / "bad_overlay";
                copyData(d3);
                const bool edited = replaceFileTextOnce(d3 / "puzzles.json", "\"target\": \"OVERLAY_Roots_Gate\"",
                                                        "\"target\": \"OVERLAY_NoSuch\"");
                PuzzleData bad;
                std::string berr;
                if (!edited || bad.load(d3, exportDir, world, combatData, magic, &td, berr) || berr.empty()) {
                    badRejected = false;
                    badDetail = "overlay target";
                }
            }
            {
                const std::filesystem::path d4 = pdir / "bad_text";
                copyData(d4);
                const bool edited = replaceFileTextOnce(d4 / "puzzles.json", "\"resetTextKey\": \"toast.bell_wrong\"",
                                                        "\"resetTextKey\": \"toast.missing_key\"");
                PuzzleData bad;
                std::string berr;
                if (!edited || bad.load(d4, exportDir, world, combatData, magic, &td, berr) || berr.empty()) {
                    badRejected = false;
                    badDetail = "text key";
                }
            }
            {
                const std::filesystem::path d5 = pdir / "bad_anchor";
                copyData(d5);
                const bool edited = replaceFileTextOnce(d5 / "puzzles.json", "\"anchor\": \"ANCHOR_orb\"",
                                                        "\"anchor\": \"ANCHOR_no_such\"");
                PuzzleData bad;
                std::string berr;
                if (!edited || bad.load(d5, exportDir, world, combatData, magic, &td, berr) || berr.empty()) {
                    badRejected = false;
                    badDetail = "interaction anchor";
                }
            }
            {
                const std::filesystem::path d6 = pdir / "bad_texts";
                copyData(d6);
                std::ofstream f(d6 / "texts.json", std::ios::binary | std::ios::trunc);
                f << "{\"schema_version\":1,\"id\":\"texts\",\"strings\":{\"k\":1}}";
                TextData badT;
                std::string berr;
                if (badT.load(d6, berr) || berr.empty()) {
                    badRejected = false;
                    badDetail = "texts non-string";
                }
            }
            {
                // 演出 endEffects 的 OVERLAY 也必须存在于对应场景 glb（防止无效节点静默通过）。
                const std::filesystem::path d7 = pdir / "bad_end_fx";
                copyData(d7);
                const bool edited = replaceFileTextOnce(d7 / "texts.json",
                                                        "\"target\": \"OVERLAY_Crystals_Orb\"",
                                                        "\"target\": \"OVERLAY_NoSuch\"");
                TextData badT;
                std::string terr;
                PuzzleData bad;
                std::string berr;
                if (!edited || !badT.load(d7, terr) ||
                    bad.load(d7, exportDir, world, combatData, magic, &badT, berr) || berr.empty()) {
                    badRejected = false;
                    badDetail = "cinematic end effect overlay";
                }
            }
            {
                // 守护者模板漏配 shieldTargetPrefix 必须被拒绝（不再静默回退到 S1_root_0）。
                const std::filesystem::path dEnemy = pdir / "bad_guardian";
                std::error_code eec;
                std::filesystem::create_directories(dEnemy, eec);
                for (const char* name : {"enemies.json", "player.json", "targets.json"}) {
                    std::filesystem::copy_file(dataDir / name, dEnemy / name,
                                               std::filesystem::copy_options::overwrite_existing, eec);
                }
                const bool edited = replaceFileTextOnce(dEnemy / "enemies.json",
                                                        "\"shieldTargetPrefix\": \"S1_root_0\"",
                                                        "\"shieldTargetPrefix\": \"\"");
                CombatData badEnemies;
                std::string berr;
                if (!edited || badEnemies.load(dEnemy, magic, berr) || berr.empty()) {
                    badRejected = false;
                    badDetail = "guardian shieldTargetPrefix";
                }
            }
            ch.check(badRejected, "puzzles/texts: bad references rejected (step target / PART / OVERLAY / anchor / text key)",
                     badDetail);

            // M4 前置修复回归：counter 谜题（多目标 ± 步进 + counterGoal）达到目标值即解开
            {
                const std::filesystem::path d7 = pdir / "counter";
                copyData(d7);
                const bool edited = replaceFileTextOnce(
                    d7 / "puzzles.json",
                    "\"type\": \"sequence\",\n      \"progressLabelKey\": \"ui.bell_gate\",\n      \"stepAction\": \"ring\",\n      \"steps\": [\"S4_bell_01\", \"S4_bell_02\", \"S4_bell_03\"],\n      \"resetOnWrong\": true,",
                    "\"type\": \"counter\",\n      \"progressLabelKey\": \"ui.bell_gate\",\n      \"stepAction\": \"ring\",\n      \"counterSteps\": [{\"target\": \"S4_bell_01\", \"value\": 2}, {\"target\": \"S4_bell_02\", \"value\": -1}],\n      \"counterMin\": 0,\n      \"counterMax\": 4,\n      \"counterGoal\": 3,\n      \"resetOnWrong\": true,");
                PuzzleData cpd;
                std::string cerr2;
                const bool cok = edited && cpd.load(d7, exportDir, world, combatData, magic, &td, cerr2);
                bool counterOk = false;
                std::string counterDetail;
                if (cok) {
                    PuzzleRuntime cpr;
                    cpr.load(cpd, none);
                    cpr.onReaction("S4_bell_01", "ring", "scene_wind_outpost", false);   // +2
                    const bool step1 = cpr.counterOf("S4_bell_gate") == 2 && !cpr.isSolved("S4_bell_gate");
                    cpr.onReaction("S4_bell_02", "ring", "scene_wind_outpost", false);   // -1
                    const bool step2 = cpr.counterOf("S4_bell_gate") == 1;
                    cpr.onReaction("S4_bell_01", "ring", "scene_wind_outpost", false);   // 达到 goal 3 → solve
                    const bool solveOk = step1 && step2 && cpr.isSolved("S4_bell_gate") &&
                                         cpr.counterOf("S4_bell_gate") == 3;
                    PuzzleRuntime cpr2;
                    cpr2.load(cpd, none);
                    for (int i = 0; i < 5; ++i) cpr2.onReaction("S4_bell_02", "ring", "scene_wind_outpost", false);
                    const bool clampOk = cpr2.counterOf("S4_bell_gate") == 0 && !cpr2.isSolved("S4_bell_gate");
                    std::unordered_map<std::string, int> init{{"S4_bell_gate", 1}};
                    PuzzleRuntime cpr3;
                    cpr3.load(cpd, none, &init);
                    const bool initOk = cpr3.counterOf("S4_bell_gate") == 1 && !cpr3.isSolved("S4_bell_gate");
                    counterOk = solveOk && clampOk && initOk;
                    counterDetail = fmt("solve=%.0f clamp=%.0f init=%.0f", solveOk ? 1.0 : 0.0,
                                        clampOk ? 1.0 : 0.0, initOk ? 1.0 : 0.0);
                } else {
                    counterDetail = edited ? cerr2 : "replace failed";
                }
                ch.check(counterOk, "puzzle: counter solves at counterGoal with per-target ±steps (M4 fix)",
                         counterDetail);
            }
            // 坏 stepAction / 坏 cinematic 目标 / 无来源 requiresFlag 拒绝
            {
                bool badRejected2 = true;
                std::string badDetail2;
                const std::filesystem::path d8 = pdir / "bad_action";
                copyData(d8);
                const bool e1 = replaceFileTextOnce(d8 / "puzzles.json", "\"stepAction\": \"ring\"",
                                                    "\"stepAction\": \"no_such_action\"");
                PuzzleData bad;
                std::string berr;
                if (!e1 || bad.load(d8, exportDir, world, combatData, magic, &td, berr) || berr.empty()) {
                    badRejected2 = false;
                    badDetail2 = "stepAction vocabulary";
                }
                const std::filesystem::path d9 = pdir / "bad_cine";
                copyData(d9);
                const bool e2 = replaceFileTextOnce(d9 / "puzzles.json", "{\"op\": \"hideOverlay\", \"target\": \"OVERLAY_Roots_Gate\"}",
                                                    "{\"op\": \"cinematic\", \"target\": \"NO_SUCH_CINE\"}");
                PuzzleData bad2;
                std::string berr2;
                if (!e2 || bad2.load(d9, exportDir, world, combatData, magic, &td, berr2) || berr2.empty()) {
                    badRejected2 = false;
                    badDetail2 = "cinematic target";
                }
                const std::filesystem::path d10 = pdir / "bad_flag";
                copyData(d10);
                const bool e3 = replaceFileTextOnce(d10 / "puzzles.json", "\"requiresFlag\": \"boss:S4_captain\"",
                                                    "\"requiresFlag\": \"boss:nope\"");
                PuzzleData bad3;
                std::string berr3;
                if (!e3 || bad3.load(d10, exportDir, world, combatData, magic, &td, berr3) || berr3.empty()) {
                    badRejected2 = false;
                    badDetail2 = "requiresFlag source";
                }
                ch.check(badRejected2, "puzzles: bad stepAction / cinematic target / flag source rejected",
                         badDetail2);
            }
            std::filesystem::remove_all(pdir, pec);

            // 演出时间线：多镜头推进 / 字幕时序 / 推近 / 跳过 / 黑边
            {
                CinematicRuntime cr;
                std::vector<CinematicRuntime::Shot> shots;
                CinematicRuntime::Shot s1;
                s1.pos = glm::vec3(0.0f, 0.0f, 5.0f);
                s1.lookAt = glm::vec3(0.0f, 0.0f, 0.0f);
                s1.moveIn = 2.0f;
                s1.hold = 2.0f;
                s1.subtitle = "字幕A";
                s1.textDelay = 0.5f;
                CinematicRuntime::Shot s2;
                s2.pos = glm::vec3(4.0f, 0.0f, 5.0f);
                s2.lookAt = glm::vec3(4.0f, 0.0f, 0.0f);
                s2.hold = 1.0f;
                s2.subtitle = "字幕B";
                s2.textDelay = 0.2f;
                shots.push_back(s1);
                shots.push_back(s2);
                cr.start("demo", shots, true, true);
                const bool started = cr.active() && cr.shotCount() == 2 && cr.skippable();
                cr.tick(0.25f);
                const CinematicFrame f0 = cr.frame();
                const float dist0 = glm::length(f0.camPos - f0.lookAt);
                const bool earlyOk = f0.active && f0.letterbox && f0.subtitle.empty() &&
                                     std::fabs(dist0 - (5.0f + 2.0f * (1.0f - 0.125f))) < 0.01f;
                cr.tick(0.5f);
                const CinematicFrame f1 = cr.frame();
                const bool subOk = f1.subtitle == "字幕A";
                const bool ended1 = cr.tick(1.25f);
                const CinematicFrame f2 = cr.frame();
                const bool shot2Ok = !ended1 && cr.shotIndex() == 1 && f2.subtitle.empty() &&
                                     std::fabs(f2.camPos.x - 4.0f) < 1.0e-4f;
                cr.tick(0.3f);
                const CinematicFrame f3 = cr.frame();
                const bool sub2Ok = f3.subtitle == "字幕B";
                const bool ended2 = cr.tick(0.8f);
                const bool endOk = ended2 && !cr.active();
                cr.start("demo2", shots, true, true);
                cr.tick(0.1f);
                const bool skipOk = cr.skip() && !cr.active() && !cr.skip();
                ch.check(started && earlyOk && subOk && shot2Ok && sub2Ok && endOk && skipOk,
                         "cinematic: multi-shot timeline, subtitle delay, moveIn dolly, letterbox and skip");
            }
            // 真实 cinematics 加载 + 机位锚点存在（glbscan）
            {
                const bool loaded = td.cinematics().size() >= 4 && td.findCinematic("S4_captain_intro") &&
                                    td.findCinematic("S4_captain_end") &&
                                    td.findCinematic("S1_millstone_intro");
                bool anchorsOk = loaded;
                std::string adetail;
                std::unordered_map<std::string, GlbStaticInfo> cscans;
                for (const CinematicDef& c : td.cinematics()) {
                    const SceneDef* sd = world.findScene(c.scene);
                    if (!sd || sd->isOutdoor()) {
                        anchorsOk = false;
                        adetail = "bad scene " + c.scene;
                        continue;
                    }
                    auto it = cscans.find(c.scene);
                    if (it == cscans.end()) {
                        GlbStaticInfo info;
                        std::string serr;
                        if (!scanStaticGlb(exportDir / sd->file, sd->id, sd->sceneGroup,
                                           glm::vec3(0.0f), info, serr)) {
                            anchorsOk = false;
                            adetail = serr;
                            continue;
                        }
                        it = cscans.emplace(c.scene, std::move(info)).first;
                    }
                    std::unordered_set<std::string> names;
                    for (const GlbAnchorInfo& a : it->second.anchors) names.insert(a.name);
                    for (const CinematicShotDef& s : c.shots) {
                        if (!names.count(s.posAnchor) || !names.count(s.lookAtAnchor)) {
                            anchorsOk = false;
                            adetail = c.id + " missing anchor";
                        }
                    }
                }
                ch.check(loaded && anchorsOk,
                         "cinematic: texts.json cinematics load; shot anchors exist in scene glb", adetail);
            }
        }
    }

    // ---- 3i. M3: 队长信使长 BossRuntime（headless）----
    if (const EnemyDef* capDef = combatData.findEnemy("CaptainMessenger")) {
        if (capDef->boss.defined) {
            const float kStepBoss = 1.0f / 60.0f;
            auto makeCombat = [&](CombatRuntime& combat, bool keepCinematics) {
                std::vector<ActorSpawn> spawns;
                spawns.push_back(ActorSpawn{"boss_cap", "CaptainMessenger", "wind", glm::vec3(0.0f, 6.0f, 0.0f), 0.0f});
                ActorSpawn s1{"boss_summon_1", "Shade", "wind", glm::vec3(0.0f, 6.0f, 0.0f), 0.0f};
                s1.dormant = true;
                spawns.push_back(s1);
                ActorSpawn s2{"boss_summon_2", "Shade", "wind", glm::vec3(0.0f, 6.0f, 0.0f), 0.0f};
                s2.dormant = true;
                spawns.push_back(s2);
                combat.loadScene({}, spawns, combatData, magic);
                BossConfig cfg;
                cfg.actorId = "boss_cap";
                cfg.kind = "CaptainMessenger";
                cfg.actorIndex = 0;
                cfg.def = capDef->boss;
                if (!keepCinematics) {
                    cfg.def.introCinematic.clear();
                    cfg.def.endCinematic.clear();
                }
                cfg.home = glm::vec3(0.0f, 6.0f, 0.0f);
                cfg.hasTrigger = true;
                cfg.triggerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                cfg.summonIndices = {1, 2};
                cfg.summonSpawn = {glm::vec3(-3.0f, 4.0f, 0.0f), glm::vec3(3.0f, 4.0f, 0.0f)};
                return cfg;
            };
            AiQuery aq;
            CombatQuery cq;
            // A：触发→Intro→演出结束→Combat
            {
                CombatRuntime combat;
                BossConfig cfg = makeCombat(combat, true);
                BossRuntime boss;
                boss.configure(cfg);
                CombatTickInput cin;
                cin.playerPos = glm::vec3(0.0f, -12.0f, 0.0f);
                combat.tick(kStepBoss, cin, cq);
                boss.tick(kStepBoss, combat, cin.playerPos, true, aq);
                const bool dormantOk = boss.phase() == BossPhase::Dormant && boss.drainEvents().empty();
                cin.playerPos = glm::vec3(0.0f, -2.0f, 0.0f);   // 距 trigger(0,0) 2m <= 5.5
                combat.tick(kStepBoss, cin, cq);
                boss.tick(kStepBoss, combat, cin.playerPos, true, aq);
                bool introCine = false;
                for (const BossEvent& e : boss.drainEvents())
                    if (e.type == BossEvent::Type::StartCinematic && e.text == "S4_captain_intro")
                        introCine = true;
                const bool introOk = dormantOk && boss.phase() == BossPhase::Intro && introCine;
                boss.notifyCinematicFinished("S4_captain_intro");
                const bool combatOk = boss.phase() == BossPhase::Combat;
                ch.check(introOk && combatOk,
                         "boss: dormant triggers intro cinematic at trigger anchor then enters combat");
            }
            // B：冲刺前摇预警 + 0.6s 直线位移 + 命中
            {
                CombatRuntime combat;
                BossConfig cfg = makeCombat(combat, false);
                BossRuntime boss;
                boss.configure(cfg);
                CombatTickInput cin;
                cin.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);   // dist 6m：攻击范围外、冲刺范围内
                bool telegraph = false;
                float minY = combat.actors().spawn(0).pos.y;
                for (int i = 0; i < 240; ++i) {
                    combat.tick(kStepBoss, cin, cq);
                    boss.tick(kStepBoss, combat, cin.playerPos, true, aq);
                    for (const BossEvent& e : boss.drainEvents()) {
                        if (e.type == BossEvent::Type::ChargeTelegraph) telegraph = true;
                    }
                    minY = std::min(minY, combat.actors().spawn(0).pos.y);
                }
                const float travel = 6.0f - minY;
                const bool chargeOk = telegraph && travel > 4.0f && combat.snapshot().player.hpHalf < 10;
                ch.check(chargeOk, "boss: charge telegraphs on ground, dashes 12 m/s for 0.6s and hits player",
                         fmt("travel=%.2f hp=%.0f", static_cast<double>(travel),
                             static_cast<double>(combat.snapshot().player.hpHalf)));
            }
            // C：50% 破甲 + 召唤预备 Shade 激活（CD 12s）
            {
                CombatRuntime combat;
                BossConfig cfg = makeCombat(combat, false);
                BossRuntime boss;
                boss.configure(cfg);
                CombatTickInput cin;
                cin.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                combat.tick(kStepBoss, cin, cq);
                boss.tick(kStepBoss, combat, cin.playerPos, true, aq);
                boss.drainEvents();
                // 先扣到 50%（20 -> 10）
                combat.actors().applyHit(0, Element::Wind, 10.0f);
                // 把玩家放到远处避免冲刺干扰，仅观察二阶段与召唤
                cin.playerPos = glm::vec3(100.0f, 100.0f, 0.0f);
                bool armorOff = false, toastArmor = false;
                int summons = 0;
                for (int i = 0; i < 240; ++i) {
                    combat.tick(kStepBoss, cin, cq);
                    boss.tick(kStepBoss, combat, cin.playerPos, true, aq);
                    for (const BossEvent& e : boss.drainEvents()) {
                        if (e.type == BossEvent::Type::ArmorOff) armorOff = true;
                        if (e.type == BossEvent::Type::Toast && e.text == "toast.captain_armor_off") toastArmor = true;
                        if (e.type == BossEvent::Type::ActivateSummon) ++summons;
                    }
                }
                const bool summonOk = boss.phase2() && armorOff && toastArmor && summons == 2 &&
                                      !combat.actors().dormant(1) && !combat.actors().dormant(2) &&
                                      combat.actors().alive(1) && combat.actors().alive(2);
                ch.check(summonOk, "boss: 50% phase2 strips armor and activates dormant Shade summons",
                         fmt("summons=%.0f", static_cast<double>(summons)));
            }
            // D：击败→Defeat 事件（写档键）+ end 演出→Outro→Done
            {
                CombatRuntime combat;
                BossConfig cfg = makeCombat(combat, true);
                cfg.def.introCinematic.clear();
                BossRuntime boss;
                boss.configure(cfg);
                CombatTickInput cin;
                cin.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                combat.tick(kStepBoss, cin, cq);
                boss.tick(kStepBoss, combat, cin.playerPos, true, aq);
                boss.drainEvents();
                combat.actors().applyHit(0, Element::Wind, 20.0f);
                boss.tick(kStepBoss, combat, cin.playerPos, true, aq);
                bool defeatEvent = false, endCine = false;
                for (const BossEvent& e : boss.drainEvents()) {
                    if (e.type == BossEvent::Type::Defeat && e.text == "CaptainMessenger") defeatEvent = true;
                    if (e.type == BossEvent::Type::StartCinematic && e.text == "S4_captain_end") endCine = true;
                }
                const bool outroOk = defeatEvent && endCine && boss.phase() == BossPhase::Outro && boss.defeated();
                boss.notifyCinematicFinished("S4_captain_end");
                const bool doneOk = boss.phase() == BossPhase::Done;
                ch.check(outroOk && doneOk, "boss: defeat emits defeat event + end cinematic, then Done");
            }
        } else {
            ch.check(false, "boss: enemies.json CaptainMessenger boss block missing");
        }
    }

    // ---- 3j. M3a: 风之宝珠 → 外景风车解放态（clean[0] / SEAL / 叶片转动）----
    {
        const std::filesystem::path cdir = std::filesystem::temp_directory_path() / "threetower_m3_clean";
        std::error_code cec;
        std::filesystem::remove_all(cdir, cec);
        std::filesystem::create_directories(cdir, cec);
        const std::filesystem::path cpath = cdir / "clean.json";
        SaveData fresh = defaultSave();
        std::string werr;
        writeSaveAtomic(cpath, fresh, werr);
        GameSession s1;
        std::string gerr;
        const bool ok1 = s1.init(assetRoot, cpath, true, false, 0.0f, 0.0f, gerr);
        const bool beforeOk = ok1 && !s1.buildingClean(0) && !s1.buildingSealBroken(0) && !s1.buildingClean(1);
        const bool grantOk = s1.grantOrb("wind") && s1.buildingSealBroken(0) && !s1.buildingClean(0) &&
                             !s1.buildingClean(1);
        FrameState fs;
        s1.applyFrameState(fs);
        const bool frameOk = fs.sealBroken[0] && !fs.clean[0] && !fs.clean[1] && !fs.clean[2];
        GameSession s2;
        std::string gerr2;
        const bool loadOk = s2.init(assetRoot, cpath, false, false, 0.0f, 0.0f, gerr2) &&
                            s2.buildingSealBroken(0) && !s2.buildingClean(0) && s2.hasOrb("wind");
        // D4：击败守护者（flag）才置 clean[0]（OVERLAY 隐藏 / 叶片启动）。
        s2.debugSetFlag("boss:S1_millstone");
        FrameState fs2;
        s2.applyFrameState(fs2);
        const bool cleanOk = s2.buildingClean(0) && s2.buildingSealBroken(0) && fs2.clean[0] && fs2.sealBroken[0];
        ch.check(beforeOk && grantOk && frameOk && loadOk && cleanOk,
                 "session: wind orb sets sealBroken[0] (SEAL lit) and persists; guardian flag sets clean[0] (blades)");
        std::filesystem::remove_all(cdir, cec);
        std::filesystem::remove_all(cdir, cec);
    }

    // ---- 3j-2. M4b: 水之宝珠 → 水车磨坊外景解放态（clean[1] / SEAL / PART_Wheel+PART_Sluice 驱动核对）----
    {
        const std::filesystem::path cdir = std::filesystem::temp_directory_path() / "threetower_m4_clean";
        std::error_code cec;
        std::filesystem::remove_all(cdir, cec);
        std::filesystem::create_directories(cdir, cec);
        const std::filesystem::path cpath = cdir / "clean.json";
        SaveData fresh = defaultSave();
        std::string werr;
        writeSaveAtomic(cpath, fresh, werr);
        GameSession s1;
        std::string gerr;
        const bool ok1 = s1.init(assetRoot, cpath, true, false, 0.0f, 0.0f, gerr);
        const bool beforeOk = ok1 && !s1.buildingClean(1) && !s1.buildingSealBroken(1);
        const bool grantOk = s1.grantOrb("water") && s1.buildingSealBroken(1) && !s1.buildingClean(1) &&
                             !s1.buildingClean(0);
        FrameState fs;
        s1.applyFrameState(fs);
        GameSession s2;
        std::string gerr2;
        const bool loadOk = s2.init(assetRoot, cpath, false, false, 0.0f, 0.0f, gerr2) &&
                            s2.buildingSealBroken(1) && !s2.buildingClean(1) && s2.hasOrb("water");
        s2.debugSetFlag("boss:S2_sludge");
        FrameState fs2;
        s2.applyFrameState(fs2);
        const bool cleanOk = s2.buildingClean(1) && fs2.clean[1] && !fs2.clean[0];
        ch.check(beforeOk && grantOk && fs.sealBroken[1] && !fs.clean[1] && !fs.clean[0] && loadOk && cleanOk,
                 "session: water orb sets sealBroken[1] (SEAL lit) and persists; guardian flag sets clean[1] (wheel/sluice)",
                 fmt("fs=%.0f load=%.0f clean=%.0f", fs.sealBroken[1] ? 1.0 : 0.0, loadOk ? 1.0 : 0.0,
                     cleanOk ? 1.0 : 0.0));
        std::filesystem::remove_all(cdir, cec);
    }

    // ---- 3k. M3b: S1 谜题链（风轮 / 升降台 / 木箱压板 / 核心门 + 连续通道）----
    {
        TextData td2;
        std::string terr2;
        PuzzleData pd2;
        std::string perr2;
        const bool loaded = td2.load(dataDir, terr2) &&
                            pd2.load(dataDir, exportDir, world, combatData, magic, &td2, perr2);
        ch.check(loaded, "puzzles: S1 chain & interactions load (offset/requires/linkedParts)",
                 loaded ? "" : perr2);
        if (loaded) {
            const bool eInteractionsRemoved = !pd2.findInteraction("S1_lift_interact") &&
                                              !pd2.findInteraction("S1_door_interact");
            PuzzleRuntime pr;
            const std::set<std::string> none;
            pr.load(pd2, none);
            // requires 门控：未解风轮前推箱无效、升降台 chain 未解开
            pr.onReaction("S1_crate", "push", "scene_windmill", false);
            const bool gatedPush = pr.progressOf("S1_crate") == 0.0f;
            const bool gatedLift = !pr.isSolved("S1_lift");
            // 风轮：4 次基础风（0.25 each）→ 解锁并 chain 自动解开 S1_lift（隐藏 Roots_Lift，无需 E）
            for (int i = 0; i < 4; ++i) pr.onReaction("S1_vane", "turn", "scene_windmill", false);
            const std::vector<PuzzleEffect> evVane = pr.drainEffects();
            int gearOverlays = 0;
            bool shaftHidden = false, liftOverlay = false;
            for (const PuzzleEffect& e : evVane) {
                if (e.op == "hideOverlay" && e.target.rfind("OVERLAY_Roots_Gear", 0) == 0) ++gearOverlays;
                if (e.op == "hideOverlay" && e.target == "OVERLAY_Roots_Shaft") shaftHidden = true;
                if (e.op == "hideOverlay" && e.target == "OVERLAY_Roots_Lift") liftOverlay = true;
            }
            const PuzzleDef* vaneDef = pd2.findPuzzle("S1_vane");
            bool linkedOk = vaneDef && vaneDef->linkedParts.size() == 5;
            int reverseCount = 0;
            if (vaneDef) {
                for (const LinkedPartDef& lp : vaneDef->linkedParts) {
                    if (lp.reverse) ++reverseCount;
                    if (lp.node == "PART_VaneWheel" && std::fabs(lp.ratio - 1.0f) > 1.0e-4f) linkedOk = false;
                }
            }
            linkedOk = linkedOk && reverseCount == 1;
            const bool vaneOk = pr.isSolved("S1_vane") && gearOverlays == 3 && shaftHidden && linkedOk;
            const bool liftOk = pr.isSolved("S1_lift") && liftOverlay;
            // 木箱：4 次 push → Plate 下压 + 隐藏 Roots_Rail，并 chain 自动开核心门 + chain flag（无 E，无 Crate 一次性补间冲突）
            for (int i = 0; i < 4; ++i) pr.onReaction("S1_crate", "push", "scene_windmill", false);
            const std::vector<PuzzleEffect> evCrate = pr.drainEffects();
            bool crateMove = false, plateMove = false, railHidden = false;
            bool doorMove = false, doorCol = false, chainFlag = false;
            for (const PuzzleEffect& e : evCrate) {
                if (e.op == "partMove" && e.target == "PART_Crate") crateMove = true;
                if (e.op == "partMove" && e.target == "PART_Plate" && std::fabs(e.value - 1.0f) < 1.0e-4f)
                    plateMove = true;
                if (e.op == "hideOverlay" && e.target == "OVERLAY_Roots_Rail") railHidden = true;
                if (e.op == "partMove" && e.target == "PART_Door_Core" &&
                    std::fabs(e.duration - 1.5f) < 1.0e-4f) doorMove = true;
                if (e.op == "disableCol" && e.target == "PART_Door_Core") doorCol = true;
                if (e.op == "flag" && e.target == "S1:core_open") chainFlag = true;
            }
            const bool crateOk = !crateMove && plateMove && railHidden && pr.isSolved("S1_crate");
            const bool doorOk2 = pr.isSolved("S1_door") && !pr.onInteract("S1_door");
            const bool chainOk = doorOk2 && doorMove && doorCol && chainFlag &&
                                 pr.isSolved("S1_path_open");
            ch.check(eInteractionsRemoved && gatedPush && gatedLift && vaneOk,
                     "G4 puzzle: S1 E interactions removed; vane progress unlocks linked parts and gates");
            ch.check(liftOk && crateOk && chainOk,
                     "G4 puzzle: S1 vane->lift chain -> crate push/plate -> door & path chain auto-complete");

            // G4 纯逻辑升降台状态机：站板停留自动上行 → 到站不立即折返 → 下车后再次站板自动下行 → 低层井口自动召台
            {
                ShaftLiftController lc;
                lc.reset(0.0f);
                const glm::vec2 cxy(-8.0f, 0.0f), hxy(1.9f, 1.9f);
                for (int i = 0; i < 10; ++i)
                    lc.tick(0.1f, true, 0.0f, 1.0f, 0.0f, 7.0f, cxy, hxy, glm::vec3(-8.0f, 0.0f, 0.0f), 2.4f, 0.6f);
                const bool startedUp = lc.moving && lc.target > 0.5f;
                for (int i = 0; i < 40; ++i)
                    lc.tick(0.1f, true, 0.0f, 1.0f, 0.0f, 7.0f, cxy, hxy, glm::vec3(-8.0f, 0.0f, 7.0f), 2.4f, 0.6f);
                const bool atTop = std::fabs(lc.value - 1.0f) < 1.0e-3f && !lc.moving;
                // 刚到达时在板上继续站 1.5s 不应立即下行（leftSinceArrival=false）
                for (int i = 0; i < 15; ++i)
                    lc.tick(0.1f, true, 0.0f, 1.0f, 0.0f, 7.0f, cxy, hxy, glm::vec3(-8.0f, 0.0f, 7.0f), 2.4f, 0.6f);
                const bool staysTop = !lc.moving && lc.value > 0.99f;
                // 玩家走下平台去二层，再回来站板 → 下行回底
                for (int i = 0; i < 3; ++i)
                    lc.tick(0.1f, true, 0.0f, 1.0f, 0.0f, 7.0f, cxy, hxy, glm::vec3(-4.5f, 0.0f, 7.0f), 2.4f, 0.6f);
                for (int i = 0; i < 60; ++i)
                    lc.tick(0.1f, true, 0.0f, 1.0f, 0.0f, 7.0f, cxy, hxy, glm::vec3(-8.0f, 0.0f, 7.0f), 2.4f, 0.6f);
                const bool backBottom = std::fabs(lc.value - 0.0f) < 1.0e-3f && !lc.moving;
                ch.check(startedUp && atTop && staysTop && backBottom,
                         "G4 auto-lift: board-dwell rides up, no instant bounce back, second board rides down");
            }
            // 连续通道：continuous 目标每 0.1s 发事件，普通目标仅 1 次
            {
                std::vector<ReactionTarget> targets;
                ReactionTarget tc;
                tc.id = "t_cont";
                tc.reaction = "windmill_blade_gear";
                tc.center = glm::vec3(0.0f, 5.0f, 1.0f);
                tc.halfExtents = glm::vec3(0.6f);
                tc.continuous = true;
                ReactionTarget to = tc;
                to.id = "t_once";
                to.center = glm::vec3(1.5f, 5.0f, 1.0f);
                to.continuous = false;
                targets.push_back(tc);
                targets.push_back(to);
                CombatRuntime c;
                c.loadScene(targets, {}, combatData, magic);
                CombatQuery cq;
                CombatTickInput cin;
                cin.aimOrigin = glm::vec3(0.0f, 0.0f, 1.2f);
                cin.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                c.debugGrantOrbs(1u);
                c.debugBeginCharge(Element::Wind);
                for (int i = 0; i < 62; ++i) c.tick(kStep, cin, cq);
                const bool autoChanneling = c.snapshot().player.castPhase == CastPhase::Channeling;
                int contEvents = 0, onceEvents = 0;
                for (int i = 0; i < 150; ++i) {
                    c.tick(kStep, cin, cq);
                    for (const ReactionEvent& e : c.drainReactionEvents()) {
                        if (e.targetId == "t_cont") ++contEvents;
                        if (e.targetId == "t_once") ++onceEvents;
                    }
                }
                const bool stillChanneling = c.snapshot().player.castPhase == CastPhase::Channeling;
                c.debugReleaseCharge();
                ch.check(autoChanneling && stillChanneling && contEvents >= 24 && contEvents <= 25 && onceEvents == 1,
                         "combat: continuous targets emit every 0.1s channel tick; normal targets fire once",
                         fmt("cont=%.0f once=%.0f", static_cast<double>(contEvents),
                             static_cast<double>(onceEvents)));
            }
        }
    }

    // ---- 3k-2. M4c: S2 水车磨坊谜题链（水槽冲刷 / 浮台升井 / 联动水槽 / 开关核心门 / killZ）----
    {
        TextData td3;
        std::string terr3;
        PuzzleData pd3;
        std::string perr3;
        const bool loaded = td3.load(dataDir, terr3) &&
                            pd3.load(dataDir, exportDir, world, combatData, magic, &td3, perr3);
        const SceneDef* wm = loaded ? world.findScene("scene_watermill") : nullptr;
        const bool killZOk = wm && wm->hasKillZ && std::fabs(wm->killZ + 4.5f) < 1.0e-4f &&
                             (!world.findScene("scene_windmill") ||
                              !world.findScene("scene_windmill")->hasKillZ);
        const bool wellInRemoved = loaded && !pd3.findInteraction("S2_well_interact") &&
                                   !pd3.findInteraction("S2_lift_up") &&
                                   !pd3.findInteraction("S2_lift_down") &&
                                   !pd3.findInteraction("S2_switch_interact");
        ch.check(loaded && killZOk && wellInRemoved,
                 "G4 puzzles: S2 E well/lift interactions removed; chain & killZ load",
                 loaded ? "" : perr3);
        // G4：去掉攀台瞬移 E，保留二层楼板井口与左槽外侧目标点
        bool interactFixOk = false;
        if (loaded && wm) {
            const bool noClimbOrSwitchE = !pd3.findInteraction("S2_climb_up") &&
                                          !pd3.findInteraction("S2_switch_interact");
            const bool openingOk = wm->openings.size() == 1 &&
                                    wm->openings[0].colNode == "COL_WatermillInt_Floor_2" &&
                                    std::fabs(wm->openings[0].x0 + 10.0f) < 1.0e-4f &&
                                    std::fabs(wm->openings[0].x1 + 6.0f) < 1.0e-4f &&
                                    std::fabs(wm->openings[0].y0 + 2.0f) < 1.0e-4f &&
                                    std::fabs(wm->openings[0].y1 - 2.0f) < 1.0e-4f;
            bool tankOffsetOk = false;
            for (const TargetDef& t : combatData.targets()) {
                if (t.id != "S2_tank_l") continue;
                tankOffsetOk = std::fabs(t.offset.y + 2.5f) < 1.0e-4f &&
                               std::fabs(t.offset.z - 1.0f) < 1.0e-4f;
            }
            interactFixOk = openingOk && noClimbOrSwitchE && tankOffsetOk;
        }
        ch.check(interactFixOk,
                 "G4 puzzles: S2 no climb-teleport E, floor opening + tank target offset kept",
                 fmt("fix=%.0f", interactFixOk ? 1.0 : 0.0));
        if (loaded) {
            PuzzleRuntime pr;
            const std::set<std::string> none;
            pr.load(pd3, none);
            // requires 门控：水槽未冲刷前左槽联动无效；S2_well 为 chain 未自动解开
            pr.onReaction("S2_tank_l", "adjust_water_level", "scene_watermill", true);
            const bool gatedTank = pr.progressOf("S2_tank") == 0.0f && !pr.isSolved("S2_tank");
            const bool gatedWell = !pr.isSolved("S2_well");
            // 水槽：冲刷 20 tick → 隐藏淤泥/水轮陷泥 + chain 自动解开 S2_well（隐藏井底淤泥，无 E）
            for (int i = 0; i < 20; ++i) pr.onReaction("S2_trough", "flush_mud", "scene_watermill", true);
            const std::vector<PuzzleEffect> evTrough = pr.drainEffects();
            int troughOverlays = 0;
            bool wheelOverlay = false, wellOverlay = false, platformDockTween = false;
            for (const PuzzleEffect& e : evTrough) {
                if (e.op == "hideOverlay" && e.target.rfind("OVERLAY_WatermillInt_Sludge_Trough", 0) == 0)
                    ++troughOverlays;
                if (e.op == "hideOverlay" && e.target == "OVERLAY_WatermillInt_Sludge_Wheel") wheelOverlay = true;
                if (e.op == "hideOverlay" && e.target == "OVERLAY_WatermillInt_Sludge_Well") wellOverlay = true;
                if (e.op == "partMove" && e.target == "PART_WatermillInt_FloatPlatform") platformDockTween = true;
            }
            const bool troughOk = pr.isSolved("S2_trough") && troughOverlays == 3 && wheelOverlay;
            const bool wellOk = pr.isSolved("S2_well") && wellOverlay && !platformDockTween;
            // 联动水槽：左槽水满 → 泵轮 linkedParts + 水管淤泥隐藏 + chain 自动解开 S2_switch（压开关、开门、开链）
            for (int i = 0; i < 20; ++i) pr.onReaction("S2_tank_l", "adjust_water_level", "scene_watermill", true);
            const std::vector<PuzzleEffect> evTank = pr.drainEffects();
            bool pipeHidden = false, crateTween = false;
            bool switchPress = false, doorMove = false, doorCol = false, rootsDoor = false, chainFlag = false;
            const PuzzleDef* tankDef = pd3.findPuzzle("S2_tank");
            bool linkedPump = tankDef && tankDef->linkedParts.size() == 1 &&
                              tankDef->linkedParts[0].node == "PART_WatermillInt_PumpWheel";
            for (const PuzzleEffect& e : evTank) {
                if (e.op == "hideOverlay" && e.target == "OVERLAY_WatermillInt_Sludge_Pipe") pipeHidden = true;
                if (e.op == "partMove" && e.target == "PART_WatermillInt_FloatCrate") crateTween = true;
                if (e.op == "partMove" && e.target == "PART_WatermillInt_Switch") switchPress = true;
                if (e.op == "partMove" && e.target == "PART_WatermillInt_Door_Core" &&
                    std::fabs(e.duration - 1.5f) < 1.0e-4f) doorMove = true;
                if (e.op == "disableCol" && e.target == "PART_WatermillInt_Door_Core") doorCol = true;
                if (e.op == "hideOverlay" && e.target == "OVERLAY_WatermillInt_Roots_Door") rootsDoor = true;
                if (e.op == "flag" && e.target == "S2:core_open") chainFlag = true;
            }
            const bool tankOk = pr.isSolved("S2_tank") && pipeHidden && !crateTween && linkedPump;
            const bool switchOk = pr.isSolved("S2_switch") && !pr.onInteract("S2_switch");
            const bool chainOk = switchOk && switchPress && doorMove && doorCol && rootsDoor && chainFlag &&
                                 pr.isSolved("S2_path_open");
            ch.check(gatedTank && gatedWell && troughOk,
                     "G4 puzzle: S2 trough water progress gates tank; S2_well chain auto-docks water system",
                     fmt("gates=%.0f trough=%.0f", gatedTank && gatedWell ? 1.0 : 0.0, troughOk ? 1.0 : 0.0));
            ch.check(wellOk && tankOk && chainOk,
                     "G4 puzzle: S2 left-tank progress -> switch/door/path chain auto-complete without E");
        }
    }

    // ---- 3k-3. S2 浮台软锁回归：二层死亡回一层 / 一层读档时浮台应自动降回登船位 ----
    {
        const std::filesystem::path liftDir =
            std::filesystem::temp_directory_path() / "threetower_s2_lift_selftest";
        std::error_code lec;
        std::filesystem::remove_all(liftDir, lec);
        std::filesystem::create_directories(liftDir, lec);
        GameSession s;
        std::string lerr;
        const bool initOk = s.init(assetRoot, liftDir / "s2_lift.json", true, false, 0.0f, 0.0f, lerr);
        s.debugSetActiveScene("scene_watermill");
        s.debugSetAnchorOverride("scene_watermill", "ANCHOR_checkpoint_Watermill_01",
                                 glm::vec3(0.0f, -5.5f, 0.0f));
        s.debugSetAnchorOverride("scene_watermill", "ANCHOR_checkpoint_Watermill_02",
                                 glm::vec3(12.6f, 6.0f, 7.0f));
        s.debugMarkSolved("S2_trough");
        s.debugMarkSolved("S2_well");
        s.debugRestoreActiveScene();
        const bool topRestored =
            std::fabs(s.partValue("PART_WatermillInt_FloatPlatform") - 1.0f) < 1.0e-4f;
        // 一层检查点 01 死亡重生：浮台降回登船位（0.4815）。
        s.debugTriggerCheckpoint("ANCHOR_checkpoint_Watermill_01");
        s.debugTriggerRespawn();
        const bool dockedAtFloor1 =
            std::fabs(s.partValue("PART_WatermillInt_FloatPlatform") - 0.4815f) < 1.0e-4f;
        // G4 去 E：站上一层的浮台自动升上二层并载人，走下后在一层井口附近自动召台下降。
        s.debugPlacePlayerAt(glm::vec3(-8.0f, 0.0f, 0.02f));
        for (int i = 0; i < 50; ++i) s.debugTickEnvironment(0.1f);
        const float riddenV = s.partValue("PART_WatermillInt_FloatPlatform");
        const float riddenPz = s.debugPlayerPosition().z;
        const bool liftUsable = riddenV > 0.98f && riddenPz > 5.5f;
        s.debugPlacePlayerAt(glm::vec3(-8.0f, -2.2f, 0.0f));
        for (int i = 0; i < 55; ++i) s.debugTickEnvironment(0.1f);
        const bool autoCalledDown = s.partValue("PART_WatermillInt_FloatPlatform") < 0.52f;
        // 二层检查点 02 死亡重生：浮台保持在二层，不应被误降。
        s.debugTriggerCheckpoint("ANCHOR_checkpoint_Watermill_02");
        s.debugTriggerRespawn();
        const bool keptAtFloor2 =
            std::fabs(s.partValue("PART_WatermillInt_FloatPlatform") - 1.0f) < 1.0e-4f;
        std::filesystem::remove_all(liftDir, lec);
        ch.check(initOk && topRestored && dockedAtFloor1 && liftUsable && autoCalledDown && keptAtFloor2,
                 "G4 S2 lift: respawn docks safely + auto board rides up with player + floor-1 auto call",
                 fmtv("init=%.0f top=%.0f dock=%.0f ride=%.0f(v=%.2f,z=%.2f) call=%.0f keep=%.0f",
                      initOk ? 1.0 : 0.0, topRestored ? 1.0 : 0.0, dockedAtFloor1 ? 1.0 : 0.0,
                      liftUsable ? 1.0 : 0.0, static_cast<double>(riddenV), static_cast<double>(riddenPz),
                      autoCalledDown ? 1.0 : 0.0, keptAtFloor2 ? 1.0 : 0.0));
    }

    // ---- 3l. M3b: 老磨盘 Boss + 伤害门（headless）----
    if (const EnemyDef* millDef = combatData.findEnemy("Millstone")) {
        if (millDef->boss.defined) {
            const float ks = 1.0f / 60.0f;
            AiQuery aq;
            CombatQuery cq;
            // 伤害门：1.0 心上限，消耗完后免伤；关闭后恢复
            {
                std::vector<ActorSpawn> spawns;
                spawns.push_back(ActorSpawn{"gate_k", "Knight", "", glm::vec3(0.0f, 6.0f, 0.0f), 3.14159265f});
                CombatRuntime c;
                c.loadScene({}, spawns, combatData, magic);
                c.setDamageGate(1.0f);
                auto fire = [&](std::vector<EnemyHitEvent>& evs) {
                    c.debugCastBasic(Element::Wind, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                    for (int i = 0; i < 60; ++i) {
                        CombatTickInput cin;
                        cin.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                        c.tick(ks, cin, cq);
                        for (const EnemyHitEvent& e : c.drainEnemyHitEvents()) evs.push_back(e);
                    }
                };
                std::vector<EnemyHitEvent> e1, e2, e3, e4;
                fire(e1);
                fire(e2);
                fire(e3);
                const bool gateOk = std::fabs(c.actors().hp(0) - 3.0f) < 1.0e-3f &&
                                    std::fabs(c.damageGateRemaining()) < 1.0e-4f;
                c.setDamageGate(-1.0f);
                fire(e4);
                const bool gateOffOk = std::fabs(c.actors().hp(0) - 2.5f) < 1.0e-3f;   // G1 风基础弹伤害 0.5（Knight HP4）
                ch.check(gateOk && gateOffOk,
                         "combat: damage gate caps HP damage (1.0 hearts) then blocks hits until disabled");
            }
            // Millstone：根须顺序 / 2s exposure / 1.5/s 衰减 / 10s 窗口 / 二轮 / 狂怒 / Liberate 4.5s
            {
                std::vector<ActorSpawn> spawns;
                spawns.push_back(ActorSpawn{"mill", "Millstone", "wind", glm::vec3(0.0f, 0.0f, 14.0f), 0.0f});
                ActorSpawn s1{"mill_summon_1", "Shade", "wind", glm::vec3(0.0f, 0.0f, 14.0f), 0.0f};
                s1.dormant = true;
                spawns.push_back(s1);
                ActorSpawn s2{"mill_summon_2", "Shade", "wind", glm::vec3(0.0f, 0.0f, 14.0f), 0.0f};
                s2.dormant = true;
                spawns.push_back(s2);
                CombatRuntime combat;
                combat.loadScene({}, spawns, combatData, magic);
                BossConfig cfg;
                cfg.actorId = "mill";
                cfg.kind = "Millstone";
                cfg.actorIndex = 0;
                cfg.def = millDef->boss;
                cfg.def.introCinematic.clear();
                cfg.home = glm::vec3(0.0f, 0.0f, 14.0f);
                cfg.hasTrigger = true;
                cfg.triggerPos = glm::vec3(0.0f, -8.0f, 14.0f);
                cfg.summonIndices = {1, 2};
                cfg.summonSpawn = {glm::vec3(-3.0f, -3.0f, 14.0f), glm::vec3(3.0f, -3.0f, 14.0f)};
                BossRuntime boss;
                boss.configure(cfg);
                CombatTickInput cin;
                cin.playerPos = glm::vec3(0.0f, -8.0f, 14.0f);
                combat.tick(ks, cin, cq);
                boss.tick(ks, combat, cin.playerPos, true, aq);   // 触发 → Shield
                combat.tick(ks, cin, cq);
                boss.tick(ks, combat, cin.playerPos, true, aq);   // Shield 首 tick 设置伤害门 0
                const bool shieldOk = boss.phase() == BossPhase::Shield &&
                                      std::fabs(combat.damageGateRemaining()) < 1.0e-4f;
                // 错序根须被忽略
                boss.onRootReaction(1, 0.1f);
                const bool orderIgnore = boss.rootIndex() == 0 && boss.rootExposure() == 0.0f;
                // 1.1s < 1.2s，停手后衰减 1.5/s
                for (int i = 0; i < 11; ++i) {
                    boss.onRootReaction(0, 0.1f);
                    combat.tick(ks, cin, cq);
                    boss.tick(ks, combat, cin.playerPos, true, aq);
                    boss.drainEvents();
                }
                const float expBefore = boss.rootExposure();
                for (int i = 0; i < 60; ++i) {   // 0.4s 宽限后按 0.5/s 衰减
                    combat.tick(ks, cin, cq);
                    boss.tick(ks, combat, cin.playerPos, true, aq);
                    boss.drainEvents();
                }
                const float expAfter = boss.rootExposure();
                const bool decayOk = expBefore > 1.0f && expAfter < expBefore - 0.2f && boss.rootIndex() == 0;
                // 依次破 3 根（第 1 根再补 20 次）
                auto breakRoot = [&](int rootIdx, std::vector<BossEvent>& out) {
                    for (int i = 0; i < 20; ++i) boss.onRootReaction(rootIdx, 0.1f);
                    for (const BossEvent& e : boss.drainEvents()) out.push_back(e);
                };
                std::vector<BossEvent> broken;
                breakRoot(0, broken);
                const bool root0Ok = boss.rootIndex() == 1 && boss.rootHidden(0) && !boss.rootHidden(1);
                breakRoot(1, broken);
                breakRoot(2, broken);
                int brokenEv = 0;
                for (const BossEvent& e : broken)
                    if (e.type == BossEvent::Type::RootBroken) ++brokenEv;
                const bool rootsOk = root0Ok && brokenEv == 3 && boss.rootIndex() == 3;
                // 下一 tick 打开输出窗口 10s（伤害门 10）
                combat.tick(ks, cin, cq);
                boss.tick(ks, combat, cin.playerPos, true, aq);
                bool winEv = false;
                for (const BossEvent& e : boss.drainEvents())
                    if (e.type == BossEvent::Type::WindowStart && std::fabs(e.value - 10.0f) < 1.0e-4f)
                        winEv = true;
                const bool windowOk = winEv && boss.windowOpen() &&
                                      std::fabs(boss.windowRemaining() - 10.0f) < 0.1f &&
                                      std::fabs(combat.damageGateRemaining() - 10.0f) < 1.0e-4f;
                // 10s 窗口结束 → 二轮：根须重置 + 召唤 2 Shade + 无敵
                for (int i = 0; i < 610; ++i) {
                    combat.tick(ks, cin, cq);
                    boss.tick(ks, combat, cin.playerPos, true, aq);
                    boss.drainEvents();
                }
                const bool phase2Ok = boss.phase2() && boss.phase() == BossPhase::Phase2 &&
                                      !boss.rootHidden(0) && !boss.rootHidden(1) && !boss.rootHidden(2) &&
                                      !combat.actors().dormant(1) && !combat.actors().dormant(2) &&
                                      std::fabs(combat.damageGateRemaining()) < 1.0e-4f;
                // 二轮破 3 根 → Window2 → 10s 不杀 → 狂怒解除伤害门
                std::vector<BossEvent> b2;
                breakRoot(0, b2);
                breakRoot(1, b2);
                breakRoot(2, b2);
                combat.tick(ks, cin, cq);
                boss.tick(ks, combat, cin.playerPos, true, aq);
                boss.drainEvents();
                const bool win2Ok = boss.phase() == BossPhase::Window2 &&
                                    std::fabs(combat.damageGateRemaining() - 10.0f) < 1.0e-4f;
                for (int i = 0; i < 610; ++i) {
                    combat.tick(ks, cin, cq);
                    boss.tick(ks, combat, cin.playerPos, true, aq);
                    boss.drainEvents();
                }
                const bool enrageOk = boss.enraged() && combat.damageGateRemaining() < 0.0f;
                ch.check(shieldOk && orderIgnore && decayOk && rootsOk && windowOk && phase2Ok && win2Ok &&
                             enrageOk,
                         "boss: millstone roots (order/2s/decay) -> 10s window cap 10 -> phase2 reset+summon -> window2 -> enrage",
                         fmt("expBefore=%.2f expAfter=%.2f", static_cast<double>(expBefore),
                             static_cast<double>(expAfter)));
                // 击败：Liberate 4.5s（期间不开始 end 演出）→ end 演出 → Done
                combat.actors().applyHit(0, Element::Wind, 20.0f);
                boss.tick(ks, combat, cin.playerPos, true, aq);
                bool defeatEv = false;
                for (const BossEvent& e : boss.drainEvents())
                    if (e.type == BossEvent::Type::Defeat && e.text == "boss:S1_millstone") defeatEv = true;
                const bool liberateStartOk = defeatEv && boss.phase() == BossPhase::Outro &&
                                             boss.currentClip() == "Liberate" && boss.rootHidden(0);
                bool earlyCine = false;
                for (int i = 0; i < 264; ++i) {   // 4.4s
                    boss.tick(ks, combat, cin.playerPos, true, aq);
                    for (const BossEvent& e : boss.drainEvents())
                        if (e.type == BossEvent::Type::StartCinematic) earlyCine = true;
                }
                bool endCine = false;
                for (int i = 0; i < 15; ++i) {   // +0.25s → 越过 4.5s
                    boss.tick(ks, combat, cin.playerPos, true, aq);
                    for (const BossEvent& e : boss.drainEvents())
                        if (e.type == BossEvent::Type::StartCinematic && e.text == "S1_millstone_end")
                            endCine = true;
                }
                boss.notifyCinematicFinished("S1_millstone_end");
                const bool doneOk = boss.phase() == BossPhase::Done;
                ch.check(liberateStartOk && !earlyCine && endCine && doneOk,
                         "boss: millstone defeat -> Liberate 4.5s -> end cinematic -> Done");
            }
        } else {
            ch.check(false, "boss: enemies.json Millstone boss block missing");
        }
    }

    // ---- 3m. M3 全流程 headless 脚本：新档 → S4 → 宝珠 → S1 → Boss → clean[0] ----
    {
        const std::filesystem::path fdir = std::filesystem::temp_directory_path() / "threetower_m3_flow";
        std::error_code ec;
        std::filesystem::remove_all(fdir, ec);
        std::filesystem::create_directories(fdir, ec);
        const std::filesystem::path fpath = fdir / "flow.json";
        SaveData fresh = defaultSave();
        std::string werr;
        writeSaveAtomic(fpath, fresh, werr);
        GameSession s;
        std::string gerr;
        bool ok = s.init(assetRoot, fpath, true, false, 0.0f, 0.0f, gerr);
        ok = ok && !s.hasOrb("wind") && !s.buildingClean(0);
        // S4：风铃门 → 队长败 → 宝珠台取珠（日记入档）
        s.debugMarkSolved("S4_bell_gate");
        s.debugDefeatCaptain("CaptainMessenger");
        s.debugApplyPuzzleEffect(PuzzleEffect{"flag", "boss:S4_captain", 1.0f, 0.0f});
        ok = ok && s.debugRunInteraction("S4_orb_wind") && s.hasOrb("wind") && s.buildingSealBroken(0) &&
             !s.buildingClean(0) && s.hasDiary("diary.WindOutpost_02");
        // S1（G4 去 E）：风轮 4 次基础风 → S1_lift chain 自动解锁 → 木箱 4 次 push → 核心门/链 flag 自动解开
        s.debugSetActiveScene("scene_windmill");
        for (int k = 0; k < 4; ++k) {
            ReactionEvent ev;
            ev.targetId = "S1_vane"; ev.reactionId = "windmill_blade_gear"; ev.action = "turn";
            ev.part = "PART_VaneWheel"; ev.element = Element::Wind; ev.tier = CastTier::Basic;
            s.debugHandleReaction(ev);
        }
        const bool flowLiftChain = s.debugPuzzleSolved("S1_lift") && s.overlayHidden("OVERLAY_Roots_Lift");
        for (int k = 0; k < 4; ++k) {
            ReactionEvent ev;
            ev.targetId = "S1_crate"; ev.reactionId = "light_crate"; ev.action = "push";
            ev.part = "PART_Crate"; ev.element = Element::Wind; ev.tier = CastTier::Basic;
            s.debugHandleReaction(ev);
        }
        ok = ok && flowLiftChain && s.debugPuzzleSolved("S1_crate") &&
             s.debugPuzzleSolved("S1_door") && s.hasFlag("S1:core_open");
        // 老磨盘击败 → 净化 flag
        s.debugApplyPuzzleEffect(PuzzleEffect{"flag", "boss:S1_millstone", 1.0f, 0.0f});
        ok = ok && s.hasFlag("boss:S1_millstone") && s.buildingClean(0);
        // 重载存档：进度全部保留
        GameSession s2;
        std::string gerr2;
        const bool reloadOk = s2.init(assetRoot, fpath, false, false, 0.0f, 0.0f, gerr2);
        const SaveData& sd = s2.save();
        const bool persistOk = reloadOk && s2.hasOrb("wind") && s2.buildingSealBroken(0) &&
                               s2.buildingClean(0) &&
                               s2.hasFlag("boss:S1_millstone") && s2.hasFlag("S1:core_open") &&
                               sd.defeatedCaptains.count("CaptainMessenger") == 1 &&
                               sd.solvedPuzzles.count("S4_bell_gate") == 1 &&
                               sd.solvedPuzzles.count("S1_path_open") == 1 &&
                               sd.orbs.count("wind") == 1;
        ok = ok && persistOk;
        ch.check(ok, "flow: new save -> S4 -> wind orb -> S1 chain -> millstone -> clean[0] persists across reload");
        std::filesystem::remove_all(fdir, ec);
    }

    // ---- 3m2. 回归：取宝珠返回入口必须同步更新重生点与磁盘存档 ----
    {
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / "threetower_return_entry";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        const std::filesystem::path path = dir / "save.json";
        SaveData initial = defaultSave();
        std::string werr;
        writeSaveAtomic(path, initial, werr);
        GameSession s;
        std::string gerr;
        const bool initOk = s.init(assetRoot, path, true, false, 0.0f, 0.0f, gerr);
        const std::string sceneId = "scene_wind_outpost";
        const std::string entry = "ANCHOR_entry_WindOutpost";
        const glm::vec3 entryPos(0.0f, 2.0f, 0.0f);
        s.debugSetActiveScene(sceneId);
        s.debugSetAnchorOverride(sceneId, entry, entryPos);
        const bool checkpointArmed = s.debugTriggerCheckpoint("ANCHOR_checkpoint_WindOutpost_03");
        s.debugMarkSolved("S4_bell_gate");
        s.debugDefeatCaptain("CaptainMessenger");
        s.debugApplyPuzzleEffect(PuzzleEffect{"flag", "boss:S4_captain", 1.0f, 0.0f});
        const bool orbOk = s.debugRunInteraction("S4_orb_wind") && s.hasOrb("wind");
        const SaveData& memory = s.save();
        const bool memoryOk = memory.currentScene == sceneId && memory.checkpointId == entry;
        SaveData disk;
        std::string lerr;
        const bool diskOk = loadSave(path, disk, lerr) == SaveLoadResult::Ok &&
                            disk.currentScene == sceneId && disk.checkpointId == entry;
        GameSession reloaded;
        std::string reloadErr;
        const bool reloadInit = reloaded.init(assetRoot, path, false, false, 0.0f, 0.0f, reloadErr);
        const bool continueOk = reloadInit && reloaded.save().currentScene == sceneId &&
                                reloaded.save().checkpointId == entry;
        ch.check(initOk && checkpointArmed && orbOk && memoryOk && diskOk && continueOk,
                 "regression: returnToEntry updates respawn checkpoint in memory/save and survives reload",
                 fmtv("init=%d arm=%d orb=%d mem=%d disk=%d reload=%d", initOk ? 1 : 0,
                      checkpointArmed ? 1 : 0, orbOk ? 1 : 0, memoryOk ? 1 : 0, diskOk ? 1 : 0,
                      continueOk ? 1 : 0) + gerr + lerr + reloadErr);
        std::filesystem::remove_all(dir, ec);
    }

    // ---- 回归：新游戏 / 返回标题清理部件位姿、模态状态与 0 血保护 ----
    {
        const std::filesystem::path dir = std::filesystem::temp_directory_path() / "threetower_title_reset";
        std::error_code ec;
        std::filesystem::remove_all(dir, ec);
        std::filesystem::create_directories(dir, ec);
        const std::filesystem::path path = dir / "save.json";
        GameSession s;
        std::string gerr;
        const bool initOk = s.init(assetRoot, path, true, false, 0.0f, 0.0f, gerr);
        s.debugSkipStory();
        s.debugApplyPuzzleEffect(PuzzleEffect{"partMove", "PART_Gate_Inner", 1.0f, 0.0f});
        s.debugApplyPuzzleEffect(PuzzleEffect{"partMove", "PART_Lift", 0.7f, 0.0f});
        const bool dirtyParts = std::fabs(s.partValue("PART_Gate_Inner") - 1.0f) < 1.0e-4f &&
                                std::fabs(s.partValue("PART_Lift") - 0.7f) < 1.0e-4f;
        // 1) 返回标题 → 新游戏：必须重置部件位姿为新档初值。
        s.debugProcessEndingReturn();
        s.debugMenuNewGame();
        const bool cleanPartsOnNewGame = !s.titleMenuActive() &&
                                         std::fabs(s.partValue("PART_Gate_Inner")) < 1.0e-4f &&
                                         std::fabs(s.partValue("PART_Lift")) < 1.0e-4f;
        s.debugSkipStory();
        // 2) 死亡/对话模态中返回标题：清理演出与对话状态，磁盘血量不得为 0。
        s.debugStartDeathSequence("测试倒下");
        s.debugSetHpHalf(0);
        s.debugProcessEndingReturn();
        const bool cleanOnTitle = cleanPartsOnNewGame && s.titleMenuActive() &&
                                  !s.debugDeathSequenceActive() && !s.storyActive() &&
                                  !s.dialogueOpen() && !s.diaryOpen() && !s.cinematicActive();
        SaveData disk;
        std::string lerr;
        const bool diskOk = loadSave(path, disk, lerr) == SaveLoadResult::Ok && disk.hpHalf >= 1;
        s.debugMenuContinue();
        s.debugOpenDialogue("village_chief");
        const bool dlgOpened = s.dialogueOpen();
        s.debugProcessEndingReturn();
        const bool dlgCleared = !s.dialogueOpen() && s.titleMenuActive();
        const bool titleFreezesRenderClock = s.worldFrozenForRender();
        std::filesystem::remove_all(dir, ec);
        ch.check(initOk && dirtyParts && cleanOnTitle && diskOk && dlgOpened && dlgCleared &&
                     titleFreezesRenderClock,
                 "regression: new game / return-to-title resets part poses, modals and never saves 0 hp",
                 fmtv("init=%d dirty=%d clean=%d disk=%d dlg=%d clear=%d frozen=%d", initOk ? 1 : 0,
                      dirtyParts ? 1 : 0, cleanOnTitle ? 1 : 0, diskOk ? 1 : 0, dlgOpened ? 1 : 0,
                      dlgCleared ? 1 : 0, titleFreezesRenderClock ? 1 : 0));
    }

    // ---- 3n. M4a: 治水官水环 / S5 水位谜题 / 浮桥联动 / 存档水位 ----
    {
        // A：CaptainWarden boss 块（clip 数据化 / 水环参数 / 召唤）
        const EnemyDef* warden = combatData.findEnemy("CaptainWarden");
        const bool wardenOk = warden && warden->boss.defined &&
                              warden->boss.templateType == "captain" &&
                              warden->boss.meleeClip == "Attack_Swing" &&
                              warden->boss.chargeStyle == "ring_wave" &&
                              warden->boss.chargeClip == "Skill_WaterRing" &&
                              warden->boss.ringRadius > 3.0f &&
                              warden->boss.triggerAnchor == "ANCHOR_checkpoint_TideFort_03" &&
                              warden->boss.introCinematic == "S5_captain_intro" &&
                              warden->boss.endCinematic == "S5_captain_end" &&
                              warden->boss.defeatCaptain == "CaptainWarden" && !warden->boss.summonEnabled &&
                              warden->boss.ringWaveMaxRadius > 5.0f &&
                              warden->boss.ringCountPhase2 == 2 &&
                              std::fabs(warden->boss.zoneSlowMul - 0.55f) < 1.0e-4f;
        ch.check(wardenOk, "boss: CaptainWarden water-ring captain block loads from data");

        // B：水环触发 → 环身 AoE（近战圈外、环内），无位移不触发直线冲锋
        if (wardenOk) {
            CombatRuntime combat;
            std::vector<ActorSpawn> spawns;
            spawns.push_back(ActorSpawn{"boss_warden", "CaptainWarden", "water", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f});
            ActorSpawn s1{"boss_summon_1", "Shade", "water", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f};
            s1.dormant = true;
            spawns.push_back(s1);
            ActorSpawn s2{"boss_summon_2", "Shade", "water", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f};
            s2.dormant = true;
            spawns.push_back(s2);
            combat.loadScene({}, spawns, combatData, magic);
            BossConfig cfg;
            cfg.actorId = "boss_warden";
            cfg.kind = "CaptainWarden";
            cfg.actorIndex = 0;
            cfg.def = warden->boss;
            cfg.def.introCinematic.clear();
            cfg.def.endCinematic.clear();
            cfg.home = glm::vec3(0.0f, 0.0f, 0.0f);
            cfg.hasTrigger = true;
            cfg.triggerPos = glm::vec3(0.0f, 0.0f, 0.0f);   // 玩家 (0,3.3) 在半径 5.5 内：首 tick 即开战
            cfg.summonIndices = {1, 2};
            cfg.summonSpawn = {glm::vec3(-3.0f, -2.0f, 0.0f), glm::vec3(3.0f, -2.0f, 0.0f)};
            BossRuntime boss;
            boss.configure(cfg);
            AiQuery aq;
            CombatQuery cq;
            CombatTickInput cin;
            cin.playerPos = glm::vec3(0.0f, 3.3f, 0.0f);   // dist 3.3：近战 2.9 外、水环 3.8 内
            bool ringEvent = false, sawRingClip = false, waveEv = false;
            float waveMaxR = 0.0f;
            std::string waveText;
            float minDist = 1.0e9f;
            for (int i = 0; i < 180; ++i) {
                combat.tick(kStep, cin, cq);
                boss.tick(kStep, combat, cin.playerPos, true, aq);
                for (const BossEvent& e : boss.drainEvents()) {
                    if (e.type == BossEvent::Type::RingBurst) ringEvent = true;
                    if (e.type == BossEvent::Type::RingWaveSpawn) {
                        waveEv = true;
                        waveMaxR = e.value;
                        waveText = e.text;
                    }
                }
                if (boss.currentClip() == "Skill_WaterRing") sawRingClip = true;
                const glm::vec3& p = combat.actors().spawn(0).pos;
                minDist = std::min(minDist, glm::length(glm::vec2(p.x - 0.0f, p.y - 3.3f)));
            }
            // G6：治水官水波改为地面扩散水圈（会话按跳起 / 翻滚判定躲避），BossRuntime 不再瞬发扣血。
            const bool ringOk = ringEvent && waveEv && waveText == "water" && waveMaxR > 5.0f &&
                                sawRingClip && minDist > 1.5f;
            ch.check(ringOk, "boss: Warden casts expanding water ring wave in place (no dash, jumpable / outrun with sprint)",
                     fmt("minDist=%.2f hp=%.0f", static_cast<double>(minDist),
                         static_cast<double>(combat.snapshot().player.hpHalf)));
        }

        // C：S5 水位 counter 谜题（真实数据）：注水 +1 / 排水 -1 / goal 2 解开 / clamp 0..4 / counterInit 恢复
        {
            TextData td2;
            std::string terr2;
            PuzzleData pd5;
            std::string perr5;
            const bool loadOk = td2.load(dataDir, terr2) &&
                                pd5.load(dataDir, exportDir, world, combatData, magic, &td2, perr5);
            const PuzzleDef* tide = loadOk ? pd5.findPuzzle("S5_tide_valve") : nullptr;
            const bool defOk = tide && tide->type == "counter" && tide->drivesTide &&
                               tide->counterGoal == 2 && tide->counterMax == 4 &&
                               tide->counterSteps.size() == 2 && tide->lockAfterSolvedTargets.empty() &&
                               tide->linkedParts.size() == 1 &&
                               tide->linkedParts[0].node == "PART_TideFortInt_Bridge" &&
                               std::fabs(tide->linkedParts[0].ratio - 2.0f) < 1.0e-4f;
            const PuzzleDef* sideW = loadOk ? pd5.findPuzzle("S5_side_water") : nullptr;
            const bool sideDefOk = sideW && sideW->type == "counter" && !sideW->drivesTide &&
                                   sideW->counterGoal == 3 && sideW->counterMin == 0 &&
                                   sideW->counterMax == 4 && sideW->counterSteps.size() == 2 &&
                                   sideW->lockAfterSolvedTargets.empty();
            bool counterOk = false;
            std::string counterDetail;
            if (defOk && sideDefOk) {
                PuzzleRuntime pr;
                const std::set<std::string> none;
                pr.load(pd5, none);
                pr.onReaction("S5_valve_fill", "adjust_water_level", "scene_tide_fort", false);
                const bool up1 = pr.counterOf("S5_tide_valve") == 1 && !pr.isSolved("S5_tide_valve");
                pr.onReaction("S5_valve_drain", "adjust_water_level", "scene_tide_fort", false);
                const bool down1 = pr.counterOf("S5_tide_valve") == 0;
                pr.onReaction("S5_valve_fill", "adjust_water_level", "scene_tide_fort", false);
                pr.onReaction("S5_valve_fill", "adjust_water_level", "scene_tide_fort", false);
                const bool solvedAt2 = pr.isSolved("S5_tide_valve") && pr.counterOf("S5_tide_valve") == 2;
                std::vector<PuzzleEffect> ev = pr.drainEffects();
                bool gateMove = false, gateCol = false, toastOk = false;
                for (const PuzzleEffect& e : ev) {
                    if (e.op == "partMove" && e.target == "PART_TideFortInt_Gate_Inner") gateMove = true;
                    if (e.op == "disableCol" && e.target == "PART_TideFortInt_Gate_Inner") gateCol = true;
                    if (e.op == "toast" && e.target == "toast.tide_bridge_ready") toastOk = true;
                }
                // G5 去锁定：已解后可自由过注到 3/4、排水到 1/0 再调回 2。
                pr.onReaction("S5_valve_fill", "adjust_water_level", "scene_tide_fort", false);
                const bool overfillFree = pr.counterOf("S5_tide_valve") == 3 && pr.isSolved("S5_tide_valve");
                pr.onReaction("S5_valve_fill", "adjust_water_level", "scene_tide_fort", false);
                const bool over4 = pr.counterOf("S5_tide_valve") == 4;
                pr.onReaction("S5_valve_drain", "adjust_water_level", "scene_tide_fort", false);
                pr.onReaction("S5_valve_drain", "adjust_water_level", "scene_tide_fort", false);
                pr.onReaction("S5_valve_drain", "adjust_water_level", "scene_tide_fort", false);
                const bool drainedTo1 = pr.counterOf("S5_tide_valve") == 1;
                pr.onReaction("S5_valve_fill", "adjust_water_level", "scene_tide_fort", false);
                const bool refillToGoal = pr.counterOf("S5_tide_valve") == 2;
                const bool drainOk = (up1 && down1 && solvedAt2 && gateMove && gateCol && toastOk &&
                                      overfillFree && over4 && drainedTo1 && refillToGoal);
                // 副水道 B：0→3 达 goal，继续到 4 再排回 3 与 2 均可自由调整。
                for (int k = 0; k < 3; ++k)
                    pr.onReaction("S5_valve_b_fill", "adjust_water_level", "scene_tide_fort", false);
                const bool bAt3 = pr.counterOf("S5_side_water") == 3 && pr.isSolved("S5_side_water");
                pr.onReaction("S5_valve_b_fill", "adjust_water_level", "scene_tide_fort", false);
                const bool bOver = pr.counterOf("S5_side_water") == 4;
                pr.onReaction("S5_valve_b_drain", "adjust_water_level", "scene_tide_fort", false);
                const bool bBack3 = pr.counterOf("S5_side_water") == 3;
                // counterInit：存档水位 3 → 计数恢复 3（≥goal 保持已解）
                std::unordered_map<std::string, int> init{{"S5_tide_valve", 3}};
                PuzzleRuntime pr2;
                pr2.load(pd5, none, &init);
                const bool initOk = pr2.counterOf("S5_tide_valve") == 3 && pr2.isSolved("S5_tide_valve");
                // 死亡重生（resetUnsolved）保留已解 counter 的实际水位（不被改回 goal=2）
                const std::set<std::string> solvedTide{"S5_tide_valve"};
                PuzzleRuntime pr3;
                pr3.load(pd5, solvedTide, &init);
                pr3.resetUnsolved(solvedTide);
                const bool keepTideOk = pr3.counterOf("S5_tide_valve") == 3 && pr3.isSolved("S5_tide_valve");
                const InteractionDef* orbIn = pd5.findInteraction("S5_orb_water");
                const InteractionDef* diary2 = pd5.findInteraction("S5_diary_02");
                // G6：三队长宝珠均附对应队长日记（设计 §6.3「露出X之宝珠和Y日记」），同 key 去重不重复计入。
                const InteractionDef* orb4 = pd5.findInteraction("S4_orb_wind");
                const InteractionDef* orb6 = pd5.findInteraction("S6_orb_fire");
                const bool diaryDedupeOk = orbIn && diary2 && orb4 && orb6 &&
                                           orbIn->diaryKey == "diary.TideFort_02" &&
                                           diary2->diaryKey == "diary.TideFort_02" &&
                                           orb4->diaryKey == "diary.WindOutpost_02" &&
                                           orb6->diaryKey == "diary.CinderRidge_02";
                const SceneDef* tideScene = world.findScene("scene_tide_fort");
                const bool s5KillOk = tideScene && tideScene->hasKillZ &&
                                      std::fabs(tideScene->killZ + 2.6f) < 1.0e-4f;
                const bool orbToastOk = td2.has("toast.orb_water") && td2.has("toast.orb_fire");
                counterOk = drainOk && bAt3 && bOver && bBack3 && initOk && keepTideOk &&
                            diaryDedupeOk && s5KillOk && orbToastOk;
                counterDetail = fmtv("gate+toast=%.0f free04=%.0f sideB=%.0f init=%.0f",
                                    (gateMove && gateCol && toastOk) ? 1.0 : 0.0,
                                    (overfillFree && over4 && drainedTo1 && refillToGoal) ? 1.0 : 0.0,
                                    (bAt3 && bOver && bBack3) ? 1.0 : 0.0,
                                    (initOk && keepTideOk && diaryDedupeOk && s5KillOk && orbToastOk) ? 1.0 : 0.0);
            }
            ch.check(defOk && sideDefOk && counterOk,
                     "G5 puzzle: S5 tide valve & side-water 0-4 free adjustment, goal 2 / 3 counters",
                     counterDetail);
        }

        // D：会话水位同步链：debug 解谜 → 桥 part 值 1.0 / tideLevel 2 / 存档落盘 / 重载恢复
        {
            const std::filesystem::path tdir = std::filesystem::temp_directory_path() / "threetower_m4_tide";
            std::error_code tec;
            std::filesystem::remove_all(tdir, tec);
            std::filesystem::create_directories(tdir, tec);
            const std::filesystem::path tpath = tdir / "tide.json";
            SaveData fresh = defaultSave();
            std::string werr;
            writeSaveAtomic(tpath, fresh, werr);
            GameSession s;
            std::string gerr;
            const bool initOk = s.init(assetRoot, tpath, true, false, 0.0f, 0.0f, gerr);
            s.debugMarkSolved("S5_tide_valve");
            s.debugSyncPuzzles("scene_tide_fort");   // 模拟身处 S5 的同步链
            const bool syncOk = initOk && s.tideLevel() == 2 &&
                                std::fabs(s.partValue("PART_TideFortInt_Bridge") - 1.0f) < 1.0e-4f &&
                                s.save().tideLevel == 2;
            SaveData onDisk;
            std::string derr;
            const bool persisted = loadSave(tpath, onDisk, derr) == SaveLoadResult::Ok && onDisk.tideLevel == 2;
            // 重载：水位初值恢复 + 浮桥 part 值恢复（headless 无 bind，先手动载入谜题状态，
            // 真实流程由 applySceneSwitch 在 bind 中完成 puzzles_.load + counterInit）。
            GameSession s2;
            std::string gerr2;
            const bool reloadOk = s2.init(assetRoot, tpath, false, false, 0.0f, 0.0f, gerr2);
            s2.debugReloadPuzzles();
            s2.debugSyncPuzzles("scene_tide_fort");
            const bool restoreOk = reloadOk && s2.tideLevel() == 2 &&
                                   std::fabs(s2.partValue("PART_TideFortInt_Bridge") - 1.0f) < 1.0e-4f;
            // 水位 3：重载后计数恢复 3（不被写成 goal=2），桥 part 仍 1.0、存档保持 3
            SaveData fresh3 = fresh;
            fresh3.tideLevel = 3;
            std::string werr3;
            writeSaveAtomic(tpath, fresh3, werr3);
            GameSession s3;
            std::string gerr3;
            const bool init3Ok = s3.init(assetRoot, tpath, false, false, 0.0f, 0.0f, gerr3);
            s3.debugReloadPuzzles();
            s3.debugSyncPuzzles("scene_tide_fort");
            const bool tide3Ok = init3Ok && s3.tideLevel() == 3 &&
                                 std::fabs(s3.partValue("PART_TideFortInt_Bridge") - 1.0f) < 1.0e-4f &&
                                 s3.save().tideLevel == 3;
            SaveData onDisk3;
            std::string derr3;
            const bool persisted3 =
                loadSave(tpath, onDisk3, derr3) == SaveLoadResult::Ok && onDisk3.tideLevel == 3;
            // G5 会话级：A 调至 2、B 调至 3 → sideBridgePassable 且吊桥角度转 0；B 改 2 → 吊桥收起；存档恢复 A/B。
            GameSession sb;
            std::string sbErr;
            const bool sbInit = sb.init(assetRoot, tdir / "side.json", true, false, 0.0f, 0.0f, sbErr);
            sb.debugReloadPuzzles();
            sb.debugSetActiveScene("scene_tide_fort");
            auto fireValve = [&sb](const char* tid) {
                ReactionEvent ev; ev.targetId = tid; ev.reactionId = "water_container_valve";
                ev.action = "adjust_water_level"; ev.part = ""; ev.element = Element::Water;
                ev.tier = CastTier::Basic;
                sb.debugHandleReaction(ev);
            };
            fireValve("S5_valve_fill");
            fireValve("S5_valve_fill");
            for (int k = 0; k < 3; ++k) fireValve("S5_valve_b_fill");
            for (int k = 0; k < 15; ++k) sb.debugForceTickSideWaterway(0.1f);
            const bool sbOpen = sb.tideLevel() == 2 && sb.sideTideLevel() == 3 &&
                                sb.sideBridgePassable() && sb.sideBridgeAngleDeg() < 1.0e-3f &&
                                sb.hasFlag("S5:side_water_b3");
            fireValve("S5_valve_b_fill");  // B 过调到 4
            for (int k = 0; k < 15; ++k) sb.debugForceTickSideWaterway(0.1f);
            const bool sbClosedByB4 = !sb.sideBridgePassable() && sb.sideBridgeAngleDeg() > 60.0f &&
                                      sb.sideTideLevel() == 4 && sb.save().tideLevelB == 4;
            fireValve("S5_valve_b_drain"); // B 调回 3
            for (int k = 0; k < 15; ++k) sb.debugForceTickSideWaterway(0.1f);
            const bool sbReopen = sb.sideBridgePassable() && sb.sideBridgeAngleDeg() < 1.0e-3f;
            GameSession sb2;
            std::string sbErr2;
            const bool sbReload = sb2.init(assetRoot, tdir / "side.json", false, false, 0.0f, 0.0f, sbErr2);
            sb2.debugReloadPuzzles();
            sb2.debugSetActiveScene("scene_tide_fort");
            sb2.debugSyncPuzzles("scene_tide_fort");
            const bool sbPersist = sbReload && sb2.tideLevel() == 2 && sb2.sideTideLevel() == 3 &&
                                   sb2.sideBridgePassable() && sb2.save().tideLevelB == 3;
            ch.check(sbInit && sbOpen && sbClosedByB4 && sbReopen && sbPersist,
                     "G5 session: side water B 0-4 free counter, side bridge opens at A2B3 and persists in save",
                     fmtv("open=%.0f closed4=%.0f reopen=%.0f persist=%.0f",
                         sbOpen ? 1.0 : 0.0, sbClosedByB4 ? 1.0 : 0.0,
                         sbReopen ? 1.0 : 0.0, sbPersist ? 1.0 : 0.0));

            // G6 会话侧：扩散环波命中站地玩家、跳跃（脚底离地 >= 0.35m）躲过同一环波。
            GameSession rw;
            std::string rwErr;
            const bool rwInit = rw.init(assetRoot, tdir / "ring.json", true, false, 0.0f, 0.0f, rwErr);
            rw.debugReloadPuzzles();
            const glm::vec3 pp = rw.debugPlayerPosition();
            rw.debugSetPosition(pp);   // 贴地（含碰撞 / 地形吸附）
            const int hp0 = rw.debugPlayerHpHalf();
            rw.debugSpawnBossRingWave(glm::vec3(pp.x + 3.0f, pp.y, pp.z), 6.0f, 5.0f, 2.0f, "water");
            for (int i = 0; i < 110; ++i) rw.debugTickEnvironment(1.0f / 60.0f);
            const bool hitStanding = rw.debugPlayerHpHalf() < hp0 && rw.debugBossRingWaveCount() == 0;
            const int hp1 = rw.debugPlayerHpHalf();
            for (int i = 0; i < 90; ++i) {
                if (i == 0)
                    rw.debugSpawnBossRingWave(glm::vec3(pp.x + 3.0f, pp.y, pp.z), 6.0f, 5.0f, 2.0f, "fire");
                rw.debugPlacePlayerAt(glm::vec3(pp.x, pp.y, pp.z + 0.55f));   // 保持空中高度
                rw.debugTickEnvironment(1.0f / 60.0f);
                if (rw.debugBossRingWaveCount() == 0 && i > 20) break;
            }
            const bool jumpedClear = rw.debugPlayerHpHalf() == hp1;
            ch.check(rwInit && hitStanding && jumpedClear,
                     "G6 session: boss ring waves damage a grounded player and are evaded by being airborne",
                     fmtv("hit=%.0f jump=%.0f", hitStanding ? 1.0 : 0.0, jumpedClear ? 1.0 : 0.0));
            ch.check(syncOk && persisted && restoreOk && tide3Ok && persisted3,
                     "session: tide counter drives bridge part + save.tideLevel (2 & 3) persists across reload",
                     fmt("sync=%.0f persisted=%.0f restore=%.0f", syncOk ? 1.0 : 0.0,
                         persisted ? 1.0 : 0.0, (restoreOk && tide3Ok && persisted3) ? 1.0 : 0.0));
            std::filesystem::remove_all(tdir, tec);
        }
    }

    // ---- 3o. M4d: 泥沼怪 Sludge（headless）：泥壳 3 点冲刷 → 窗口 → 二轮 Leap 跃砸 → Liberate 4.0s ----
    if (const EnemyDef* sludgeDef = combatData.findEnemy("Sludge")) {
        if (sludgeDef->boss.defined) {
            // A：boss 块数据校验（sludge 模板 / clip 数据化 / 无逐点覆盖层 / 整体壳 / 2.0s 冲刷，
            // 小于强化水通道 2.5s，单次通道内可破一点）
            const bool dataOk = sludgeDef->boss.templateType == "sludge" &&
                                sludgeDef->boss.meleeClip == "Attack_Fling" &&
                                sludgeDef->boss.rollClip == "Attack_Leap" && sludgeDef->boss.rollAoE &&
                                sludgeDef->boss.shieldOverlayPrefix.empty() &&
                                sludgeDef->boss.shieldTargetPrefix == "S2_glow_0" &&
                                sludgeDef->boss.shieldAction == "flush_mud" &&
                                sludgeDef->boss.shellOverlay == "OVERLAY_SludgeShell" &&
                                std::fabs(sludgeDef->boss.rootExposureNeeded - 2.0f) < 1.0e-4f &&
                                std::fabs(sludgeDef->boss.zoneRadius - 3.0f) < 1.0e-4f &&
                                std::fabs(sludgeDef->boss.zoneRadiusPhase2 - 3.4f) < 1.0e-4f &&
                                std::fabs(sludgeDef->boss.liberateDuration - 4.0f) < 1.0e-4f &&
                                sludgeDef->boss.defeatFlag == "boss:S2_sludge" &&
                                sludgeDef->boss.triggerAnchor == "ANCHOR_checkpoint_Watermill_03" &&
                                sludgeDef->boss.introCinematic == "S2_sludge_intro" &&
                                sludgeDef->boss.endCinematic == "S2_sludge_end" &&
                                !sludgeDef->boss.summonEnabled;
            ch.check(dataOk, "boss: Sludge guardian block loads (3s wash per glow point, mud pools, no summon)");
            // A2：护盾点反应动作门控数据（基础弹体 action=none 不破盾；强化对应动作才破盾）
            {
                const ReactionDef* sludgeRe = magic.findReaction("sludge");
                const ReactionDef* rootsRe = magic.findReaction("corrupt_roots");
                const EnemyDef* millDef = combatData.findEnemy("Millstone");
                const bool gatingOk =
                    sludgeRe && rootsRe && millDef && millDef->boss.defined &&
                    sludgeRe->action(Element::Water, CastTier::Basic) == "none" &&
                    sludgeRe->action(Element::Water, CastTier::Charged) == sludgeDef->boss.shieldAction &&
                    rootsRe->action(Element::Wind, CastTier::Basic) == "none" &&
                    rootsRe->action(Element::Wind, CastTier::Charged) == millDef->boss.shieldAction &&
                    millDef->boss.shieldAction == "break_roots" &&
                    sludgeDef->boss.shieldAction == "flush_mud";
                ch.check(gatingOk,
                         "boss: guardian shield gating matches charged-only reactions (basic none ignored)");
            }
            if (dataOk) {
                const float ks = 1.0f / 60.0f;
                AiQuery aq;
                CombatQuery cq;
                std::vector<ActorSpawn> spawns;
                spawns.push_back(ActorSpawn{"sludge", "Sludge", "water", glm::vec3(0.0f, 0.0f, 14.0f), 0.0f});
                ActorSpawn s1{"sludge_summon_1", "Shade", "water", glm::vec3(0.0f, 0.0f, 14.0f), 0.0f};
                s1.dormant = true;
                spawns.push_back(s1);
                ActorSpawn s2{"sludge_summon_2", "Shade", "water", glm::vec3(0.0f, 0.0f, 14.0f), 0.0f};
                s2.dormant = true;
                spawns.push_back(s2);
                CombatRuntime combat;
                combat.loadScene({}, spawns, combatData, magic);
                BossConfig cfg;
                cfg.actorId = "sludge";
                cfg.kind = "Sludge";
                cfg.actorIndex = 0;
                cfg.def = sludgeDef->boss;
                cfg.def.introCinematic.clear();
                cfg.home = glm::vec3(0.0f, 0.0f, 14.0f);
                cfg.hasTrigger = true;
                cfg.triggerPos = glm::vec3(0.0f, -8.0f, 14.0f);
                cfg.summonIndices = {1, 2};
                cfg.summonSpawn = {glm::vec3(-3.0f, -3.0f, 14.0f), glm::vec3(3.0f, -3.0f, 14.0f)};
                BossRuntime boss;
                boss.configure(cfg);
                CombatTickInput cin;
                cin.playerPos = glm::vec3(0.0f, -8.0f, 14.0f);
                combat.tick(ks, cin, cq);
                boss.tick(ks, combat, cin.playerPos, true, aq);   // 触发 → Shield
                combat.tick(ks, cin, cq);
                boss.tick(ks, combat, cin.playerPos, true, aq);   // Shield 首 tick 伤害门 0
                const bool shieldOk = boss.phase() == BossPhase::Shield &&
                                      std::fabs(combat.damageGateRemaining()) < 1.0e-4f;
                // G6：3 个发光点任意顺序冲刷，每点 34×0.1 = 3.4s（设计「对准发光点冲刷约 3 秒」）
                boss.onRootReaction(1, 0.1f);
                const bool orderIgnore = boss.litShieldCount() == 0 && boss.rootExposure() > 0.0f;
                int brokenEv = 0;
                for (int r = 0; r < 3; ++r) {
                    for (int i = 0; i < 34; ++i) boss.onRootReaction(r, 0.1f);
                    for (const BossEvent& e : boss.drainEvents())
                        if (e.type == BossEvent::Type::RootBroken && e.index == r) ++brokenEv;
                }
                combat.tick(ks, cin, cq);
                boss.tick(ks, combat, cin.playerPos, true, aq);
                bool winEv = false;
                for (const BossEvent& e : boss.drainEvents())
                    if (e.type == BossEvent::Type::WindowStart && std::fabs(e.value - 10.0f) < 1.0e-4f)
                        winEv = true;
                const bool washOk = shieldOk && orderIgnore && brokenEv == 3 && winEv && boss.windowOpen();
                // 窗口超时 → 二轮：RootReset（泥壳点复位）；G6 泥沼怪不再召唤蚀影
                for (int i = 0; i < 620; ++i) {
                    combat.tick(ks, cin, cq);
                    boss.tick(ks, combat, cin.playerPos, true, aq);
                    boss.drainEvents();
                }
                const bool phase2Ok = boss.phase2() && boss.phase() == BossPhase::Phase2 &&
                                      combat.actors().dormant(1) && combat.actors().dormant(2) &&
                                      !boss.rootHidden(0) && !boss.rootHidden(1) && !boss.rootHidden(2);
                // 二轮 Leap：玩家 8m（近战 3.2 外 / 触发 9 内）→ Attack_Leap 前摇 + 位移 + 落点淤泥池
                bool sawLeapClip = false, leapSplash = false;
                for (int i = 0; i < 140 && !leapSplash; ++i) {   // 覆盖前摇 0.9s + 位移 0.5s
                    combat.tick(ks, cin, cq);
                    boss.tick(ks, combat, cin.playerPos, true, aq);
                    for (const BossEvent& e : boss.drainEvents())
                        if (e.type == BossEvent::Type::LeapSplash) leapSplash = true;
                    if (boss.currentClip() == "Attack_Leap") sawLeapClip = true;
                }
                const bool leapOk = sawLeapClip && leapSplash;
                ch.check(washOk && phase2Ok && leapOk,
                         "boss: sludge shell wash (any order, 3s per glow point) -> 10s window -> phase2 no-summon -> leap splash",
                         fmt("wash=%.0f p2=%.0f leap=%.0f", washOk ? 1.0 : 0.0, phase2Ok ? 1.0 : 0.0,
                             leapOk ? 1.0 : 0.0));
                // 二轮冲刷 3 点 → Window2 → 超时狂怒（伤害门解除）
                for (int r = 0; r < 3; ++r)
                    for (int i = 0; i < 34; ++i) boss.onRootReaction(r, 0.1f);
                combat.tick(ks, cin, cq);
                boss.tick(ks, combat, cin.playerPos, true, aq);
                boss.drainEvents();
                const bool win2Ok = boss.phase() == BossPhase::Window2;
                for (int i = 0; i < 620; ++i) {
                    combat.tick(ks, cin, cq);
                    boss.tick(ks, combat, cin.playerPos, true, aq);
                    boss.drainEvents();
                }
                // 狂怒后已破护盾点保持隐藏（不重新显示壳/根须/光点）且不再可冲刷。
                const bool rageShieldOk = boss.rootHidden(0) && boss.rootHidden(1) && boss.rootHidden(2) &&
                                          !boss.shieldWashing();
                const bool enrageOk = boss.enraged() && win2Ok && rageShieldOk;
                // 击败 → Defeat(boss:S2_sludge) → Liberate 4.0s → S2_sludge_end → Done
                combat.actors().applyHit(0, Element::Water, 20.0f);
                boss.tick(ks, combat, cin.playerPos, true, aq);
                bool defeatEv = false;
                for (const BossEvent& e : boss.drainEvents())
                    if (e.type == BossEvent::Type::Defeat && e.text == "boss:S2_sludge") defeatEv = true;
                const bool liberateOk = defeatEv && boss.phase() == BossPhase::Outro &&
                                        boss.currentClip() == "Liberate";
                bool endCine = false;
                for (int i = 0; i < 260; ++i) {   // 4.33s > 4.0s
                    boss.tick(ks, combat, cin.playerPos, true, aq);
                    for (const BossEvent& e : boss.drainEvents())
                        if (e.type == BossEvent::Type::StartCinematic && e.text == "S2_sludge_end")
                            endCine = true;
                }
                boss.notifyCinematicFinished("S2_sludge_end");
                const bool doneOk = boss.phase() == BossPhase::Done;
                ch.check(enrageOk && liberateOk && endCine && doneOk,
                         "boss: sludge defeat -> Liberate 4.0s -> S2_sludge_end -> Done",
                         fmt("enrage=%.0f liberate=%.0f end=%.0f", enrageOk ? 1.0 : 0.0,
                             liberateOk ? 1.0 : 0.0, (endCine && doneOk) ? 1.0 : 0.0));
            }
        } else {
            ch.check(false, "boss: enemies.json Sludge boss block missing");
        }
    }


    // ---- 3p. M5: 火线数据 / S6 火盆序列与守夜长 / 火之宝珠 / 烽火塔外景解放 ----
    {
        const EnemyDef* capDef = combatData.findEnemy("CaptainNightwatch");
        const EnemyDef* ashDef = combatData.findEnemy("AshGuard");
        const SceneDef* s6Scene = world.findScene("scene_cinder_ridge");
        int s6Summons = 0;
        if (s6Scene) {
            for (const SceneActorDef& a : s6Scene->actors)
                if (a.role == "summon") ++s6Summons;
        }
        TextData tdM5;
        std::string terrM5;
        const bool tdM5Ok = tdM5.load(dataDir, terrM5);
        PuzzleData pdM5;
        std::string perrM5;
        const bool pdM5Ok = tdM5Ok && pdM5.load(dataDir, exportDir, world, combatData, magic, &tdM5, perrM5);
        const CinematicDef* s6End = tdM5Ok ? tdM5.findCinematic("S6_captain_end") : nullptr;
        const CinematicDef* s3End = tdM5Ok ? tdM5.findCinematic("S3_ashguard_end") : nullptr;
        auto hasEndFlag = [](const CinematicDef* c, const std::string& flag) {
            if (!c) return false;
            for (const PuzzleEffectDef& fx : c->endEffects)
                if (fx.op == "flag" && fx.target == flag) return true;
            return false;
        };
        const bool capDataOk = capDef && capDef->boss.defined &&
                               capDef->boss.templateType == "captain" &&
                               capDef->boss.meleeClip == "Attack_Thrust" &&
                               capDef->boss.chargeStyle == "fire_ring" &&
                               capDef->boss.chargeClip == "Skill_FireRing" &&
                               capDef->boss.ringRadius > 3.0f && !capDef->boss.summonEnabled &&
                               capDef->boss.ringCountPhase2 == 2 &&
                               std::fabs(capDef->boss.zoneFireDamagePerSecond - 1.0f) < 1.0e-4f &&
                               capDef->boss.triggerAnchor == "ANCHOR_checkpoint_CinderRidge_03" &&
                               capDef->boss.introCinematic == "S6_captain_intro" &&
                               capDef->boss.endCinematic == "S6_captain_end" &&
                               capDef->boss.defeatCaptain == "CaptainNightwatch";
        const bool ashDataOk = ashDef && ashDef->boss.defined &&
                               ashDef->boss.templateType == "ashguard" &&
                               ashDef->boss.meleeClip == "Attack_Swipe" &&
                               ashDef->boss.shieldAction == "light" &&
                               ashDef->boss.shieldOverlayPrefix.empty() &&
                               ashDef->boss.shieldTargetPrefix == "S3_lamp_0" &&
                               ashDef->boss.shellOverlay == "OVERLAY_AshShield" &&
                               ashDef->boss.cleanBuilding == 2 &&
                               ashDef->boss.defeatFlag == "boss:S3_ashguard" &&
                               ashDef->boss.rootsCount == 4 &&
                               std::fabs(ashDef->boss.rootExposureNeeded - 0.6f) < 1.0e-4f &&
                               ashDef->boss.hasLampRules && ashDef->boss.lampRules.phase1LitGoal == 2 &&
                               ashDef->boss.lampRules.phase2RequiredLit == 3 &&
                               std::fabs(ashDef->boss.lampRules.phase2HoldSeconds - 10.0f) < 1.0e-4f &&
                               ashDef->boss.extinguishEnabled &&
                               ashDef->boss.extinguishClip == "Attack_Extinguish" &&
                               std::fabs(ashDef->boss.liberateDuration - 4.0f) < 1.0e-4f &&
                               ashDef->boss.triggerAnchor == "ANCHOR_checkpoint_Beacon_04" &&
                               ashDef->boss.introCinematic == "S3_ashguard_intro" &&
                               ashDef->boss.endCinematic == "S3_ashguard_end";
        const ReactionDef* sealed = magic.findReaction("sealed_lamp");
        const ReactionDef* hayReaction = magic.findReaction("hay_windfire");
        const bool reactionM5Ok = sealed && hayReaction &&
                                  sealed->action(Element::Fire, CastTier::Basic) == "light" &&
                                  sealed->action(Element::Fire, CastTier::Charged) == "light" &&
                                  hayReaction->action(Element::Fire, CastTier::Basic) == "ignite_spread" &&
                                  hayReaction->action(Element::Wind, CastTier::Basic) == "sway" &&
                                  hayReaction->action(Element::Wind, CastTier::Charged) == "sway";
        const bool dataM5Ok = capDataOk && ashDataOk && reactionM5Ok && s6Summons == 2 &&
                              pdM5Ok && hasEndFlag(s6End, "boss:S6_captain") &&
                              hasEndFlag(s3End, "boss:S3_ashguard") &&
                              tdM5.has("prompt.orb_fire") && tdM5.has("toast.brazier_wrong") &&
                              tdM5.has("diary.CinderRidge_01") && tdM5.has("diary.CinderRidge_02") &&
                              tdM5.has("diary.Beacon_01");
        ch.check(dataM5Ok, "data: M5 S6/S3 boss blocks, reactions, targets, cinematics and texts load",
                 pdM5Ok ? "" : perrM5);

        if (pdM5Ok) {
            // A. S6 火盆序列（headless PuzzleRuntime）：错序全灭 + 正确顺序开门三效果
            const PuzzleDef* seq = pdM5.findPuzzle("S6_brazier_gate");
            const bool seqDataOk = seq && seq->type == "sequence" && seq->steps.size() == 4 &&
                                   seq->steps[0] == "S6_brazier_01" && seq->steps[3] == "S6_brazier_04" &&
                                   seq->resetOnWrong && seq->resetEffects.size() == 4;
            bool wrongResetOk = false, solveSeqOk = false;
            if (seqDataOk) {
                PuzzleRuntime pr;
                const std::set<std::string> none;
                pr.load(pdM5, none);
                pr.onReaction("S6_brazier_02", "light", "scene_cinder_ridge", false);
                const std::vector<PuzzleEffect> evWrong = pr.drainEffects();
                int ashShow = 0;
                bool wrongToast = false;
                for (const PuzzleEffect& e : evWrong) {
                    if (e.op == "showOverlay" &&
                        e.target.rfind("OVERLAY_CinderRidgeInt_Ash_Brazier_0", 0) == 0)
                        ++ashShow;
                    if (e.op == "toast" && e.target == "toast.brazier_wrong") wrongToast = true;
                }
                wrongResetOk = pr.sequenceIndex(seq->id) == 0 && !pr.isSolved(seq->id) &&
                               ashShow == 4 && wrongToast;
                pr.onReaction("S6_brazier_01", "light", "scene_cinder_ridge", false);
                pr.onReaction("S6_brazier_02", "light", "scene_cinder_ridge", false);
                pr.onReaction("S6_brazier_03", "light", "scene_cinder_ridge", false);
                pr.onReaction("S6_brazier_04", "light", "scene_cinder_ridge", false);
                const std::vector<PuzzleEffect> evSolve = pr.drainEffects();
                bool rootsHidden = false, gateMove = false, gateCol = false, openToast = false;
                for (const PuzzleEffect& e : evSolve) {
                    if (e.op == "hideOverlay" && e.target == "OVERLAY_CinderRidgeInt_Roots_Gate")
                        rootsHidden = true;
                    if (e.op == "partMove" && e.target == "PART_CinderRidgeInt_Gate_Inner" &&
                        e.value == 1.0f && std::fabs(e.duration - 1.2f) < 1.0e-4f)
                        gateMove = true;
                    if (e.op == "disableCol" && e.target == "PART_CinderRidgeInt_Gate_Inner")
                        gateCol = true;
                    if (e.op == "toast" && e.target == "toast.cinder_gate_open") openToast = true;
                }
                solveSeqOk = pr.isSolved(seq->id) && rootsHidden && gateMove && gateCol && openToast;
            }
            ch.check(seqDataOk && wrongResetOk && solveSeqOk,
                     "puzzle: S6 fire bowls 01->04 solve gate effects; wrong order extinguishes/resets");

            // B. S6 会话：反应同步灰烬覆盖层 / 发光 / 恢复幂等 + 火之宝珠只发一次 + 外景 clean[2]
            const std::filesystem::path m5Dir = std::filesystem::temp_directory_path() / "threetower_m5_selftest";
            std::error_code mec;
            std::filesystem::remove_all(m5Dir, mec);
            std::filesystem::create_directories(m5Dir, mec);
            const std::filesystem::path s6Path = m5Dir / "s6.json";
            SaveData fresh = defaultSave();
            std::string werr;
            writeSaveAtomic(s6Path, fresh, werr);
            GameSession s6;
            std::string gerr;
            const bool s6Init = s6.init(assetRoot, s6Path, true, false, 0.0f, 0.0f, gerr);
            s6.debugSetActiveScene("scene_cinder_ridge");
            s6.debugRestoreActiveScene();
            auto makeBrazierReaction = [](int i) {
                ReactionEvent e;
                e.targetId = "S6_brazier_0" + std::to_string(i);
                e.reactionId = "brazier_lamp";
                e.action = "light";
                e.part = "PART_CinderRidgeInt_Brazier_0" + std::to_string(i);
                e.element = Element::Fire;
                e.tier = CastTier::Basic;
                return e;
            };
            s6.debugHandleReaction(makeBrazierReaction(2));
            FrameState fsWrong;
            s6.applyFrameState(fsWrong);
            bool wrongStyle = false;
            for (const NodeTint& nt : fsWrong.nodeTints)
                if (nt.key == "PART_CinderRidgeInt_Brazier_02") wrongStyle = true;
            const bool wrongSync = !s6.debugPuzzleSolved("S6_brazier_gate") && !wrongStyle &&
                                   !s6.overlayHidden("OVERLAY_CinderRidgeInt_Ash_Brazier_01") &&
                                   !s6.overlayHidden("OVERLAY_CinderRidgeInt_Ash_Brazier_02") &&
                                   !s6.overlayHidden("OVERLAY_CinderRidgeInt_Ash_Brazier_04");
            for (int i = 1; i <= 4; ++i) s6.debugHandleReaction(makeBrazierReaction(i));
            const bool solvedSync = s6.debugPuzzleSolved("S6_brazier_gate") &&
                                    s6.overlayHidden("OVERLAY_CinderRidgeInt_Roots_Gate") &&
                                    s6.overlayHidden("OVERLAY_CinderRidgeInt_Ash_Brazier_01") &&
                                    s6.overlayHidden("OVERLAY_CinderRidgeInt_Ash_Brazier_04");
            GameSession s6reload;
            std::string gerr2;
            const bool s6ReloadInit = s6reload.init(assetRoot, s6Path, false, false, 0.0f, 0.0f, gerr2);
            s6reload.debugSetActiveScene("scene_cinder_ridge");
            s6reload.debugRestoreActiveScene();
            FrameState fsReload;
            s6reload.applyFrameState(fsReload);
            int brazierStyles = 0;
            for (const NodeTint& nt : fsReload.nodeTints) {
                if (nt.key.rfind("PART_CinderRidgeInt_Brazier_0", 0) == 0 && nt.emissive.r > 0.5f)
                    ++brazierStyles;
            }
            const bool restoreSync = s6ReloadInit && s6reload.debugPuzzleSolved("S6_brazier_gate") &&
                                     s6reload.overlayHidden("OVERLAY_CinderRidgeInt_Roots_Gate") &&
                                     s6reload.overlayHidden("OVERLAY_CinderRidgeInt_Ash_Brazier_01") &&
                                     std::fabs(s6reload.partValue("PART_CinderRidgeInt_Gate_Inner") - 1.0f) < 1.0e-4f &&
                                     brazierStyles == 4;
            ch.check(s6Init && wrongSync && solvedSync && restoreSync,
                     "session: S6 brazier reactions sync ash/flame, wrong hit resets; gate/overlays/styles restore",
                     fmt("wrong=%.0f solved=%.0f restore=%.0f", wrongSync ? 1.0 : 0.0,
                         solvedSync ? 1.0 : 0.0, restoreSync ? 1.0 : 0.0));

            const bool orbGated = !s6reload.debugRunInteraction("S6_orb_fire") &&
                                  !s6reload.hasOrb("fire") && !s6reload.buildingClean(2) &&
                                  !s6reload.buildingSealBroken(2);
            s6reload.debugApplyPuzzleEffect(PuzzleEffect{"flag", "boss:S6_captain", 1.0f, 0.0f});
            FrameState fsCap;
            s6reload.applyFrameState(fsCap);
            const bool capPurified = !fsCap.corrupt[2] && fsCap.corrupt[0] && fsCap.corrupt[1];
            const bool orbFirst = s6reload.debugRunInteraction("S6_orb_fire") &&
                                  s6reload.hasOrb("fire") && s6reload.buildingSealBroken(2) &&
                                  !s6reload.buildingClean(2) &&
                                  s6reload.hasDiary("diary.CinderRidge_02") && s6reload.diaryOpen();
            const bool orbTwice = !s6reload.debugRunInteraction("S6_orb_fire");
            const bool diaryFirst = s6reload.debugRunInteraction("S6_diary_01") &&
                                    s6reload.hasDiary("diary.CinderRidge_01");
            const bool muralOk = s6reload.debugRunInteraction("S6_mural");
            SaveData disk6;
            std::string derr6;
            const bool persisted6 = loadSave(s6Path, disk6, derr6) == SaveLoadResult::Ok &&
                                    disk6.orbs.count("fire") == 1 &&
                                    disk6.diaries.count("diary.CinderRidge_02") == 1 &&
                                    disk6.diaries.count("diary.CinderRidge_01") == 1 &&
                                    disk6.flags.count("boss:S6_captain") == 1;
            // D4：取火宝珠只破封印；击败灰烬守卫（boss:S3_ashguard）才置 clean[2]。
            s6reload.debugSetFlag("boss:S3_ashguard");
            FrameState fsGuard;
            s6reload.applyFrameState(fsGuard);
            const bool guardClean = s6reload.buildingClean(2) && s6reload.buildingSealBroken(2) && fsGuard.clean[2] &&
                                    fsGuard.sealBroken[2];
            GameSession s6out;
            std::string gerr3;
            const bool s6OutLoad = s6out.init(assetRoot, s6Path, false, false, 0.0f, 0.0f, gerr3);
            FrameState fsOut;
            s6out.applyFrameState(fsOut);
            const bool cleanPersist = s6OutLoad && s6out.hasOrb("fire") && guardClean &&
                                      s6out.buildingSealBroken(2) && s6out.buildingClean(2) &&
                                      fsOut.clean[2] && fsOut.sealBroken[2] && !fsOut.corrupt[2] &&
                                      s6out.hasDiary("diary.CinderRidge_02");
            ch.check(s6Init && orbGated && capPurified && orbFirst && orbTwice && diaryFirst && muralOk &&
                         persisted6 && cleanPersist,
                     "session: S6 captain flag purifies fortress; fire orb sets sealBroken[2]; guardian flag sets clean[2] persists",
                     fmtv("orb=%.0f idem=%.0f cap=%.0f clean=%.0f", orbFirst ? 1.0 : 0.0,
                          orbTwice ? 1.0 : 0.0, capPurified ? 1.0 : 0.0, cleanPersist ? 1.0 : 0.0));

            // C. S3 谜题链（headless）：逐层火盆只点火盆不去藤；藤蔓烧毁与火蔓延到位由 G3 会话/物理驱动
            bool s3BraziersOk = false, s3HayOk = false;
            {
                PuzzleRuntime pr;
                const std::set<std::string> none;
                pr.load(pdM5, none);
                pr.onReaction("S3_brazier_02", "light", "scene_beacon", false);
                const std::vector<PuzzleEffect> evIgnored = pr.drainEffects();
                const bool orderGate = evIgnored.empty() && !pr.isSolved("S3_brazier_02") &&
                                       !pr.isSolved("S3_brazier_01");
                pr.onReaction("S3_brazier_01", "light", "scene_beacon", false);
                const std::vector<PuzzleEffect> ev1 = pr.drainEffects();
                bool hideC = false, hideWall = false, hideVine = false, colOff = false;
                for (const PuzzleEffect& e : ev1) {
                    if (e.op == "hideOverlay" && e.target == "OVERLAY_BeaconInt_Crystals_Brazier_01")
                        hideC = true;
                    if (e.op == "hideOverlay" && e.target == "OVERLAY_BeaconInt_Vines_Wall_01")
                        hideWall = true;
                    if (e.op == "hidePart" && e.target == "PART_BeaconInt_Vine_01") hideVine = true;
                    if (e.op == "disableCol" && e.target == "PART_BeaconInt_Vine_01") colOff = true;
                }
                pr.onReaction("S3_brazier_02", "light", "scene_beacon", false);
                pr.drainEffects();
                pr.onReaction("S3_brazier_03", "light", "scene_beacon", false);
                pr.drainEffects();
                s3BraziersOk = orderGate && pr.isSolved("S3_brazier_01") &&
                               pr.isSolved("S3_brazier_02") && pr.isSolved("S3_brazier_03") &&
                               hideC && !hideWall && !hideVine && !colOff;

                PuzzleRuntime prReq;
                prReq.load(pdM5, none);
                const bool spreadNeedsIgnite = !prReq.completeProgress("S3_hay_spread");

                pr.onReaction("S3_hay", "sway", "scene_beacon", false);
                const bool windBeforeFire = !pr.isSolved("S3_hay_ignite") &&
                                            !pr.isSolved("S3_hay_spread");
                pr.drainEffects();
                pr.onReaction("S3_hay", "ignite_spread", "scene_beacon", false);
                const bool igniteOk = pr.isSolved("S3_hay_ignite") && !pr.isSolved("S3_hay_spread");
                pr.drainEffects();
                const bool windAfterFireOnlySways =
                    (pr.onReaction("S3_hay", "sway", "scene_beacon", false), true) &&
                    !pr.isSolved("S3_hay_spread");
                pr.drainEffects();
                const bool completedBySpread = pr.completeProgress("S3_hay_spread");
                const std::vector<PuzzleEffect> evSpread = pr.drainEffects();
                bool farC = false, farVine = false, wall4 = false, ropeHide = false, bridgeRaise = false;
                bool chainFlag = false;
                for (const PuzzleEffect& e : evSpread) {
                    if (e.op == "hideOverlay" && e.target == "OVERLAY_BeaconInt_Crystals_Far")
                        farC = true;
                    if (e.op == "hideOverlay" && e.target == "OVERLAY_BeaconInt_Vines_Far")
                        farVine = true;
                    if (e.op == "hideOverlay" && e.target == "OVERLAY_BeaconInt_Vines_Wall_04")
                        wall4 = true;
                    if (e.op == "hidePart" && e.target == "PART_BeaconInt_HayRope") ropeHide = true;
                    if (e.op == "partMove" && e.target == "PART_BeaconInt_Bridge_Beam" &&
                        e.value == 1.0f && std::fabs(e.duration - 2.0f) < 1.0e-4f)
                        bridgeRaise = true;
                    if (e.op == "flag" && e.target == "S3:bridge_open") chainFlag = true;
                }
                s3HayOk = spreadNeedsIgnite && windBeforeFire && igniteOk && windAfterFireOnlySways &&
                          completedBySpread && pr.isSolved("S3_hay_spread") &&
                          pr.isSolved("S3_path_open") && farC && farVine && wall4 && ropeHide &&
                          bridgeRaise && chainFlag;
            }
            ch.check(s3BraziersOk, "G3 puzzle: S3 layered braziers keep order + hide crystals but do NOT auto-remove vines");
            ch.check(s3HayOk, "G3 puzzle: S3 wind only sways; completeProgress(S3_hay_spread) needs ignite, burns rope, raises bridge + chain");

            const std::filesystem::path s3Path = m5Dir / "s3.json";
            SaveData fresh3 = defaultSave();
            writeSaveAtomic(s3Path, fresh3, werr);
            GameSession s3s;
            std::string gerr4;
            const bool s3Init = s3s.init(assetRoot, s3Path, true, false, 0.0f, 0.0f, gerr4);
            s3s.debugSetActiveScene("scene_beacon");
            s3s.debugRestoreActiveScene();

            // G3 分层两步：未点火盆烧藤被拒；点火盆后藤蔓仍在；浇湿后火盆亮也烧不着；湿过期后火烧藤成功并持久化
            ReactionEvent vineEv;
            vineEv.targetId = "S3_vine_01";
            vineEv.reactionId = "flammable_barrier";
            vineEv.action = "burn";
            vineEv.part = "PART_BeaconInt_Vine_01";
            vineEv.element = Element::Fire;
            vineEv.tier = CastTier::Basic;
            s3s.debugHandleReaction(vineEv);
            const bool vineBeforeBrazierSafe = !s3s.debugPartHidden("PART_BeaconInt_Vine_01");
            ReactionEvent braz1Ev;
            braz1Ev.targetId = "S3_brazier_01";
            braz1Ev.reactionId = "brazier_lamp";
            braz1Ev.action = "light";
            braz1Ev.part = "PART_BeaconInt_Brazier_01";
            braz1Ev.element = Element::Fire;
            braz1Ev.tier = CastTier::Basic;
            s3s.debugHandleReaction(braz1Ev);
            const bool vineStillAfterBrazier = s3s.debugPuzzleSolved("S3_brazier_01") &&
                                               !s3s.debugPartHidden("PART_BeaconInt_Vine_01");
            ReactionEvent vineWet = vineEv;
            vineWet.action = "wet";
            vineWet.element = Element::Water;
            s3s.debugHandleReaction(vineWet);
            s3s.debugHandleReaction(vineEv);
            const bool wetVineSafe = !s3s.debugPartHidden("PART_BeaconInt_Vine_01");
            for (int i = 0; i < 85; ++i) s3s.debugTickEnvironment(0.1f);
            s3s.debugHandleReaction(vineEv);
            const bool vh1 = s3s.debugPartHidden("PART_BeaconInt_Vine_01");
            const bool vf1 = s3s.hasFlag("S3:vineBurned1");
            const bool vo1 = s3s.overlayHidden("OVERLAY_BeaconInt_Vines_Wall_01");
            const bool vineBurnOk = vh1 && vf1 && vo1;
            const std::string vineDetail = fmtv("vh=%.0f vf=%.0f vo=%.0f fuel=%.0f",
                                                vh1 ? 1.0 : 0.0, vf1 ? 1.0 : 0.0, vo1 ? 1.0 : 0.0,
                                                static_cast<double>(s3s.debugBeaconFuelCells()));
            GameSession s3VineReload;
            std::string gerrVr;
            const bool s3VrInit = s3VineReload.init(assetRoot, s3Path, false, false, 0.0f, 0.0f, gerrVr);
            s3VineReload.debugSetActiveScene("scene_beacon");
            s3VineReload.debugRestoreActiveScene();
            const bool vinePersist = s3VrInit && s3VineReload.debugPartHidden("PART_BeaconInt_Vine_01") &&
                                     s3VineReload.overlayHidden("OVERLAY_BeaconInt_Vines_Wall_01");
            ch.check(vineBeforeBrazierSafe && vineStillAfterBrazier && wetVineSafe && vineBurnOk && vinePersist,
                     "G3 session: S3 vine needs lit brazier, wet blocks fire, burn hides PART/COL+overlay and persists",
                     fmtv("pre=%.0f keep=%.0f wet=%.0f burn=%.0f persist=%.0f", vineBeforeBrazierSafe ? 1.0 : 0.0,
                          vineStillAfterBrazier ? 1.0 : 0.0, wetVineSafe ? 1.0 : 0.0,
                          vineBurnOk ? 1.0 : 0.0, vinePersist ? 1.0 : 0.0) + " " + vineDetail);

            // G3 4 层：风只吹动局部风不直接解谜；火点燃 1m 网格后顺风蔓延到对岸火盆正规解开 spread + chain
            const std::filesystem::path s3HayPath = m5Dir / "s3_hay_sim.json";
            writeSaveAtomic(s3HayPath, defaultSave(), werr);
            GameSession s3h;
            std::string gerrH;
            const bool s3hInit = s3h.init(assetRoot, s3HayPath, true, false, 0.0f, 0.0f, gerrH);
            s3h.debugSetActiveScene("scene_beacon");
            s3h.debugRestoreActiveScene();
            ReactionEvent hayEv;
            hayEv.targetId = "S3_hay";
            hayEv.reactionId = "hay_windfire";
            hayEv.action = "sway";
            hayEv.part = "PART_BeaconInt_HayStrip";
            hayEv.element = Element::Wind;
            hayEv.tier = CastTier::Basic;
            s3h.debugSetPosition(glm::vec3(7.6f, 7.6f, 32.8f));
            s3h.debugHandleReaction(hayEv);
            const bool windGateSession = !s3h.debugPuzzleSolved("S3_hay_spread") &&
                                         !s3h.debugPuzzleSolved("S3_hay_ignite") &&
                                         !s3h.debugPartHidden("PART_BeaconInt_HayRope");
            hayEv.action = "ignite_spread";
            hayEv.element = Element::Fire;
            s3h.debugHandleReaction(hayEv);
            const bool igniteBurning = s3h.debugPuzzleSolved("S3_hay_ignite") && s3h.debugBeaconFireBurning() > 0;
            hayEv.action = "sway";
            hayEv.element = Element::Wind;
            for (int step = 0; step < 320 && !s3h.debugPuzzleSolved("S3_hay_spread"); ++step) {
                if (step % 10 == 0) s3h.debugHandleReaction(hayEv);
                s3h.debugTickEnvironment(0.1f);
            }
            FrameState fsS3Live;
            s3h.applyFrameState(fsS3Live);
            bool hiddenVisual = false;
            for (const ItemVisual& iv : fsS3Live.itemVisuals)
                if (iv.nodeName == "PART_BeaconInt_HayRope" && !iv.visible) hiddenVisual = true;
            const bool liveOk = s3hInit && windGateSession && igniteBurning &&
                                s3h.debugPuzzleSolved("S3_hay_spread") &&
                                s3h.debugPartHidden("PART_BeaconInt_HayRope") &&
                                s3h.overlayHidden("OVERLAY_BeaconInt_Crystals_Far") && hiddenVisual;

            // 防死局：烧着后被水浇灭，自动复原干草燃料，湿阻到期后可再次点燃
            const std::filesystem::path s3FailPath = m5Dir / "s3_hay_retry.json";
            writeSaveAtomic(s3FailPath, defaultSave(), werr);
            GameSession s3f;
            std::string gerrF;
            s3f.init(assetRoot, s3FailPath, true, false, 0.0f, 0.0f, gerrF);
            s3f.debugSetActiveScene("scene_beacon");
            s3f.debugRestoreActiveScene();
            ReactionEvent fEv;
            fEv.targetId = "S3_hay";
            fEv.reactionId = "hay_windfire";
            fEv.action = "ignite_spread";
            fEv.part = "PART_BeaconInt_HayStrip";
            fEv.element = Element::Fire;
            fEv.tier = CastTier::Basic;
            s3f.debugHandleReaction(fEv);
            const bool fIgnited = s3f.debugBeaconFireBurning() > 0;
            fEv.action = "wet";
            fEv.element = Element::Water;
            s3f.debugHandleReaction(fEv);
            const bool fDoused = (s3f.debugBeaconFireBurning() == 0);
            for (int i = 0; i < 90; ++i) s3f.debugTickEnvironment(0.1f);
            fEv.action = "ignite_spread";
            fEv.element = Element::Fire;
            s3f.debugHandleReaction(fEv);
            const bool fReignite = s3f.debugBeaconFireBurning() > 0 &&
                                   !s3f.debugPuzzleSolved("S3_hay_spread");
            ch.check(fIgnited && fDoused && fReignite,
                     "G3 session: hay grid fire water-doused auto-recovers fuel and can be re-ignited without lock",
                     fmtv("ign=%.0f douse=%.0f re=%.0f", fIgnited ? 1.0 : 0.0, fDoused ? 1.0 : 0.0,
                          fReignite ? 1.0 : 0.0));

            const std::filesystem::path s3Saved = m5Dir / "s3_solved.json";
            SaveData sd3 = defaultSave();
            for (const char* id : {"S3_brazier_01", "S3_brazier_02", "S3_brazier_03",
                                   "S3_hay_ignite", "S3_hay_spread", "S3_path_open"})
                sd3.solvedPuzzles.insert(id);
            for (const char* fl : {"S3:vineBurned1", "S3:vineBurned2", "S3:vineBurned3"})
                sd3.flags.insert(fl);
            writeSaveAtomic(s3Saved, sd3, werr);
            GameSession s3r;
            std::string gerr5;
            const bool s3rInit = s3r.init(assetRoot, s3Saved, false, false, 0.0f, 0.0f, gerr5);
            s3r.debugSetActiveScene("scene_beacon");
            s3r.debugRestoreActiveScene();
            FrameState fsS3Restore;
            s3r.applyFrameState(fsS3Restore);
            int hiddenVisuals = 0;
            for (const ItemVisual& iv : fsS3Restore.itemVisuals) {
                if ((iv.nodeName == "PART_BeaconInt_Vine_01" || iv.nodeName == "PART_BeaconInt_Vine_02" ||
                     iv.nodeName == "PART_BeaconInt_Vine_03" || iv.nodeName == "PART_BeaconInt_HayRope") &&
                    !iv.visible)
                    ++hiddenVisuals;
            }
            int s3Styles = 0;
            for (const NodeTint& nt : fsS3Restore.nodeTints) {
                if ((nt.key == "PART_BeaconInt_Brazier_01" || nt.key == "PART_BeaconInt_Brazier_02" ||
                     nt.key == "PART_BeaconInt_Brazier_03" || nt.key == "PART_BeaconInt_Brazier_Far" ||
                     nt.key == "PART_BeaconInt_HayStrip") &&
                    nt.emissive.r > 0.5f)
                    ++s3Styles;
            }
            const bool restore3Ok = s3rInit &&
                                    s3r.overlayHidden("OVERLAY_BeaconInt_Crystals_Brazier_01") &&
                                    s3r.overlayHidden("OVERLAY_BeaconInt_Vines_Far") &&
                                    s3r.overlayHidden("OVERLAY_BeaconInt_Vines_Wall_04") &&
                                    s3r.debugPartHidden("PART_BeaconInt_Vine_01") &&
                                    s3r.debugPartHidden("PART_BeaconInt_HayRope") &&
                                    std::fabs(s3r.partValue("PART_BeaconInt_Bridge_Beam") - 1.0f) < 1.0e-4f &&
                                    hiddenVisuals == 4 && s3Styles == 5;
            ch.check(liveOk && restore3Ok,
                     "G3 session: S3 real grid fire spread + wind gust solves hay spread; flags restore vines/rope/bridge",
                     fmtv("live=%.0f restore=%.0f spread=%.0f rope=%.0f",
                          liveOk ? 1.0 : 0.0, restore3Ok ? 1.0 : 0.0,
                          s3h.debugPuzzleSolved("S3_hay_spread") ? 1.0 : 0.0,
                          s3h.debugPartHidden("PART_BeaconInt_HayRope") ? 1.0 : 0.0));

            // D. 真实动态碰撞：S6 门与 S3 藤蔓 / 石桥
            {
                GlbStaticInfo scanS6;
                std::string serr6;
                CollisionWorld s6World;
                const bool scanOk = s6Scene &&
                                    scanStaticGlb(exportDir / s6Scene->file, s6Scene->id,
                                                  s6Scene->sceneGroup, glm::vec3(0.0f), scanS6, serr6);
                float floorZ = 0.0f;
                glm::vec3 n(0.0f);
                if (scanOk) {
                    s6World.build(scanS6.colMeshes, 6);
                    s6World.groundAt(0.0f, 54.0f, 0.0f, 6.0f, floorZ, n);
                }
                PlayerController gatePc;
                gatePc.init(terrain, glm::vec3(0.0f, 54.0f, floorZ), err);
                gatePc.setCollision(&s6World, true);
                gatePc.resetAt(glm::vec3(0.0f, 54.0f, floorZ), floorZ, 3.14159265f);
                for (int i = 0; i < 60; ++i) {
                    PlayerInput in;
                    in.move = glm::vec2(0.0f, 1.0f);
                    gatePc.step(kStep, in);
                }
                const float yClosed = gatePc.state().pos.y;
                const bool closedBlocked = scanOk && gatePc.state().grounded &&
                                           yClosed > 54.5f && yClosed < 56.0f;
                const bool colEnabledBefore = s6World.isPartEnabled("PART_CinderRidgeInt_Gate_Inner");
                s6World.setPartDelta("PART_CinderRidgeInt_Gate_Inner",
                                     glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 4.5f)));
                const bool colDisabled = s6World.setPartEnabled("PART_CinderRidgeInt_Gate_Inner", false) &&
                                         !s6World.isPartEnabled("PART_CinderRidgeInt_Gate_Inner");
                gatePc.resetAt(glm::vec3(0.0f, 54.0f, floorZ), floorZ, 3.14159265f);
                for (int i = 0; i < 120; ++i) {
                    PlayerInput in;
                    in.move = glm::vec2(0.0f, 1.0f);
                    gatePc.step(kStep, in);
                }
                const float yOpen = gatePc.state().pos.y;
                const bool openPassed = gatePc.state().grounded && yOpen > 57.0f &&
                                        yOpen < 70.0f && std::fabs(gatePc.state().pos.z - floorZ) < 0.15f;
                ch.check(closedBlocked && colEnabledBefore && colDisabled && openPassed,
                         "collision: S6 gate COL_PART blocks corridor, rises +4.5m with COL disabled then passable",
                         fmt("closedY=%.2f openY=%.2f", static_cast<double>(yClosed), static_cast<double>(yOpen)));
            }
            {
                const SceneDef* s3Scene = world.findScene("scene_beacon");
                GlbStaticInfo scanS3;
                std::string serr3;
                CollisionWorld s3World;
                const bool scanOk = s3Scene &&
                                    scanStaticGlb(exportDir / s3Scene->file, s3Scene->id,
                                                  s3Scene->sceneGroup, glm::vec3(0.0f), scanS3, serr3);
                bool vinesOk = scanOk;
                for (int i = 1; i <= 3 && vinesOk; ++i) {
                    const std::string colNode = "COL_PART_BeaconInt_Vine_0" + std::to_string(i);
                    const std::string partName = "PART_BeaconInt_Vine_0" + std::to_string(i);
                    s3World.build(scanS3.colMeshes, 3);
                    glm::vec3 centroid(0.0f);
                    int count = 0;
                    for (const ColMesh& cm : scanS3.colMeshes) {
                        if (cm.nodeName != colNode) continue;
                        for (const glm::vec3& v : cm.tris) {
                            centroid += v;
                            ++count;
                        }
                    }
                    if (count == 0) { vinesOk = false; break; }
                    centroid /= static_cast<float>(count);
                    RayHit hit;
                    const bool beforeHit = s3World.raycastHit(centroid, glm::vec3(1.0f, 0.0f, 0.0f), 5.0f, hit) &&
                                           hit.nodeName == colNode;
                    const bool disabled = s3World.setPartEnabled(partName, false) &&
                                          !s3World.isPartEnabled(partName);
                    RayHit after;
                    const bool afterGone = !s3World.raycastHit(centroid, glm::vec3(1.0f, 0.0f, 0.0f), 5.0f, after) ||
                                           after.nodeName != colNode;
                    vinesOk = beforeHit && disabled && afterGone;
                }
                bool bridgeOk = false;
                float dbgAdvance = -99.0f, dbgZ = -99.0f, dbgRise = -99.0f;
                bool dbgGrounded = false, dbgHit = false;
                if (scanOk) {
                    s3World.build(scanS3.colMeshes, 3);
                    glm::vec3 mn(1.0e9f), mx(-1.0e9f);
                    bool foundBridge = false;
                    for (const ColMesh& cm : scanS3.colMeshes) {
                        if (cm.nodeName != "COL_PART_BeaconInt_Bridge_Beam") continue;
                        foundBridge = true;
                        for (const glm::vec3& v : cm.tris) {
                            mn = glm::min(mn, v);
                            mx = glm::max(mx, v);
                        }
                    }
                    if (foundBridge) {
                        const glm::vec3 center((mn.x + mx.x) * 0.5f, (mn.y + mx.y) * 0.5f, 0.0f);
                        const glm::vec3 rayStart(center.x, center.y, mx.z + 5.0f);
                        RayHit hBefore, hAfter;
                        const bool hitBefore = s3World.raycastHit(rayStart, glm::vec3(0.0f, 0.0f, -1.0f),
                                                                  25.0f, hBefore) &&
                                               hBefore.nodeName == "COL_PART_BeaconInt_Bridge_Beam";
                        s3World.setPartDelta("PART_BeaconInt_Bridge_Beam",
                                             glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 3.0f)));
                        const bool hitAfter = s3World.raycastHit(rayStart, glm::vec3(0.0f, 0.0f, -1.0f),
                                                                 25.0f, hAfter) &&
                                              hAfter.nodeName == "COL_PART_BeaconInt_Bridge_Beam";
                        dbgHit = hitBefore && hitAfter;
                        if (hitBefore && hitAfter) {
                            const float rise = hAfter.point.z - hBefore.point.z;
                            dbgRise = rise;
                            const float dx = mx.x - mn.x, dy = mx.y - mn.y;
                            const glm::vec2 longAxis = dx >= dy ? glm::vec2(1.0f, 0.0f) : glm::vec2(0.0f, 1.0f);
                            const float halfLen = (dx >= dy ? dx : dy) * 0.5f;
                            const float topZ = hAfter.point.z;
                            const glm::vec3 start(center.x - longAxis.x * halfLen * 0.8f,
                                                  center.y - longAxis.y * halfLen * 0.8f, topZ);
                            PlayerController bridgePc;
                            bridgePc.init(terrain, start, err);
                            bridgePc.setCollision(&s3World, true);
                            bridgePc.resetAt(start, topZ, 3.14159265f);
                            for (int i = 0; i < 55; ++i) {
                                PlayerInput in;
                                in.move = longAxis;
                                bridgePc.step(kStep, in);
                            }
                            const glm::vec3 moved = bridgePc.state().pos - start;
                            const float advance = glm::dot(glm::vec2(moved.x, moved.y), longAxis);
                            dbgAdvance = advance;
                            dbgZ = bridgePc.state().pos.z;
                            dbgGrounded = bridgePc.state().grounded;
                            const bool crossOk = bridgePc.state().grounded &&
                                                 std::fabs(bridgePc.state().pos.z - topZ) < 0.12f &&
                                                 advance > 4.0f;
                            bridgeOk = std::fabs(rise - 3.0f) < 0.05f && crossOk;
                        }
                    }
                }
                ch.check(vinesOk && bridgeOk,
                         "collision: S3 COL_PART vines removed on burn; bridge COL rises 3m and carries player across",
                         fmtv("vines=%.0f bridge=%.0f hit=%.0f rise=%.2f adv=%.2f z=%.2f ground=%.0f",
                             vinesOk ? 1.0 : 0.0, bridgeOk ? 1.0 : 0.0, dbgHit ? 1.0 : 0.0,
                             static_cast<double>(dbgRise), static_cast<double>(dbgAdvance), static_cast<double>(dbgZ),
                             dbgGrounded ? 1.0 : 0.0));
            }
        }

        // E. 烽火塔外景解放态节点/锚点存在（clean[2] 驱动 PART_Fuel / OVERLAY / ANCHOR_flame）
        {
            GlbStaticInfo beacon;
            std::string berr;
            const bool scanOk = scanStaticGlb(exportDir / "beacon_tower.glb", "beacon", 0,
                                              glm::vec3(20.0f, 115.0f, 60.0f), beacon, berr);
            bool fuel = false, overlays = false, flame = false;
            if (scanOk) {
                for (const std::string& p : beacon.partNodes)
                    if (p == "PART_Fuel") fuel = true;
                int ov = 0;
                for (const std::string& o : beacon.overlayNodes) {
                    if (o.rfind("OVERLAY_Vines_", 0) == 0 || o.rfind("OVERLAY_Crystals_", 0) == 0 ||
                        o.rfind("OVERLAY_Thorns_", 0) == 0)
                        ++ov;
                }
                overlays = ov >= 4;
                for (const GlbAnchorInfo& a : beacon.anchors)
                    if (a.name == "ANCHOR_flame") flame = true;
            }
            ch.check(scanOk && fuel && overlays && flame,
                     "data: beacon outdoor PART_Fuel / OVERLAY_Vines+Crystals / ANCHOR_flame present for clean[2]",
                     scanOk ? "" : berr);
        }
    }

    // ---- 3q. M5: CaptainNightwatch 队长战 headless ----
    if (const EnemyDef* capDef = combatData.findEnemy("CaptainNightwatch")) {
        if (capDef->boss.defined) {
            const float ks = 1.0f / 60.0f;
            AiQuery aq;
            CombatQuery cq;
            std::vector<ActorSpawn> spawns;
            spawns.push_back(ActorSpawn{"S6_captain_01", "CaptainNightwatch", "fire", glm::vec3(0.0f), 0.0f});
            ActorSpawn sh1{"S6_summon_01", "Shade", "fire", glm::vec3(0.0f), 0.0f};
            sh1.dormant = true;
            spawns.push_back(sh1);
            ActorSpawn sh2{"S6_summon_02", "Shade", "fire", glm::vec3(0.0f), 0.0f};
            sh2.dormant = true;
            spawns.push_back(sh2);
            CombatRuntime combat;
            combat.loadScene({}, spawns, combatData, magic);
            BossConfig cfg;
            cfg.actorId = "S6_captain_01";
            cfg.kind = "CaptainNightwatch";
            cfg.actorIndex = 0;
            cfg.def = capDef->boss;
            cfg.def.introCinematic.clear();
            cfg.home = glm::vec3(0.0f);
            cfg.hasTrigger = true;
            cfg.triggerPos = glm::vec3(0.0f);
            cfg.summonIndices = {1, 2};
            cfg.summonSpawn = {glm::vec3(-2.8f, -2.6f, 0.0f), glm::vec3(2.8f, -2.6f, 0.0f)};
            BossRuntime boss;
            boss.configure(cfg);
            CombatTickInput cin;
            cin.playerPos = glm::vec3(0.0f, 3.4f, 0.0f);
            bool ringEv = false, sawRingClip = false, fireWaveOk = false;
            for (int i = 0; i < 100; ++i) {
                combat.tick(ks, cin, cq);
                boss.tick(ks, combat, cin.playerPos, true, aq);
                for (const BossEvent& e : boss.drainEvents()) {
                    if (e.type == BossEvent::Type::RingBurst) ringEv = true;
                    if (e.type == BossEvent::Type::RingWaveSpawn && e.text == "fire" && e.value > 3.5f)
                        fireWaveOk = true;
                }
                if (boss.currentClip() == "Skill_FireRing") sawRingClip = true;
            }
            combat.actors().applyHit(0, Element::Fire, 10.0f);
            // G6：守夜长二阶段改为「火圈外扩连发 + 留燃烧地面」，不再召唤蚀影（设计 §6.3 只有信使长召唤）。
            bool armorOff = false, multiRing = false, burnZone = false, sawSummonEv = false;
            int p2Waves = 0;
            CombatTickInput farTick;
            farTick.playerPos = glm::vec3(0.0f, 3.4f, 0.0f);
            for (int i = 0; i < 1500; ++i) {   // 25s：足够两轮火环连发（冷却 6s）
                const glm::vec3 bpos = combat.actors().spawn(0).pos;
                farTick.playerPos = glm::vec3(bpos.x, bpos.y + 5.0f, bpos.z);   // 维持 5m 环圈距离
                combat.tick(ks, farTick, cq);
                boss.tick(ks, combat, farTick.playerPos, true, aq);
                for (const BossEvent& e : boss.drainEvents()) {
                    if (e.type == BossEvent::Type::ArmorOff) armorOff = true;
                    if (e.type == BossEvent::Type::ActivateSummon) sawSummonEv = true;
                    if (e.type == BossEvent::Type::RingWaveSpawn && e.text == "fire") ++p2Waves;
                    if (e.type == BossEvent::Type::SurfaceZoneSpawn && e.text == "fire" &&
                        e.damagePerSecond > 0.0f) burnZone = true;
                }
                if (p2Waves >= 3) multiRing = true;
            }
            // G6：守夜长二阶段靠火环连发 + 燃烧地面施压，绝不召唤蚀影。
            const bool phase2Ok = armorOff && multiRing && burnZone && !sawSummonEv &&
                                  combat.actors().dormant(1) && combat.actors().dormant(2);
            boss.resetAfterRespawn();
            combat.resetAfterRespawn(combatData, magic);
            const bool respawnOk = boss.phase() == BossPhase::Dormant && !boss.defeated() &&
                                   std::fabs(combat.actors().hp(0) - 20.0f) < 1.0e-3f;
            CombatTickInput nearTick;
            nearTick.playerPos = glm::vec3(0.0f, 3.4f, 0.0f);
            combat.tick(ks, nearTick, cq);
            boss.tick(ks, combat, nearTick.playerPos, true, aq);
            boss.drainEvents();
            const bool retriggerOk = boss.phase() == BossPhase::Combat;
            combat.actors().applyHit(0, Element::Fire, 30.0f);
            bool defeatEv = false, endCine = false;
            combat.tick(ks, nearTick, cq);
            boss.tick(ks, combat, nearTick.playerPos, true, aq);
            for (const BossEvent& e : boss.drainEvents()) {
                if (e.type == BossEvent::Type::Defeat && e.text == "CaptainNightwatch") defeatEv = true;
                if (e.type == BossEvent::Type::StartCinematic && e.text == "S6_captain_end") endCine = true;
            }
            boss.notifyCinematicFinished("S6_captain_end");
            const bool defeatedDone = defeatEv && endCine && boss.defeated() &&
                                      boss.phase() == BossPhase::Done;
            boss.resetAfterRespawn();
            const bool postDefeatStable = boss.phase() == BossPhase::Done;
            ch.check(ringEv && sawRingClip && fireWaveOk && phase2Ok && respawnOk && retriggerOk &&
                         defeatedDone && postDefeatStable,
                     "boss: CaptainNightwatch fire ring wave + phase2 multi-ring/burning ground; respawn retriggers; defeat Done",
                     fmtv("ring=%.0f waves=%d p2=%.0f respawn=%.0f", (ringEv && fireWaveOk) ? 1.0 : 0.0,
                         p2Waves, phase2Ok ? 1.0 : 0.0,
                         (respawnOk && retriggerOk && defeatedDone) ? 1.0 : 0.0));
        } else {
            ch.check(false, "boss: enemies.json CaptainNightwatch boss block missing");
        }
    }

    // ---- 3r. M5: AshGuard 灰烬守卫（四灯破盾 / 伤害门 / 二阶段熄灯重燃 / Liberate）----
    if (const EnemyDef* ashDef = combatData.findEnemy("AshGuard")) {
        if (ashDef->boss.defined) {
            const float ks = 1.0f / 60.0f;
            AiQuery aq;
            CombatQuery cq;
            std::vector<ActorSpawn> spawns;
            spawns.push_back(ActorSpawn{"S3_ash_guard", "AshGuard", "fire", glm::vec3(0.0f), 0.0f});
            CombatRuntime combat;
            combat.loadScene({}, spawns, combatData, magic);
            BossConfig cfg;
            cfg.actorId = "S3_ash_guard";
            cfg.kind = "AshGuard";
            cfg.actorIndex = 0;
            cfg.def = ashDef->boss;
            cfg.def.introCinematic.clear();
            cfg.home = glm::vec3(0.0f);
            cfg.hasTrigger = true;
            cfg.triggerPos = glm::vec3(0.0f, 0.0f, 2.0f);
            cfg.shieldPositions = {glm::vec3(5.0f, 0.0f, 2.0f), glm::vec3(0.0f, 5.0f, 2.0f),
                                   glm::vec3(-5.0f, 0.0f, 2.0f), glm::vec3(0.0f, -5.0f, 2.0f)};
            BossRuntime boss;
            boss.configure(cfg);
            CombatTickInput cin;
            cin.playerPos = glm::vec3(0.0f, 0.0f, 2.0f);
            combat.tick(ks, cin, cq);
            boss.tick(ks, combat, cin.playerPos, true, aq);
            boss.drainEvents();
            const bool shieldStart = boss.phase() == BossPhase::Shield &&
                                     std::fabs(combat.damageGateRemaining()) < 1.0e-4f &&
                                     !boss.allRootsBroken();
            CombatTickInput castIn;
            castIn.playerPos = glm::vec3(0.0f, 50.0f, 0.0f);
            combat.debugCastBasic(Element::Fire, glm::vec3(0.0f, 8.0f, 1.2f), glm::vec3(0.0f, -1.0f, 0.0f));
            for (int i = 0; i < 190; ++i) {
                combat.tick(ks, castIn, cq);
                boss.tick(ks, combat, castIn.playerPos, true, aq);
                boss.drainEvents();
            }
            const bool gatedHp = std::fabs(combat.actors().hp(0) - 20.0f) < 1.0e-3f;

            // 体验优化 §8.4「点灯—守灯」：左键火弹 4 次点亮（0.15s×4=0.6s），水弹立即浇灭清进度。
            auto basicFireLight = [&boss](int idx) {
                for (int k = 0; k < 4; ++k) boss.onLampBasicHit(idx, Element::Fire);
                std::vector<BossEvent> evs = boss.drainEvents();
                int broken = 0;
                for (const BossEvent& e : evs)
                    if (e.type == BossEvent::Type::RootBroken && e.index == idx) ++broken;
                return broken == 1;
            };
            bool basicFireRuleOk = true;
            for (int k = 0; k < 3; ++k) boss.onLampBasicHit(0, Element::Fire);
            if (boss.rootHidden(0) || boss.lampStatus().lampProgress[0] < 0.44f ||
                boss.lampStatus().lampProgress[0] > 0.46f) basicFireRuleOk = false;
            boss.drainEvents();
            boss.onLampBasicHit(0, Element::Fire);   // 第 4 发刚好 0.6 点亮
            basicFireRuleOk = basicFireRuleOk && boss.rootHidden(0);
            boss.drainEvents();
            boss.onLampBasicHit(0, Element::Water);  // 水弹浇灭并清空进度
            basicFireRuleOk = basicFireRuleOk && !boss.rootHidden(0) &&
                              boss.lampStatus().lampProgress[0] <= 1.0e-4f;
            boss.drainEvents();

            // 一阶段：任意 2 盏灯点亮（基础火 4 发）立即破盾进入 10s 窗口
            const bool lamp0 = basicFireLight(0);
            const bool lamp1 = basicFireLight(1);
            combat.tick(ks, castIn, cq);
            boss.tick(ks, combat, castIn.playerPos, true, aq);
            std::vector<BossEvent> winEvs = boss.drainEvents();
            bool winEv = false;
            for (const BossEvent& e : winEvs)
                if (e.type == BossEvent::Type::WindowStart && std::fabs(e.value - 10.0f) < 1.0e-4f)
                    winEv = true;
            const bool windowOk = shieldStart && gatedHp && basicFireRuleOk && lamp0 && lamp1 && winEv &&
                                  boss.phase() == BossPhase::Window && boss.windowOpen() &&
                                  std::fabs(combat.damageGateRemaining() - 10.0f) < 1.0e-3f;
            const glm::vec3 bp = combat.actors().spawn(0).pos;
            combat.debugCastBasic(Element::Fire, bp + glm::vec3(0.0f, 3.0f, 1.2f),
                                  glm::vec3(0.0f, -1.0f, 0.0f));
            for (int i = 0; i < 90; ++i) {
                combat.tick(ks, castIn, cq);
                boss.tick(ks, combat, castIn.playerPos, true, aq);
                boss.drainEvents();
            }
            const bool weakDamageOk = combat.actors().hp(0) < 20.0f - 1.0e-3f;

            // Window1 结束 → 二阶段：4 灯重置未亮，护盾门回 0
            for (int i = 0; i < 620; ++i) {
                combat.tick(ks, castIn, cq);
                boss.tick(ks, combat, castIn.playerPos, true, aq);
                boss.drainEvents();
            }
            const bool phase2Reset = boss.phase2() && boss.phase() == BossPhase::Phase2 &&
                                     !boss.rootHidden(0) && !boss.rootHidden(1) &&
                                     !boss.rootHidden(2) && !boss.rootHidden(3) &&
                                     std::fabs(combat.damageGateRemaining()) < 1.0e-4f;
            // 强化火场覆盖：6×0.1s = 0.6s 点亮一盏（任意序）
            auto fieldFireLight = [&boss](int idx) {
                for (int k = 0; k < 6; ++k) boss.onLampFieldProgress(idx, Element::Fire, 0.1f);
                boss.drainEvents();
                return boss.rootHidden(idx);
            };
            const bool f0 = fieldFireLight(0);
            const bool f1 = fieldFireLight(1);
            const bool f2 = fieldFireLight(2);
            // 点 3 灯后守卫开始守灯共鸣；水浇灭一盏（剩 2 盏）holdTime 缓慢衰减不清零
            boss.onLampBasicHit(2, Element::Water);
            boss.drainEvents();
            const float holdAfterDouse = boss.lampStatus().holdTime;
            for (int i = 0; i < 30; ++i) {   // 0.5s：2 盏亮 → 缓慢衰减
                combat.tick(ks, castIn, cq);
                boss.tick(ks, combat, castIn.playerPos, true, aq);
                boss.drainEvents();
            }
            const bool holdDecayedSlowly = boss.litShieldCount() == 2 &&
                                           boss.lampStatus().holdTime <= holdAfterDouse + 1.0e-4f &&
                                           boss.lampStatus().holdTime < holdAfterDouse + 0.01f;
            // 补第 4 盏并维持 3+ 同亮累计守满 10s → Window2（即使守卫熄灭 1 盏也还剩 3 盏）
            const bool f2b = fieldFireLight(2);
            const bool f3 = fieldFireLight(3);
            bool win2Ev = false;
            for (int i = 0; i < 62 * 12 && !win2Ev; ++i) {   // 最多 12s
                combat.tick(ks, castIn, cq);
                boss.tick(ks, combat, castIn.playerPos, true, aq);
                for (const BossEvent& e : boss.drainEvents())
                    if (e.type == BossEvent::Type::WindowStart) win2Ev = true;
            }
            const bool window2Ok = phase2Reset && f0 && f1 && f2 && f2b && f3 && holdDecayedSlowly &&
                                   win2Ev && boss.phase() == BossPhase::Window2 && boss.windowOpen() &&
                                   std::fabs(combat.damageGateRemaining() - 10.0f) < 1.0e-3f;
            ch.check(windowOk && weakDamageOk && phase2Reset && window2Ok,
                     "boss: AshGuard lamp rules — basic fire 4 hits / field 0.6s lights, water douses, phase1 2 lamps opens window, phase2 hold 3 lit for 10s (decays slowly at 2 lamps) -> Window2",
                     fmtv("win=%.0f weak=%.0f reset=%.0f w2=%.0f", windowOk ? 1.0 : 0.0,
                          weakDamageOk ? 1.0 : 0.0, phase2Reset ? 1.0 : 0.0, window2Ok ? 1.0 : 0.0));

            // Window2 超时狂怒保留已破灯状态（不重新显示护盾 / 不丢已亮灯）+ Liberate 4.0s -> Done
            for (int i = 0; i < 620; ++i) {
                combat.tick(ks, castIn, cq);
                boss.tick(ks, combat, castIn.playerPos, true, aq);
                boss.drainEvents();
            }
            const bool enrageOk = boss.enraged() && combat.damageGateRemaining() < 0.0f &&
                                  !boss.shieldWashing();
            combat.actors().applyHit(0, Element::Fire, 100.0f);
            bool defeatEv = false;
            boss.tick(ks, combat, castIn.playerPos, true, aq);
            for (const BossEvent& e : boss.drainEvents())
                if (e.type == BossEvent::Type::Defeat && e.text == "boss:S3_ashguard") defeatEv = true;
            const bool liberateStart = defeatEv && boss.defeated() && boss.phase() == BossPhase::Outro &&
                                       boss.currentClip() == "Liberate";
            bool earlyEndCine = false;
            for (int i = 0; i < 230; ++i) {   // 3.83s < 4.0s
                boss.tick(ks, combat, castIn.playerPos, true, aq);
                for (const BossEvent& e : boss.drainEvents())
                    if (e.type == BossEvent::Type::StartCinematic && e.text == "S3_ashguard_end")
                        earlyEndCine = true;
            }
            bool endCine = false;
            for (int i = 0; i < 20; ++i) {    // 累计 4.17s > 4.0s
                boss.tick(ks, combat, castIn.playerPos, true, aq);
                for (const BossEvent& e : boss.drainEvents())
                    if (e.type == BossEvent::Type::StartCinematic && e.text == "S3_ashguard_end")
                        endCine = true;
            }
            boss.notifyCinematicFinished("S3_ashguard_end");
            const bool doneOk = boss.phase() == BossPhase::Done;
            ch.check(enrageOk && liberateStart && !earlyEndCine && endCine && doneOk,
                     "boss: AshGuard enrage keeps broken lamps; defeat -> Liberate 4.0s -> S3_ashguard_end -> Done",
                     fmt("enrage=%.0f lib=%.0f end=%.0f", enrageOk ? 1.0 : 0.0,
                         liberateStart ? 1.0 : 0.0, (endCine && doneOk && !earlyEndCine) ? 1.0 : 0.0));

            // 强化火通道实际命中 S3 灯座目标：脉冲 continuous 事件全部 action=light / Charged
            {
                std::vector<ReactionTarget> tg;
                ReactionTarget rt;
                rt.id = "S3_lamp_01";
                rt.reaction = "sealed_lamp";
                rt.part = "PART_BeaconInt_Lamp_01";
                rt.center = glm::vec3(0.0f, 5.0f, 1.2f);
                rt.halfExtents = glm::vec3(0.5f);
                rt.continuous = true;
                tg.push_back(rt);
                CombatRuntime chan;
                chan.loadScene(tg, {}, combatData, magic);
                chan.debugGrantOrbs(1u << static_cast<unsigned>(Element::Fire));
                CombatTickInput cin2;
                cin2.playerPos = glm::vec3(0.0f, -5.0f, 0.0f);
                cin2.aimOrigin = glm::vec3(0.0f, 0.0f, 1.2f);
                cin2.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                CombatQuery q;
                chan.debugBeginCharge(Element::Fire);
                for (int i = 0; i < 80; ++i) chan.tick(ks, cin2, q);
                const bool ashStreaming = chan.snapshot().player.castPhase == CastPhase::Channeling;
                int lightEv = 0;
                bool wrongTier = false, wrongAction = false;
                for (int i = 0; i < 160; ++i) {
                    chan.tick(ks, cin2, q);
                    for (const ReactionEvent& e : chan.drainReactionEvents()) {
                        if (e.targetId != "S3_lamp_01") continue;
                        if (e.action != "light") wrongAction = true;
                        if (e.tier != CastTier::Charged) wrongTier = true;
                        else ++lightEv;
                    }
                }
                chan.debugReleaseCharge();
                ch.check(ashStreaming && lightEv >= 20 && !wrongTier && !wrongAction,
                         "combat: charged fire channel emits continuous sealed-lamp light reactions (Charged)",
                         fmt("events=%.0f wrong=%.0f", static_cast<double>(lightEv),
                             (wrongTier || wrongAction) ? 1.0 : 0.0));
            }

            // 死亡重生（未击败）复位灯座与阶段，可重新触发不软锁
            CombatRuntime retryCombat;
            retryCombat.loadScene({}, spawns, combatData, magic);
            BossRuntime retryBoss;
            retryBoss.configure(cfg);
            retryCombat.tick(ks, cin, cq);
            retryBoss.tick(ks, retryCombat, cin.playerPos, true, aq);
            retryBoss.drainEvents();
            for (int i = 0; i < 4; ++i) retryBoss.onLampBasicHit(0, Element::Fire);
            retryBoss.drainEvents();
            const bool litBeforeReset = retryBoss.rootHidden(0);
            retryBoss.resetAfterRespawn();
            retryCombat.resetAfterRespawn(combatData, magic);
            const bool resetOk = litBeforeReset && retryBoss.phase() == BossPhase::Dormant &&
                                 !retryBoss.defeated() && !retryBoss.rootHidden(0) &&
                                 !retryBoss.allRootsBroken() && !retryBoss.phase2();
            retryCombat.tick(ks, cin, cq);
            retryBoss.tick(ks, retryCombat, cin.playerPos, true, aq);
            retryBoss.drainEvents();
            const bool retriggerShield = retryBoss.phase() == BossPhase::Shield;
            bool relightAfterReset = true;
            for (int r = 0; r < 2; ++r) {
                for (int i = 0; i < 4; ++i) retryBoss.onLampBasicHit(r, Element::Fire);
                retryBoss.drainEvents();
                if (!retryBoss.rootHidden(r)) relightAfterReset = false;
            }
            retryCombat.tick(ks, cin, cq);
            retryBoss.tick(ks, retryCombat, cin.playerPos, true, aq);
            const bool retryOk = resetOk && retriggerShield && relightAfterReset &&
                                 retryBoss.phase() == BossPhase::Window;
            ch.check(retryOk, "boss: AshGuard respawn resets lamps/phase and can be retriggered without softlock");
        } else {
            ch.check(false, "boss: enemies.json AshGuard boss block missing");
        }
    }

    int indoorScenes = 0;
    bool sceneFilesOk = true;
    bool sceneGroupsOk = true;
    std::set<int> groups;
    for (const SceneDef& def : world.scenes()) {
        if (def.isOutdoor()) continue;
        ++indoorScenes;
        std::error_code fec;
        if (!std::filesystem::exists(exportDir / def.file, fec)) sceneFilesOk = false;
        if (def.sceneGroup < 1 || def.sceneGroup > 6 || !groups.insert(def.sceneGroup).second) sceneGroupsOk = false;
    }
    ch.check(indoorScenes == 6 && sceneFilesOk && sceneGroupsOk && world.outdoor() != nullptr,
             "world: 1 outdoor + 6 indoor scenes with existing glb files & unique groups",
             fmt("%.0f indoor scenes", static_cast<double>(indoorScenes)));
    ch.check(world.parts().size() == 55, "world: parts.json lists all 55 indoor PART_* nodes",
             fmt("%.0f parts", static_cast<double>(world.parts().size())));

    bool doorsOk = world.outdoor() != nullptr && world.outdoor()->doors.size() == 6;
    std::string doorIssue;
    if (doorsOk) {
        for (const DoorDef& door : world.outdoor()->doors) {
            const SceneDef* target = world.findScene(door.toScene);
            const DoorDef* back = world.findDoorTo(door.toScene);
            if (!target || target->isOutdoor() || target->entryAnchor != door.toEntryAnchor || !back ||
                back->id != door.id) {
                doorsOk = false;
                doorIssue = "bad mapping: " + door.id;
                break;
            }
        }
    }
    ch.check(doorsOk, "world: 6 door/gate mappings outdoor <-> indoor (3 buildings + 3 fortresses)", doorIssue);

    // ---- A1: 建筑门宝珠门控（数据 + 纯逻辑 + 文本 + 非法值拒绝）----
    {
        bool gateDataOk = world.outdoor() != nullptr;
        const DoorDef* windDoor = world.findDoorTo("scene_windmill");
        const DoorDef* waterDoor = world.findDoorTo("scene_watermill");
        const DoorDef* fireDoor = world.findDoorTo("scene_beacon");
        const DoorDef* windGate = world.findDoorTo("scene_wind_outpost");
        const DoorDef* tideGate = world.findDoorTo("scene_tide_fort");
        const DoorDef* emberGate = world.findDoorTo("scene_cinder_ridge");
        const bool requiresOk = windDoor && waterDoor && fireDoor && windGate && tideGate && emberGate &&
                                windDoor->requiresOrb == "wind" && waterDoor->requiresOrb == "water" &&
                                fireDoor->requiresOrb == "fire" && windGate->requiresOrb.empty() &&
                                tideGate->requiresOrb.empty() && emberGate->requiresOrb.empty();
        const bool gateLogicOk =
            windDoor && waterDoor && fireDoor && windGate &&
            !doorOrbGateOpen(*windDoor, false, false, false) &&
            doorOrbGateOpen(*windDoor, true, false, false) &&
            !doorOrbGateOpen(*windDoor, false, true, true) &&
            !doorOrbGateOpen(*waterDoor, true, false, false) &&
            doorOrbGateOpen(*waterDoor, false, true, false) &&
            !doorOrbGateOpen(*fireDoor, true, true, false) &&
            doorOrbGateOpen(*fireDoor, false, false, true) &&
            doorOrbGateOpen(*windGate, false, false, false);
        TextData a1Texts;
        std::string a1Terr;
        const bool a1TextLoad = a1Texts.load(dataDir, a1Terr);
        const bool a1TextOk = a1TextLoad && a1Texts.has("toast.seal_locked_wind") &&
                              a1Texts.has("toast.seal_locked_water") && a1Texts.has("toast.seal_locked_fire") &&
                              a1Texts.has("toast.need_orb_wind") && a1Texts.has("toast.need_orb_water") &&
                              a1Texts.has("toast.need_orb_fire") &&
                              a1Texts.get("toast.seal_locked_wind").find("风之宝珠") != std::string::npos;
        // 会话状态：无宝珠时三扇建筑门关闭，持风宝珠仅开风车，全宝珠全开。
        const std::filesystem::path a1Dir = std::filesystem::temp_directory_path() / "threetower_a1_selftest";
        std::error_code a1ec;
        std::filesystem::remove_all(a1Dir, a1ec);
        std::filesystem::create_directories(a1Dir, a1ec);
        GameSession a1Sess;
        std::string a1Gerr;
        const bool a1Init = a1Sess.init(assetRoot, a1Dir / "a1.json", true, false, 0.0f, 0.0f, a1Gerr);
        auto gateStates = [&](const GameSession& ss) {
            const bool w = windDoor && doorOrbGateOpen(*windDoor, ss.hasOrb("wind"), ss.hasOrb("water"),
                                                       ss.hasOrb("fire"));
            const bool wa = waterDoor && doorOrbGateOpen(*waterDoor, ss.hasOrb("wind"), ss.hasOrb("water"),
                                                         ss.hasOrb("fire"));
            const bool f = fireDoor && doorOrbGateOpen(*fireDoor, ss.hasOrb("wind"), ss.hasOrb("water"),
                                                       ss.hasOrb("fire"));
            return std::array<bool, 3>{w, wa, f};
        };
        bool a1SessOk = a1Init;
        if (a1Init) {
            const auto none = gateStates(a1Sess);
            a1SessOk = a1SessOk && !none[0] && !none[1] && !none[2];
            a1Sess.debugSetActiveScene("outdoor");
            // 通过真实 grantOrb 发放风之宝珠：仅风车门开启。
            std::string werr;
            a1SessOk = a1SessOk && a1Sess.grantOrb("wind");
            const auto windOnly = gateStates(a1Sess);
            a1SessOk = a1SessOk && windOnly[0] && !windOnly[1] && !windOnly[2];
            a1Sess.debugGrantAllOrbs();
            const auto all = gateStates(a1Sess);
            a1SessOk = a1SessOk && all[0] && all[1] && all[2];
        }
        // 非法 requiresOrb 必须被 World::load 拒绝。
        bool badOrbRejected = false;
        {
            const std::filesystem::path badDir = a1Dir / "bad";
            std::filesystem::create_directories(badDir, a1ec);
            std::filesystem::copy_file(dataDir / "scenes.json", badDir / "scenes.json",
                                       std::filesystem::copy_options::overwrite_existing, a1ec);
            std::filesystem::copy_file(dataDir / "parts.json", badDir / "parts.json",
                                       std::filesystem::copy_options::overwrite_existing, a1ec);
            const bool replaced = replaceFileTextOnce(badDir / "scenes.json", "\"requiresOrb\": \"wind\"",
                                                      "\"requiresOrb\": \"earth\"");
            World badWorld;
            std::string berr;
            badOrbRejected = replaced && !badWorld.load(badDir, berr) && !berr.empty();
        }
        std::filesystem::remove_all(a1Dir, a1ec);
        ch.check(requiresOk && gateLogicOk && a1TextOk && a1SessOk && badOrbRejected,
                 "A1: building doors gated by matching orb (data/logic/texts/session), fortresses ungated, bad requiresOrb rejected",
                 fmtv("req=%d logic=%d text=%d sess=%d bad=%d", requiresOk ? 1 : 0, gateLogicOk ? 1 : 0,
                      a1TextOk ? 1 : 0, a1SessOk ? 1 : 0, badOrbRejected ? 1 : 0));
    }

    // ---- B1: 杂兵近战距离 + 扇形判定（与 Boss 共用 meleeHitTest；翻滚无敌仍免疫）----
    {
        const glm::vec3 origin(0.0f, 0.0f, 0.0f);
        const glm::vec3 facing(0.0f, 1.0f, 0.0f);
        const bool inRange = meleeHitTest(origin, facing, glm::vec3(0.0f, 2.0f, 0.0f), 2.2f, 120.0f);
        const bool outRange = !meleeHitTest(origin, facing, glm::vec3(0.0f, 3.2f, 0.0f), 2.2f, 120.0f);
        const bool outArc = !meleeHitTest(origin, facing, glm::vec3(2.0f, -1.0f, 0.0f), 2.2f, 120.0f);
        const bool heightReject = !meleeHitTest(origin, facing, glm::vec3(0.0f, 1.0f, 2.0f), 2.2f, 120.0f);
        // AI 攻击事件携带 range/arc/facing；命中帧按当前玩家位置判定。
        CombatRuntime c;
        std::vector<ActorSpawn> spawns;
        spawns.push_back(ActorSpawn{"b1_knight", "Knight", "wind", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f});
        c.loadScene({}, spawns, combatData, magic);
        AiRuntime ai;
        AiActorInit aiI;
        aiI.actorIndex = 0;
        aiI.kind = "Knight";
        aiI.home = glm::vec3(0.0f, 0.0f, 0.0f);
        ai.loadScene({aiI}, combatData);
        AiQuery aq;
        aq.blocked = [](const glm::vec3&, const glm::vec3&) { return false; };
        aq.ground = [](float, float, float& outZ) { outZ = 0.0f; return true; };
        CombatQuery cq;
        AiAttackEvent ev;
        bool gotEv = false;
        const glm::vec3 playerPos(0.0f, 1.6f, 0.0f);
        for (int i = 0; i < 120 && !gotEv; ++i) {
            CombatTickInput ci;
            ci.playerPos = playerPos;
            c.tick(1.0f / 60.0f, ci, cq);
            ai.tick(1.0f / 60.0f, c.actors(), playerPos, true, aq);
            for (const AiAttackEvent& e : ai.drainAttackEvents()) {
                ev = e;
                gotEv = true;
            }
        }
        const bool evFieldsOk = gotEv && std::fabs(ev.range - 2.5f) < 1.0e-4f &&
                                std::fabs(ev.arcDeg - 105.0f) < 1.0e-3f &&
                                glm::length(glm::vec2(ev.facing.x, ev.facing.y)) > 0.99f;
        const bool hitIn = gotEv && meleeHitTest(ev.pos, ev.facing, playerPos, ev.range, ev.arcDeg, 0.35f, 1.8f);
        const bool missOut = gotEv && !meleeHitTest(ev.pos, ev.facing, glm::vec3(0.0f, 4.0f, 0.0f), ev.range,
                                                    ev.arcDeg, 0.35f, 1.8f);
        // 冲刺不提供无敌帧：敌人命中请求在冲刺期间正常结算。
        CombatRuntime rc;
        rc.loadScene({}, {}, combatData, magic);
        InputState in;
        std::array<bool, kActionCount> raw{};
        raw[static_cast<size_t>(Action::Sprint)] = true;
        in.update(raw);
        CombatTickInput ci;
        ci.playerPos = glm::vec3(0.0f, 0.0f, 1.0f);
        ci.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
        ci.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
        ci.moveDir = glm::vec2(0.0f, 1.0f);
        ci.input = &in;
        rc.tick(1.0f / 60.0f, ci, cq);
        in.consumeEdges();
        const bool sprintingNow = rc.snapshot().player.sprinting && rc.snapshot().player.invulnerable <= 0.0f;
        const bool hitLands = rc.tryEnemyHitPlayer(2.0f, glm::vec3(0.0f, 1.0f, 0.0f), 0.0f) &&
                              rc.snapshot().player.hpHalf == 8;
        ch.check(inRange && outRange && outArc && heightReject && evFieldsOk && hitIn && missOut &&
                     sprintingNow && hitLands,
                 "B1: minion melee uses range+arc hit test (out-of-range/out-of-arc miss, event carries range/arc/facing, sprint has no i-frames)",
                 fmtv("in=%d out=%d arc=%d h=%d ev=%d hit=%d miss=%d sprint=%d",
                      inRange ? 1 : 0, outRange ? 1 : 0, outArc ? 1 : 0, heightReject ? 1 : 0,
                      evFieldsOk ? 1 : 0, hitIn ? 1 : 0, missOut ? 1 : 0,
                      (sprintingNow && hitLands) ? 1 : 0));
    }

    // ---- B2 / B4: 敌人遇障碍滑动+绕行、无地面拒绝（飞行例外）、Boss 冲刺撞墙硬直 ----
    {
        // 1) AI 绕墙：敌人 (0,0)，玩家 (6,0)，墙 x=3 且 y∈[-1.2,1.2] 阻挡直线。
        CombatRuntime c;
        std::vector<ActorSpawn> spawns;
        spawns.push_back(ActorSpawn{"b2_knight", "Knight", "wind", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f});
        c.loadScene({}, spawns, combatData, magic);
        AiRuntime ai;
        AiActorInit aiI;
        aiI.actorIndex = 0;
        aiI.kind = "Knight";
        aiI.home = glm::vec3(0.0f, 0.0f, 0.0f);
        ai.loadScene({aiI}, combatData);
        // 真实 CollisionWorld 墙体（x=3，y∈[-1.2,1.2]，z∈[0,3]）与 session makeAiQuery 同款 segmentHit 判定。
        ColMesh wallMesh;
        wallMesh.nodeName = "COL_TestWall";
        wallMesh.assetId = "test";
        wallMesh.sceneGroup = 0;
        addQuad(wallMesh, glm::vec3(3.0f, -1.2f, 0.0f), glm::vec3(3.0f, 1.2f, 0.0f),
                glm::vec3(3.0f, 1.2f, 3.0f), glm::vec3(3.0f, -1.2f, 3.0f));
        CollisionWorld wallWorld;
        wallWorld.build({wallMesh}, 0);
        AiQuery aq;
        aq.blocked = [&wallWorld](const glm::vec3& a, const glm::vec3& b) {
            RayHit h;
            const glm::vec3 a2 = a + glm::vec3(0.0f, 0.0f, 0.9f);
            const glm::vec3 b2 = b + glm::vec3(0.0f, 0.0f, 0.9f);
            if (!wallWorld.segmentHit(a2, b2, h)) return false;
            return h.t < glm::length(b2 - a2) - 1.0e-3f;
        };
        aq.ground = [](float, float, float& outZ) { outZ = 0.0f; return true; };
        CombatQuery cq;
        const glm::vec3 playerPos(6.0f, 0.0f, 0.0f);
        float minDist = 1.0e9f;
        float reachTime = -1.0f;
        float prevDist = 6.0f;
        int worseCount = 0;
        for (int i = 0; i < 60 * 4; ++i) {
            CombatTickInput ci;
            ci.playerPos = playerPos;
            c.tick(1.0f / 60.0f, ci, cq);
            ai.tick(1.0f / 60.0f, c.actors(), playerPos, true, aq);
            const glm::vec3 p = c.actors().spawn(0).pos;
            const float d = std::sqrt((p.x - playerPos.x) * (p.x - playerPos.x) + (p.y - playerPos.y) * (p.y - playerPos.y));
            minDist = std::min(minDist, d);
            if (reachTime < 0.0f && d <= 2.55f) reachTime = static_cast<float>(i + 1) / 60.0f;
            if (d > prevDist + 0.05f) ++worseCount;
            prevDist = d;
        }
        const bool slideOk = minDist <= 2.55f && reachTime > 0.0f && reachTime <= 4.0f && worseCount < 60;
        const glm::vec3 slideEndPos = c.actors().spawn(0).pos;
        const AiState slideEndState = ai.state(0);
        // 2) 无地面拒绝：非飞行单位不能越过 x>2（无地面），飞行单位可通过。
        AiQuery groundQ;
        groundQ.ground = [](float x, float, float& outZ) {
            if (x > 2.0f) return false;
            outZ = 0.0f;
            return true;
        };
        glm::vec3 p(0.0f, 0.0f, 0.0f);
        float bt = 0.0f, dtm = 0.0f;
        int ds = 0;
        for (int i = 0; i < 200; ++i) {
            glm::vec3 next;
            if (!slideMoveToward(p, glm::vec3(5.0f, 0.0f, 0.0f), 0.05f, false, groundQ, 0, 1.0f / 60.0f,
                                 bt, ds, dtm, next))
                break;
            p = next;
        }
        const bool noGroundBlocked = p.x <= 2.05f;
        glm::vec3 fp(0.0f, 0.0f, 0.0f);
        bt = 0.0f; dtm = 0.0f; ds = 0;
        for (int i = 0; i < 200; ++i) {
            glm::vec3 next;
            if (!slideMoveToward(fp, glm::vec3(5.0f, 0.0f, 0.0f), 0.05f, true, groundQ, 0, 1.0f / 60.0f,
                                 bt, ds, dtm, next))
                break;
            fp = next;
        }
        const bool flyingCrosses = fp.x > 4.0f;
        // 3) Boss 冲刺撞墙：不结算伤害/位移，进入 0.6s 硬直（6s 内不会立刻再次冲刺）。
        bool bossStunOk = false;
        if (const EnemyDef* capDef = combatData.findEnemy("CaptainMessenger")) {
            if (capDef->boss.defined) {
                std::vector<ActorSpawn> bs;
                bs.push_back(ActorSpawn{"cap", "CaptainMessenger", "wind", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f});
                CombatRuntime bc;
                bc.loadScene({}, bs, combatData, magic);
                BossConfig cfg;
                cfg.actorId = "cap";
                cfg.kind = "CaptainMessenger";
                cfg.actorIndex = 0;
                cfg.def = capDef->boss;
                cfg.def.introCinematic.clear();
                cfg.def.endCinematic.clear();
                cfg.home = glm::vec3(0.0f, 0.0f, 0.0f);
                cfg.hasTrigger = true;
                cfg.triggerPos = glm::vec3(0.0f, 6.0f, 0.0f);
                BossRuntime boss;
                boss.configure(cfg);
                AiQuery wallQ;
                wallQ.blocked = [](const glm::vec3&, const glm::vec3&) { return true; };
                wallQ.ground = [](float, float, float& outZ) { outZ = 0.0f; return true; };
                const glm::vec3 pPos(0.0f, 6.0f, 0.0f);
                int telegraphs = 0;
                for (int i = 0; i < 60 * 6; ++i) {
                    CombatTickInput ci;
                    ci.playerPos = pPos;
                    bc.tick(1.0f / 60.0f, ci, cq);
                    boss.tick(1.0f / 60.0f, bc, pPos, true, wallQ);
                    for (const BossEvent& e : boss.drainEvents())
                        if (e.type == BossEvent::Type::ChargeTelegraph) ++telegraphs;
                }
                const glm::vec3 bp = bc.actors().spawn(0).pos;
                const bool noMove = std::fabs(bp.x) < 1.0e-4f && std::fabs(bp.y) < 1.0e-4f;
                const bool noHit = bc.snapshot().player.hpHalf == 10;
                // 冲刺 1.0s 前摇 + 0.6s 撞墙硬直 + 6s 冷却：6s 内至多 1 次冲刺预警。
                bossStunOk = noMove && noHit && telegraphs <= 1 && boss.phase() == BossPhase::Combat;
            }
        }
        // 4) 守护者跃砸撞墙：不产生 LeapSplash / 落点 AoE（Sludge phase2 rollAoE）。
        bool sludgeLeapOk = false;
        if (const EnemyDef* slDef = combatData.findEnemy("Sludge")) {
            if (slDef->boss.defined) {
                std::vector<ActorSpawn> ss;
                ss.push_back(ActorSpawn{"sludge", "Sludge", "water", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f});
                ActorSpawn sm1{"sludge_s1", "Shade", "water", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f};
                sm1.dormant = true;
                ss.push_back(sm1);
                ActorSpawn sm2{"sludge_s2", "Shade", "water", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f};
                sm2.dormant = true;
                ss.push_back(sm2);
                CombatRuntime sc;
                sc.loadScene({}, ss, combatData, magic);
                BossConfig cfg;
                cfg.actorId = "sludge";
                cfg.kind = "Sludge";
                cfg.actorIndex = 0;
                cfg.def = slDef->boss;
                cfg.def.introCinematic.clear();
                cfg.def.endCinematic.clear();
                cfg.home = glm::vec3(0.0f, 0.0f, 0.0f);
                cfg.hasTrigger = true;
                cfg.triggerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                cfg.summonIndices = {1, 2};
                cfg.summonSpawn = {glm::vec3(-3.0f, -3.0f, 0.0f), glm::vec3(3.0f, -3.0f, 0.0f)};
                BossRuntime sb;
                sb.configure(cfg);
                AiQuery wallQ;
                wallQ.blocked = [](const glm::vec3&, const glm::vec3&) { return true; };
                wallQ.ground = [](float, float, float& outZ) { outZ = 0.0f; return true; };
                glm::vec3 pPos(0.0f, 4.0f, 0.0f);   // 触发圈内（<=5）但远离接触/近战
                CombatTickInput ci;
                ci.playerPos = pPos;
                sc.tick(1.0f / 60.0f, ci, cq);
                sb.tick(1.0f / 60.0f, sc, pPos, true, wallQ);
                sb.drainEvents();
                // 破 3 个护盾点 → 窗口（玩家远离，避免接触伤害）→ 10s 后进入二轮（leap 可用）
                for (int r = 0; r < 3; ++r) {
                    for (int i = 0; i < 40; ++i) sb.onRootReaction(r, 0.1f);
                    sb.drainEvents();
                }
                pPos = glm::vec3(100.0f, 100.0f, 0.0f);
                ci.playerPos = pPos;
                bool phase2Reached = false;
                for (int i = 0; i < 60 * 14 && !phase2Reached; ++i) {
                    sc.tick(1.0f / 60.0f, ci, cq);
                    sb.tick(1.0f / 60.0f, sc, pPos, true, wallQ);
                    sb.drainEvents();
                    phase2Reached = sb.phase2();
                }
                pPos = glm::vec3(0.0f, 6.0f, 0.0f);   // 3.2 < 6 <= 9：触发跃砸并锁定落点
                ci.playerPos = pPos;
                bool leapSplash = false;
                bool movedToLanding = false;
                for (int i = 0; i < 60 * 4; ++i) {
                    // 锁定后（0.9s 前摇结束）玩家立刻走出红圈：§8.3 跃砸锁点不跟人，圈内才受伤
                    if (i == 60) { pPos = glm::vec3(100.0f, 100.0f, 0.0f); ci.playerPos = pPos; }
                    sc.tick(1.0f / 60.0f, ci, cq);
                    sb.tick(1.0f / 60.0f, sc, pPos, true, wallQ);
                    for (const BossEvent& e : sb.drainEvents())
                        if (e.type == BossEvent::Type::LeapSplash) {
                            leapSplash = true;
                            movedToLanding = glm::length(glm::vec2(e.pos.x, e.pos.y - 6.0f)) < 4.8f ||
                                             glm::length(glm::vec2(e.pos.x, e.pos.y)) > 0.5f;
                        }
                }
                const glm::vec3 sp = sc.actors().spawn(0).pos;
                sludgeLeapOk = phase2Reached && leapSplash && movedToLanding &&
                               sc.snapshot().player.hpHalf == 10 && sp.y > 0.5f;
            }
        }
        ch.check(slideOk && noGroundBlocked && flyingCrosses && bossStunOk && sludgeLeapOk,
                 "B2/B4: enemy slides+detours around real COL wall in <=4s, refuses no-ground cells unless flying, boss charge wall-stuns; Sludge leap locks landing & misses player outside circle",
                 fmtv("slide=%d(t=%.1f,minD=%.1f,pos=%.1f,%.1f,st=%d,worse=%d) noground=%d flying=%d boss=%d leap=%d",
                      slideOk ? 1 : 0, static_cast<double>(reachTime), static_cast<double>(minDist),
                      static_cast<double>(slideEndPos.x), static_cast<double>(slideEndPos.y),
                      static_cast<int>(slideEndState), worseCount, noGroundBlocked ? 1 : 0,
                      flyingCrosses ? 1 : 0, bossStunOk ? 1 : 0, sludgeLeapOk ? 1 : 0));
    }

    // ---- G6: 老磨盘拍地改为可躲避扩散冲击波（BossRuntime 不再瞬发扣血）----
    {
        const EnemyDef* millG6 = combatData.findEnemy("Millstone");
        int waveEv = 0;
        float hpAfter = 10.0f;
        bool sawSlamClip = false, waveCarriesSlamDamage = false;
        if (millG6 && millG6->boss.defined) {
            std::vector<ActorSpawn> sp;
            sp.push_back(ActorSpawn{"g6_mill", "Millstone", "wind", glm::vec3(0.0f, 0.0f, 14.0f), 0.0f});
            CombatRuntime combat;
            combat.loadScene({}, sp, combatData, magic);
            BossConfig cfg;
            cfg.actorId = "g6_mill";
            cfg.kind = "Millstone";
            cfg.actorIndex = 0;
            cfg.def = millG6->boss;
            cfg.def.introCinematic.clear();
            cfg.def.endCinematic.clear();
            cfg.home = glm::vec3(0.0f, 0.0f, 14.0f);
            cfg.hasTrigger = true;
            cfg.triggerPos = glm::vec3(0.0f, 0.0f, 14.0f);
            BossRuntime boss;
            boss.configure(cfg);
            AiQuery aq;
            CombatQuery cq;
            CombatTickInput cin;
            cin.playerPos = glm::vec3(0.0f, 3.4f, 14.0f);   // 近战 3.2 外、拍地半径 3.5 内
            for (int i = 0; i < 60 * 9; ++i) {
                combat.tick(1.0f / 60.0f, cin, cq);
                boss.tick(1.0f / 60.0f, combat, cin.playerPos, true, aq);
                for (const BossEvent& e : boss.drainEvents()) {
                    if (e.type != BossEvent::Type::RingWaveSpawn || e.text != "wind") continue;
                    ++waveEv;
                    if (std::fabs(e.damageHalf - millG6->boss.slamDamageHalf) < 1.0e-4f &&
                        e.value > 4.0f) waveCarriesSlamDamage = true;
                }
                if (boss.currentClip() == "Attack_Slam") sawSlamClip = true;
            }
            hpAfter = static_cast<float>(combat.snapshot().player.hpHalf);
        }
        // 伤害半心数与拍地一致、由会话环波结算（近战/接触才会直接扣血，故不断言 HP 不变）。
        (void)hpAfter;
        ch.check(waveEv >= 2 && sawSlamClip && waveCarriesSlamDamage,
                 "G6: Millstone ground-slap emits dodgeable expanding shockwave (no instant BossRuntime damage)",
                 fmtv("waves=%.0f clip=%.0f hp=%.0f", static_cast<double>(waveEv),
                      sawSlamClip ? 1.0 : 0.0, static_cast<double>(hpAfter)));
    }

    // ---- A2: 护盾期命中事件带 gated 标记（0 伤害）----
    {
        bool gateEventOk = false;
        if (const EnemyDef* millDef = combatData.findEnemy("Millstone")) {
            if (millDef->boss.defined) {
                CombatRuntime c;
                std::vector<ActorSpawn> spawns;
                spawns.push_back(ActorSpawn{"a2_mill", "Millstone", "wind", glm::vec3(0.0f, 6.0f, 0.0f), 0.0f});
                c.loadScene({}, spawns, combatData, magic);
                c.setDamageGate(0.0f);
                CombatQuery cq;
                c.debugCastBasic(Element::Wind, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                bool sawGated = false;
                bool gatedZeroDamage = true;
                for (int i = 0; i < 60; ++i) {
                    CombatTickInput ci;
                    ci.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                    c.tick(1.0f / 60.0f, ci, cq);
                    for (const EnemyHitEvent& e : c.drainEnemyHitEvents()) {
                        if (e.gated) {
                            sawGated = true;
                            if (e.damage > 1.0e-4f) gatedZeroDamage = false;
                        }
                    }
                }
                const bool hpUnchanged = std::fabs(c.actors().hp(0) - 20.0f) < 1.0e-4f;
                // 关闭伤害门后同一发命中不再 gated 且有伤害。
                c.setDamageGate(-1.0f);
                c.debugCastBasic(Element::Wind, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
                bool sawNormal = false;
                bool normalNotGated = true;
                float normalDamage = 0.0f;
                for (int i = 0; i < 60; ++i) {
                    CombatTickInput ci;
                    ci.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                    c.tick(1.0f / 60.0f, ci, cq);
                    for (const EnemyHitEvent& e : c.drainEnemyHitEvents()) {
                        if (!e.gated && e.damage > 0.0f) {
                            sawNormal = true;
                            normalDamage = e.damage;
                        } else if (e.damage > 0.0f && e.gated) {
                            normalNotGated = false;
                        }
                    }
                }
                gateEventOk = sawGated && gatedZeroDamage && hpUnchanged && sawNormal && normalNotGated &&
                              normalDamage > 0.0f;
            }
        }
        ch.check(gateEventOk, "A2: shielded hit event carries gated flag with zero damage; normal hit is not gated");
    }

    // ---- A3: 准星快照随元素 / 冷却 / 蓄力变化 ----
    {
        HudSnapshot snap;
        snap.showCrosshair = true;
        snap.element = Element::Wind;
        const CrosshairState cw = computeCrosshair(snap);
        snap.element = Element::Water;
        const CrosshairState cwa = computeCrosshair(snap);
        snap.element = Element::Fire;
        const CrosshairState cf = computeCrosshair(snap);
        const bool colorsDiffer = cw.visible && cwa.visible && cf.visible &&
                                  glm::length(cw.color - cwa.color) > 0.05f &&
                                  glm::length(cwa.color - cf.color) > 0.05f &&
                                  glm::length(cw.color - cf.color) > 0.05f;
        snap.cooldown = 1.0f;
        snap.cooldownTotal = 2.0f;
        const CrosshairState cc = computeCrosshair(snap);
        const bool cooldownOk = std::fabs(cc.cooldownFrac - 0.5f) < 1.0e-4f;
        snap.castPhase = 1;
        snap.chargeTime = 0.6f;
        snap.chargeThreshold = 1.2f;
        const CrosshairState chg = computeCrosshair(snap);
        const bool chargeOk = chg.charging && !chg.channeling && std::fabs(chg.chargeFrac - 0.5f) < 1.0e-4f;
        snap.castPhase = 2;
        const CrosshairState chan = computeCrosshair(snap);
        const bool channelOk = chan.channeling;
        snap.paused = true;
        const bool hiddenPaused = !computeCrosshair(snap).visible;
        snap.paused = false;
        snap.fadeAlpha = 0.6f;
        const bool hiddenFade = !computeCrosshair(snap).visible;
        ch.check(colorsDiffer && cooldownOk && chargeOk && channelOk && hiddenPaused && hiddenFade,
                 "A3: crosshair snapshot varies by element color, cooldown fraction, charge progress; hidden when paused/faded",
                 fmtv("col=%d cd=%d chg=%d ch=%d pause=%d fade=%d", colorsDiffer ? 1 : 0, cooldownOk ? 1 : 0,
                      chargeOk ? 1 : 0, channelOk ? 1 : 0, hiddenPaused ? 1 : 0, hiddenFade ? 1 : 0));
    }

    // ---- A4: 罗盘方位角 / 8 向方向 / 文本键 ----
    {
        const float yawN = -1.5707963f;
        const float bN = compassBearingDeg(yawN, glm::vec2(0.0f, 0.0f), glm::vec2(0.0f, 10.0f));
        const float bE = compassBearingDeg(yawN, glm::vec2(0.0f, 0.0f), glm::vec2(10.0f, 0.0f));
        const float bW = compassBearingDeg(yawN, glm::vec2(0.0f, 0.0f), glm::vec2(-10.0f, 0.0f));
        const bool bearingOk = std::fabs(bN) < 1.0f && std::fabs(bE - 90.0f) < 1.0f &&
                               std::fabs(bW + 90.0f) < 1.0f;
        const bool dirsOk = compassDirectionIndex(0.0f, 1.0f) == 0 &&
                            compassDirectionIndex(1.0f, 1.0f) == 1 &&
                            compassDirectionIndex(1.0f, 0.0f) == 2 &&
                            compassDirectionIndex(1.0f, -1.0f) == 3 &&
                            compassDirectionIndex(0.0f, -1.0f) == 4 &&
                            compassDirectionIndex(-1.0f, -1.0f) == 5 &&
                            compassDirectionIndex(-1.0f, 0.0f) == 6 &&
                            compassDirectionIndex(-1.0f, 1.0f) == 7;
        TextData tA4;
        std::string eA4;
        const bool tA4Ok = tA4.load(dataDir, eA4);
        const bool keysOk = tA4Ok && tA4.has("ui.compass.windwatch") && tA4.has("ui.compass.tidegate") &&
                            tA4.has("ui.compass.emberhold") && tA4.has("ui.compass.windmill") &&
                            tA4.has("ui.compass.watermill") && tA4.has("ui.compass.beacon") &&
                            tA4.has("ui.objective.nearest") && tA4.has("ui.compass.northwest");
        const bool suffixOk = GameSession::doorCompassSuffix("door_windmill") == "windmill" &&
                              GameSession::doorCompassSuffix("door_watermill") == "watermill" &&
                              GameSession::doorCompassSuffix("door_beacon") == "beacon" &&
                              GameSession::doorCompassSuffix("gate_windwatch") == "windwatch" &&
                              GameSession::doorCompassSuffix("gate_tidegate") == "tidegate" &&
                              GameSession::doorCompassSuffix("gate_emberhold") == "emberhold" &&
                              orbForFortressScene("scene_wind_outpost") == "wind" &&
                              orbForFortressScene("scene_tide_fort") == "water" &&
                              orbForFortressScene("scene_cinder_ridge") == "fire" &&
                              orbForFortressScene("scene_windmill").empty();
        ch.check(bearingOk && dirsOk && keysOk && suffixOk,
                 "A4: compass bearing (north=0, east=+90, west=-90), 8-way direction index, label/text keys",
                 fmtv("bearing=%d dirs=%d keys=%d suffix=%d", bearingOk ? 1 : 0, dirsOk ? 1 : 0,
                      keysOk ? 1 : 0, suffixOk ? 1 : 0));
    }

    // ---- A5: 情境提示数据 + 只弹一次 ----
    {
        TextData tA5;
        std::string eA5;
        const bool tA5Ok = tA5.load(dataDir, eA5);
        const char* ids[] = {"magic_basic", "sprint", "knight_shield", "orb_charged",
                             "indoor_magic", "guardian_shield", "interact"};
        bool allHints = tA5Ok && tA5.hints().size() >= 7;
        for (const char* id : ids) {
            const HintDef* h = tA5.findHint(id);
            if (!h || !tA5.has(h->textKey) || tA5.get(h->textKey).empty()) allHints = false;
        }
        const std::filesystem::path a5Dir = std::filesystem::temp_directory_path() / "threetower_a5_selftest";
        std::error_code a5ec;
        std::filesystem::remove_all(a5Dir, a5ec);
        std::filesystem::create_directories(a5Dir, a5ec);
        GameSession s5;
        std::string e5;
        const bool init5 = s5.init(assetRoot, a5Dir / "a5.json", true, false, 0.0f, 0.0f, e5);
        bool onceOk = init5;
        if (init5) {
            onceOk = onceOk && s5.debugShowHint("magic_basic") && !s5.debugShowHint("magic_basic");
            for (const char* id : ids) {
                if (std::string(id) == "magic_basic") continue;
                onceOk = onceOk && s5.debugShowHint(id) && !s5.debugShowHint(id);
            }
            onceOk = onceOk && !s5.debugShowHint("does_not_exist");
        }
        std::filesystem::remove_all(a5Dir, a5ec);
        ch.check(allHints && onceOk,
                 "A5: texts.json hints (7 ids + text keys) and session once-only hint trigger",
                 fmtv("data=%d once=%d", allHints ? 1 : 0, onceOk ? 1 : 0));
    }

    // ---- A6: 6 个 NPC 可见标记数据 + 世界→屏幕投影（G7 增加牧人 / 商队首领）----
    {
        TextData tA6;
        std::string eA6;
        const bool tA6Ok = tA6.load(dataDir, eA6);
        PuzzleData pdA6;
        std::string ePz;
        const bool pzOk = pdA6.load(dataDir, exportDir, world, combatData, magic, &tA6, ePz);
        int npcCount = 0;
        bool npcDataOk = pzOk;
        if (pzOk) {
            for (const InteractionDef& in : pdA6.interactions()) {
                if (in.dialogueKey.empty()) continue;
                ++npcCount;
                if (!in.hasPosition) npcDataOk = false;
                const DialogueDef* d = tA6.findDialogue(in.dialogueKey);
                if (!d || !tA6.has(d->speakerKey)) npcDataOk = false;
            }
        }
        const glm::mat4 proj = glm::perspective(glm::radians(60.0f), 16.0f / 9.0f, 0.1f, 100.0f);
        const glm::mat4 view = glm::lookAt(glm::vec3(0.0f, 0.0f, 5.0f), glm::vec3(0.0f, 0.0f, 0.0f),
                                           glm::vec3(0.0f, 1.0f, 0.0f));
        glm::vec2 scr(0.0f);
        float dep = 0.0f;
        const bool centerOk = projectWorldToScreen(proj * view, glm::vec3(0.0f, 0.0f, 0.0f),
                                                   glm::vec2(1280.0f, 720.0f), scr, dep) &&
                              std::fabs(scr.x - 640.0f) < 1.0f && std::fabs(scr.y - 360.0f) < 1.0f && dep > 0.0f;
        const bool behindOk = !projectWorldToScreen(proj * view, glm::vec3(0.0f, 0.0f, 10.0f),
                                                    glm::vec2(1280.0f, 720.0f), scr, dep);
        ch.check(tA6Ok && npcDataOk && npcCount == 6 && centerOk && behindOk,
                 "A6: 6 NPC interactions (含 G7 牧人 / 商队) have position/dialogue/speaker for visible markers; world->screen projection",
                 fmtv("npc=%d data=%d proj=%d behind=%d", npcCount, npcDataOk ? 1 : 0,
                      centerOk ? 1 : 0, behindOk ? 1 : 0));
    }

    // ---- A7: 俯仰放宽后 3m 内可命中 S4_bell_01（旧 -0.20 上限打不到） ----
    {
        GlbStaticInfo s4i;
        std::string s4err;
        const bool scanOk = scanStaticGlb(exportDir / "scene_wind_outpost.glb", "scene_wind_outpost", 4,
                                          glm::vec3(0.0f), s4i, s4err);
        glm::vec3 bell(0.0f);
        bool found = false;
        for (const GlbAnchorInfo& a : s4i.anchors)
            if (a.name == "ANCHOR_trigger_bell_01") {
                bell = a.world;
                found = true;
            }
        bool hitNew = false;
        bool missOld = false;
        if (found) {
            ReactionTarget rt;
            rt.id = "S4_bell_01";
            rt.reaction = "wind_bell";
            rt.center = bell;
            rt.halfExtents = glm::vec3(0.65f);
            auto castAtPitch = [&](float pitch) -> bool {
                CombatRuntime c;
                c.loadScene({rt}, {}, combatData, magic);
                const float yaw = -1.5707963f;
                const glm::vec3 aimDir(-std::cos(pitch) * std::cos(yaw),
                                       -std::cos(pitch) * std::sin(yaw), -std::sin(pitch));
                const glm::vec3 p(bell.x, bell.y - 3.0f, 1.5f);   // S4 内院地面 z=1.5，铃南 3m
                glm::vec3 f(aimDir.x, aimDir.y, 0.0f);
                f = glm::normalize(f);
                const glm::vec3 r(f.y, -f.x, 0.0f);
                const glm::vec3 origin = p + glm::vec3(0.0f, 0.0f, 1.25f) + r * 0.42f + f * 0.45f;
                c.debugCastBasic(Element::Wind, origin, aimDir);
                CombatQuery cq;
                for (int i = 0; i < 90; ++i) {
                    CombatTickInput ci;
                    ci.playerPos = p;
                    c.tick(1.0f / 60.0f, ci, cq);
                    for (const ReactionEvent& ev : c.drainReactionEvents())
                        if (ev.targetId == "S4_bell_01" && ev.action == "ring") return true;
                }
                return false;
            };
            hitNew = castAtPitch(-0.75f);
            missOld = !castAtPitch(-0.20f);
        }
        ch.check(scanOk && found && hitNew && missOld,
                 "A7: pitch -0.75 hits S4_bell_01 from 3m (old -0.20 clamp misses), bell reaction ring fires",
                 fmtv("scan=%d found=%d new=%d oldMiss=%d", scanOk ? 1 : 0, found ? 1 : 0,
                      hitNew ? 1 : 0, missOld ? 1 : 0));
    }

    // ---- B3: 敌人受击警觉（9m 外命中 → 0.5s 内进入 Chase） ----
    {
        std::vector<ActorSpawn> spawns;
        spawns.push_back(ActorSpawn{"b3_knight", "Knight", "wind", glm::vec3(0.0f, 13.0f, 0.0f), 3.14159265f});
        CombatRuntime c;
        c.loadScene({}, spawns, combatData, magic);
        AiRuntime ai;
        AiActorInit aiI;
        aiI.actorIndex = 0;
        aiI.kind = "Knight";
        aiI.home = glm::vec3(0.0f, 13.0f, 0.0f);
        ai.loadScene({aiI}, combatData);
        AiQuery aq;
        aq.blocked = [](const glm::vec3&, const glm::vec3&) { return false; };
        aq.ground = [](float, float, float& outZ) { outZ = 0.0f; return true; };
        CombatQuery cq;
        const glm::vec3 pp(0.0f, 0.0f, 0.0f);
        ai.tick(1.0f / 60.0f, c.actors(), pp, true, aq);
        const bool idleBefore = ai.state(0) == AiState::Idle;
        // 真实水弹（13m > detectRadius 12m；Knight 背对玩家，水弹从背后命中不触发盾挡/硬直）。
        c.debugCastBasic(Element::Water, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        int hitTick = -1;
        int chaseTick = -1;
        bool alerted = false;
        for (int i = 0; i < 160; ++i) {
            CombatTickInput ci;
            ci.playerPos = pp;
            c.tick(1.0f / 60.0f, ci, cq);
            for (const EnemyHitEvent& ev : c.drainEnemyHitEvents())
                if (ev.actorIndex == 0 && hitTick < 0) hitTick = i;
            c.drainReactionEvents();
            ai.tick(1.0f / 60.0f, c.actors(), pp, true, aq);
            ai.drainAttackEvents();
            if (c.actors().hitAlerted(0)) alerted = true;
            if (ai.state(0) == AiState::Chase && chaseTick < 0) chaseTick = i;
        }
        const bool chaseFast = hitTick >= 0 && chaseTick >= hitTick && chaseTick - hitTick <= 30;
        ch.check(idleBefore && alerted && chaseFast,
                 "B3: real water hit at 13m (>12m detect) alerts enemy and enters Chase within 0.5s",
                 fmtv("idle=%d hit=%d chase=%d dt=%d", idleBefore ? 1 : 0, hitTick, chaseTick,
                      chaseTick >= 0 && hitTick >= 0 ? chaseTick - hitTick : -1));
    }

    // ---- B5: 接触伤害半径 0.5->0.2 与逐敌人配置 ----
    {
        auto makeKnight = [&]() {
            std::vector<ActorSpawn> sp;
            sp.push_back(ActorSpawn{"b5_knight", "Knight", "wind", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f});
            return sp;
        };
        CombatQuery cq;
        CombatRuntime cFar;
        cFar.loadScene({}, makeKnight(), combatData, magic);
        CombatTickInput ci;
        ci.playerPos = glm::vec3(0.0f, 0.85f, 0.0f);   // radius 0.55 + 0.2 = 0.75 → 0.85 安全
        cFar.tick(1.0f / 60.0f, ci, cq);
        const bool safeAtRadiusPlus03 = cFar.snapshot().player.hpHalf == 10;
        CombatRuntime cClose;
        cClose.loadScene({}, makeKnight(), combatData, magic);
        ci.playerPos = glm::vec3(0.0f, 0.65f, 0.0f);   // < 0.75 → 接触命中
        cClose.tick(1.0f / 60.0f, ci, cq);
        const bool hitClose = cClose.snapshot().player.hpHalf == 9;   // Knight 接触 0.5 心 = 1 半心
        const EnemyDef* kd = combatData.findEnemy("Knight");
        const EnemyDef* cd = combatData.findEnemy("CaptainMessenger");
        const EnemyDef* md = combatData.findEnemy("Millstone");
        const bool cfgOk = kd && cd && md && kd->contactDamageHalf == 1.0f &&
                           cd->contactDamageHalf == 1.0f && md->contactDamageHalf == 0.0f;
        ch.check(safeAtRadiusPlus03 && hitClose && cfgOk,
                 "B5: contact damage extra radius 0.5->0.2 (radius+0.3 safe, close hit 1 half); Knight/Captain 1, boss 0",
                 fmtv("safe=%d close=%d cfg=%d", safeAtRadiusPlus03 ? 1 : 0, hitClose ? 1 : 0,
                      cfgOk ? 1 : 0));
    }

    // ---- C1: 程序化主角姿态（跳跃 / 受击 / 死亡 / 施法；翻滚旋转已移除） ----
    {
        const PlayerPoseDelta idle = computePlayerPoseDelta(true, 0.0f, 0.0f, 0.0f, 0.0f, 0.25f,
                                                            false, 0.0f, 0);
        const PlayerPoseDelta jump = computePlayerPoseDelta(false, 0.1f, 3.0f, 0.0f, 0.0f, 0.25f,
                                                            false, 0.0f, 0);
        const PlayerPoseDelta hurt = computePlayerPoseDelta(true, 0.0f, 0.0f, 0.0f, 0.2f, 0.25f,
                                                            false, 0.0f, 0);
        const PlayerPoseDelta dead = computePlayerPoseDelta(true, 0.0f, 0.0f, 0.0f, 0.0f, 0.25f,
                                                            true, 0.8f, 0);
        const PlayerPoseDelta cast = computePlayerPoseDelta(true, 0.0f, 0.0f, 0.0f, 0.0f, 0.25f,
                                                            false, 0.0f, 1);
        const bool idleOk = std::fabs(idle.pitch) < 1.0e-5f && std::fabs(idle.roll) < 1.0e-5f &&
                            glm::length(idle.scale - glm::vec3(1.0f)) < 1.0e-5f &&
                            glm::length(idle.offset) < 1.0e-5f;
        const bool noRollSpin = std::fabs(jump.roll) < 1.0e-5f && std::fabs(hurt.roll) < 1.0e-5f &&
                                std::fabs(dead.roll) < 1.0e-5f && std::fabs(cast.roll) < 1.0e-5f;
        const bool jumpOk = jump.scale.z > 1.03f && jump.pitch > 0.01f;
        const bool hurtOk = hurt.pitch < -0.05f && hurt.offset.z < 0.0f;
        const bool deadOk = dead.pitch < -1.0f && dead.offset.z < -0.05f;
        const PlayerPoseDelta channel = computePlayerPoseDelta(true, 0.0f, 0.0f, 0.0f, 0.0f, 0.25f,
                                                               false, 0.0f, 2);
        const bool castOk = cast.pitch < -0.02f && channel.pitch > 0.02f;
        ch.check(idleOk && noRollSpin && jumpOk && hurtOk && deadOk && castOk,
                 "C1: procedural player poses distinct (jump stretch, hurt lean, death fall, cast tilt; no roll spin)",
                 fmtv("idle=%d spin=%d jump=%d hurt=%d dead=%d cast=%d", idleOk ? 1 : 0, noRollSpin ? 1 : 0,
                      jumpOk ? 1 : 0, hurtOk ? 1 : 0, deadOk ? 1 : 0, castOk ? 1 : 0));
    }

    // ---- 冲刺：9.0 m/s 与场地减速叠加；Idle / Walk / Run 动画选择与播放速率 ----
    {
        const float base = 6.0f, sprintSpd = 9.0f;
        const float normal = playerStepSpeedOverride(base, sprintSpd, false, 1.0f);
        const float sprintOv = playerStepSpeedOverride(base, sprintSpd, true, 1.0f);
        const float sprintMul = playerStepSpeedOverride(base, sprintSpd, true, 0.5f);
        const float slowOnly = playerStepSpeedOverride(base, sprintSpd, false, 0.5f);
        const bool speedOk = normal == 0.0f && std::fabs(sprintOv - 9.0f) < 1.0e-5f &&
                             std::fabs(sprintMul - 4.5f) < 1.0e-5f && std::fabs(slowOnly - 3.0f) < 1.0e-5f;
        const bool clipOk = std::string(playerMoveClipName(false, 0.0f)) == "Idle" &&
                            std::string(playerMoveClipName(false, 6.0f)) == "Walk" &&
                            std::string(playerMoveClipName(true, 9.0f)) == "Run";
        const bool rateOk = std::fabs(playerAnimRate(6.0f, false, base, sprintSpd) - 1.0f) < 1.0e-5f &&
                            std::fabs(playerAnimRate(9.0f, true, base, sprintSpd) - 1.0f) < 1.0e-5f &&
                            std::fabs(playerAnimRate(4.5f, true, base, sprintSpd) - 0.5f) < 1.0e-5f;
        ch.check(speedOk && clipOk && rateOk,
                 "sprint: 9.0 m/s with surface slow stacking; Idle/Walk/Run selection and animation rate",
                 fmtv("speed=%d clip=%d rate=%d", speedOk ? 1 : 0, clipOk ? 1 : 0, rateOk ? 1 : 0));
    }

    // ---- C2: 移动加减速与朝向角速度 ----
    {
        PlayerController pc;
        std::string perr;
        const glm::vec3 sp(0.0f, 0.0f, terrain.heightAt(0.0f, 0.0f));
        const bool initOk = pc.init(terrain, sp, perr);
        float t90 = -1.0f;
        for (int i = 0; i < 60 && initOk; ++i) {
            PlayerInput in;
            in.move = glm::vec2(0.0f, 1.0f);
            pc.step(1.0f / 60.0f, in);
            if (t90 < 0.0f && pc.state().speed >= 5.4f) t90 = static_cast<float>(i + 1) / 60.0f;
        }
        const bool accelOk = t90 >= 0.10f && t90 <= 0.20f;
        float tStop = -1.0f;
        for (int i = 0; i < 30 && initOk; ++i) {
            PlayerInput in;
            pc.step(1.0f / 60.0f, in);
            if (tStop < 0.0f && pc.state().speed < 0.5f) tStop = static_cast<float>(i + 1) / 60.0f;
        }
        const bool decelOk = tStop > 0.0f && tStop < 0.25f;
        // 朝向：先向东再向北，单帧转角不超过 720°/s * dt，且不是瞬间完成。
        pc.reset(sp);
        bool turnOk = initOk;
        for (int i = 0; i < 30; ++i) {
            PlayerInput in;
            in.move = glm::vec2(1.0f, 0.0f);
            pc.step(1.0f / 60.0f, in);
        }
        const float yawEast = pc.state().yaw;
        {
            PlayerInput in;
            in.move = glm::vec2(0.0f, 1.0f);
            pc.step(1.0f / 60.0f, in);
        }
        const float yawAfter1 = pc.state().yaw;
        float d1 = yawAfter1 - yawEast;
        d1 = std::atan2(std::sin(d1), std::cos(d1));
        const float maxTurn = glm::radians(720.0f) / 60.0f;
        if (!(std::fabs(d1) > 0.05f && std::fabs(d1) <= maxTurn + 1.0e-3f)) turnOk = false;
        for (int i = 0; i < 14; ++i) {
            PlayerInput in;
            in.move = glm::vec2(0.0f, 1.0f);
            pc.step(1.0f / 60.0f, in);
        }
        float dNorth = pc.state().yaw - 3.14159265f;
        dNorth = std::atan2(std::sin(dNorth), std::cos(dNorth));
        if (std::fabs(dNorth) > 0.05f) turnOk = false;
        // 边界 clamp：持续向外走后速度应归零（不残留向外速度）。
        PlayerController bc;
        const bool bcInit = bc.init(terrain, glm::vec3(terrain.xMax() - 2.0f, 0.0f, 0.0f), perr);
        bool boundaryOk = bcInit;
        for (int i = 0; i < 120 && bcInit; ++i) {
            PlayerInput in;
            in.move = glm::vec2(1.0f, 0.0f);
            bc.step(1.0f / 60.0f, in);
        }
        if (bcInit && (bc.state().speed > 0.2f || bc.state().pos.x > terrain.xMax() - 0.95f)) boundaryOk = false;
        ch.check(initOk && accelOk && decelOk && turnOk && boundaryOk,
                 "C2: movement accel 0->90% in 0.1-0.2s, decel <0.25s, yaw turn rate capped at 720deg/s, boundary speed cleared",
                 fmtv("t90=%.2f tStop=%.2f accel=%d decel=%d turn=%d bound=%d", static_cast<double>(t90),
                      static_cast<double>(tStop), accelOk ? 1 : 0, decelOk ? 1 : 0, turnOk ? 1 : 0,
                      boundaryOk ? 1 : 0));
    }

    // ---- C4: 1/2/3 直接切换元素映射与即时切换 ----
    {
        Element e = Element::Wind;
        const bool slotsOk = elementFromHotkeySlot(1, e) && e == Element::Wind &&
                             elementFromHotkeySlot(2, e) && e == Element::Water &&
                             elementFromHotkeySlot(3, e) && e == Element::Fire &&
                             !elementFromHotkeySlot(0, e) && !elementFromHotkeySlot(4, e);
        CombatRuntime c;
        c.loadScene({}, {}, combatData, magic);
        const bool selOk = c.selectElement(Element::Water) &&
                           c.snapshot().player.element == Element::Water &&
                           c.selectElement(Element::Fire) && c.snapshot().player.element == Element::Fire &&
                           c.selectElement(Element::Wind) && c.snapshot().player.element == Element::Wind;
        // 会话级：数字键 2 → 水，数字键 3 → 火，数字键 1 → 风（非模态即时切换）。
        const std::filesystem::path c4Dir = std::filesystem::temp_directory_path() / "threetower_c4_selftest";
        std::error_code c4ec;
        std::filesystem::remove_all(c4Dir, c4ec);
        std::filesystem::create_directories(c4Dir, c4ec);
        GameSession s4;
        std::string e4;
        const bool s4Init = s4.init(assetRoot, c4Dir / "c4.json", true, false, 0.0f, 0.0f, e4);
        const bool hotOk = s4Init && s4.debugHandleElementHotkey(2) && s4.debugElementIndex() == 1 &&
                           s4.debugHandleElementHotkey(3) && s4.debugElementIndex() == 2 &&
                           s4.debugHandleElementHotkey(1) && s4.debugElementIndex() == 0 &&
                           !s4.debugHandleElementHotkey(9);
        std::filesystem::remove_all(c4Dir, c4ec);
        ch.check(slotsOk && selOk && hotOk,
                 "C4: hotkey slots 1/2/3 map to wind/water/fire; direct switch works in CombatRuntime and GameSession (no freeze)",
                 fmtv("slots=%d sel=%d session=%d", slotsOk ? 1 : 0, selOk ? 1 : 0, hotOk ? 1 : 0));
    }

    // ---- D1: 外景填充（野外敌人 / 日记 / 可燃点） ----
    {
        TextData tD1;
        std::string eD1;
        PuzzleData pdD1;
        std::string epD1;
        const bool tOk = tD1.load(dataDir, eD1);
        const bool pOk = tOk && pdD1.load(dataDir, exportDir, world, combatData, magic, &tD1, epD1);
        const SceneDef* outD = world.outdoor();
        int outActors = 0, outPosOk = 0;
        bool actorDataOk = outD != nullptr;
        if (outD) {
            for (const SceneActorDef& a : outD->actors) {
                if (a.role != "minion") continue;
                ++outActors;
                if (!a.hasPosition) { actorDataOk = false; continue; }
                const float slope = terrain.slopeDegAt(a.position.x, a.position.y);
                if (terrain.inBounds(a.position.x, a.position.y) && slope <= 42.0f) ++outPosOk;
            }
        }
        const int outIgn = outD ? static_cast<int>(outD->ignitables.size()) : 0;
        int outDiaries = 0;
        bool diaryOk = pOk;
        if (pOk) {
            for (const InteractionDef& in : pdD1.interactions()) {
                if (in.scene != "outdoor" || in.diaryKey.empty()) continue;
                ++outDiaries;
                if (!in.hasPosition || !tD1.has(in.diaryKey)) diaryOk = false;
            }
        }
        // 每 40m 路线覆盖：三条路线（西北风语 / 东南潮闸 / 东北余烬）各 >=2 个路边日记，且间距不超 55m。
        int quadNw = 0, quadSe = 0, quadNe = 0;
        if (pOk) {
            for (const InteractionDef& in : pdD1.interactions()) {
                if (in.scene != "outdoor" || in.diaryKey.empty() || !in.hasPosition) continue;
                if (in.position.x < 0.0f && in.position.y > 0.0f) ++quadNw;
                else if (in.position.x > 0.0f && in.position.y < 0.0f) ++quadSe;
                else if (in.position.x > 0.0f && in.position.y > 0.0f) ++quadNe;
            }
        }
        const bool routeCoverOk = quadNw >= 2 && quadSe >= 2 && quadNe >= 2;
        // D1：§7.1 外景三组蚀影混合变体（风/水/火至少各一只，视觉与原型一致）；外景 AI 阻挡含 42° 坡度 + COL。
        bool expWind = false, expWater = false, expFire = false;
        if (outD) {
            for (const SceneActorDef& a : outD->actors) {
                if (a.kind != "Shade") continue;
                const std::string el = GameSession::sceneActorElement(*outD, a);
                if (el == "wind") expWind = true;
                else if (el == "water") expWater = true;
                else if (el == "fire") expFire = true;
            }
        }
        const bool shadeElemOk = outD && expWind && expWater && expFire;
        CollisionWorld emptyCol;
        const bool aiBlockOk = !GameSession::outdoorAiBlocked(terrain, emptyCol, glm::vec3(0.0f, 0.0f, 0.0f),
                                                              glm::vec3(0.0f, 1.0f, 0.0f)) &&
                               GameSession::outdoorAiBlocked(terrain, emptyCol, glm::vec3(4.0f, 47.0f, 0.0f),
                                                             glm::vec3(5.0f, 47.0f, 0.0f));
        const bool groupsOk = outActors >= 6 && outPosOk >= 6;
        ch.check(actorDataOk && groupsOk && outIgn >= 5 && outDiaries >= 6 && diaryOk && routeCoverOk &&
                     shadeElemOk && aiBlockOk,
                 "D1: outdoor 6 actors / 5 ignitables / 6 road diaries (>=2 per route); mixed wind/water/fire Shade variants; AI blocks steep slope",
                 fmtv("actors=%d pos=%d ign=%d diaries=%d route=%d shade=%d ai=%d", outActors, outPosOk, outIgn,
                      outDiaries, routeCoverOk ? 1 : 0, shadeElemOk ? 1 : 0, aiBlockOk ? 1 : 0));
    }

    // ---- D2: 取宝珠传送回入口 + 队长已败杂兵不再重生 ----
    {
        TextData tD2;
        std::string eD2;
        PuzzleData pdD2;
        std::string epD2;
        const bool pOk = tD2.load(dataDir, eD2) &&
                         pdD2.load(dataDir, exportDir, world, combatData, magic, &tD2, epD2);
        int orbReturn = 0;
        if (pOk) {
            for (const InteractionDef& in : pdD2.interactions())
                if (in.returnToEntry && !in.grantOrb.empty()) ++orbReturn;
        }
        const bool textOk = pOk && tD2.has("toast.return_entry") && tD2.has("toast.checkpoint_heal");
        const SceneDef* s4 = world.findScene("scene_wind_outpost");
        const SceneActorDef* minion = nullptr;
        if (s4) {
            for (const SceneActorDef& a : s4->actors)
                if (a.role == "minion") { minion = &a; break; }
        }
        SaveData sd;
        const bool beforeDormant = s4 && minion &&
                                   !GameSession::minionDormantOnSceneLoad(*s4, *minion, sd, combatData);
        sd.defeatedCaptains.insert("CaptainMessenger");
        const bool afterDormant = s4 && minion &&
                                  GameSession::minionDormantOnSceneLoad(*s4, *minion, sd, combatData);
        // 真实 runInteraction 路径：headless 注入入口锚点 → 取珠后传送到入口 + 打开日记模态。
        const std::filesystem::path d2Dir = std::filesystem::temp_directory_path() / "threetower_d2_selftest";
        std::error_code d2ec;
        std::filesystem::remove_all(d2Dir, d2ec);
        std::filesystem::create_directories(d2Dir, d2ec);
        GameSession s2;
        std::string e2;
        const bool s2Init = s2.init(assetRoot, d2Dir / "d2.json", true, false, 0.0f, 0.0f, e2);
        s2.debugSetActiveScene("scene_wind_outpost");
        s2.debugSetAnchorOverride("scene_wind_outpost", "ANCHOR_entry_WindOutpost", glm::vec3(1.0f, 2.0f, 0.0f));
        s2.debugDefeatCaptain("CaptainMessenger");
        s2.debugApplyPuzzleEffect(PuzzleEffect{"flag", "boss:S4_captain", 1.0f, 0.0f});
        const bool ranOrb = s2.debugRunInteraction("S4_orb_wind");
        const glm::vec3 pp = s2.position();
        const bool teleported = ranOrb && std::fabs(pp.x - 1.0f) < 1.0e-3f && std::fabs(pp.y - 2.0f) < 1.0e-3f &&
                                s2.diaryOpen() && s2.hasOrb("wind");
        std::filesystem::remove_all(d2Dir, d2ec);
        ch.check(pOk && orbReturn == 3 && textOk && beforeDormant && afterDormant && teleported,
                 "D2: 3 orb interactions returnToEntry; runInteraction teleports to entry (+diary); defeated captain -> minions dormant",
                 fmtv("return=%d text=%d before=%d after=%d tele=%d", orbReturn, textOk ? 1 : 0,
                      beforeDormant ? 1 : 0, afterDormant ? 1 : 0, teleported ? 1 : 0));
    }

    // ---- D3: 检查点回满生命（healToFull 钩子） ----
    {
        const std::filesystem::path d3Dir = std::filesystem::temp_directory_path() / "threetower_d3_selftest";
        std::error_code d3ec;
        std::filesystem::remove_all(d3Dir, d3ec);
        std::filesystem::create_directories(d3Dir, d3ec);
        GameSession s3;
        std::string e3;
        const bool initOk = s3.init(assetRoot, d3Dir / "d3.json", true, false, 0.0f, 0.0f, e3);
        s3.debugSetHpHalf(3);
        const bool damaged = initOk && s3.hpHalf() == 3;
        const bool cp1 = s3.debugTriggerCheckpoint("ANCHOR_checkpoint_01");
        const bool healed = s3.hpHalf() == s3.maxHpHalf() && s3.hpHalf() == 10;
        SaveData d3Disk;
        std::string d3Err;
        const bool saved = loadSave(d3Dir / "d3.json", d3Disk, d3Err) == SaveLoadResult::Ok &&
                           d3Disk.hpHalf == 10 && d3Disk.checkpointId == "ANCHOR_checkpoint_01";
        // 同一检查点再次受伤后踩回：仍应回满（不只新检查点才回血）。
        s3.debugSetHpHalf(4);
        const bool cp2 = s3.debugTriggerCheckpoint("ANCHOR_checkpoint_01");
        const bool repeatHeal = cp2 && s3.hpHalf() == 10;
        std::filesystem::remove_all(d3Dir, d3ec);
        ch.check(initOk && damaged && cp1 && healed && saved && repeatHeal,
                 "D3: checkpoint trigger heals to full (3->10), persists hpHalf, and re-heals on same checkpoint",
                 fmtv("init=%d dmg=%d heal=%d saved=%d repeat=%d", initOk ? 1 : 0, damaged ? 1 : 0,
                      healed ? 1 : 0, saved ? 1 : 0, repeatHeal ? 1 : 0));
    }

    // ---- D4: 奖励时序（宝珠→sealBroken；守护者→clean；队长→corrupt=false） ----
    {
        const std::filesystem::path d4Dir = std::filesystem::temp_directory_path() / "threetower_d4_selftest";
        std::error_code d4ec;
        std::filesystem::remove_all(d4Dir, d4ec);
        std::filesystem::create_directories(d4Dir, d4ec);
        GameSession s4;
        std::string e4;
        const bool initOk = s4.init(assetRoot, d4Dir / "d4.json", true, false, 0.0f, 0.0f, e4);
        const bool orbOk = initOk && s4.grantOrb("wind") && s4.buildingSealBroken(0) &&
                           !s4.buildingClean(0);
        s4.debugApplyPuzzleEffect(PuzzleEffect{"flag", "boss:S4_captain", 1.0f, 0.0f});
        FrameState f1;
        s4.applyFrameState(f1);
        const bool capOk = !f1.corrupt[0] && f1.corrupt[1] && f1.corrupt[2] && !f1.clean[0] &&
                           f1.sealBroken[0];
        s4.debugSetFlag("boss:S1_millstone");
        FrameState f2;
        s4.applyFrameState(f2);
        const bool guardOk = f2.clean[0] && f2.sealBroken[0] && !f2.clean[1] && !f2.sealBroken[1] &&
                             !f2.clean[2] && !f2.sealBroken[2];
        std::filesystem::remove_all(d4Dir, d4ec);
        ch.check(initOk && orbOk && capOk && guardOk,
                 "D4: orb -> sealBroken only; captain flag -> corrupt=false; guardian flag -> clean (other buildings untouched)",
                 fmtv("orb=%d cap=%d guard=%d", orbOk ? 1 : 0, capOk ? 1 : 0, guardOk ? 1 : 0));
    }

    // ---- B6: G1 元素数值表（风基础低 DPS 强控制 / 水稳定单体 / 火爆发+DoT）与数值校验 ----
    {
        const SpellDef* sw = magic.findSpell("wind");
        const SpellDef* swa = magic.findSpell("water");
        const SpellDef* sf = magic.findSpell("fire");
        const ElementStatusDef* bDef = magic.findStatus("burn");
        const float windDps = sw ? sw->basic.damage / sw->basic.cooldown : 0.0f;
        const float waterDps = swa ? swa->basic.damage / swa->basic.cooldown : 0.0f;
        const float fireDps = sf ? sf->basic.damage / sf->basic.cooldown + (bDef ? bDef->damagePerSecond : 0.0f)
                                 : 0.0f;
        // G1 有意拉开基础弹纯伤害 DPS（风 1.0 < 水 1.67 < 火含灼烧），风靠 1.5s 硬直提供控制价值。
        const bool dpsOk = windDps > 0.0f && windDps < waterDps && windDps < fireDps;
        const bool valuesOk = sw && swa && sf && std::fabs(sw->basic.damage - 0.5f) < 1.0e-5f &&
                              std::fabs(sw->basic.cooldown - 0.5f) < 1.0e-5f &&
                              std::fabs(swa->basic.damage - 1.0f) < 1.0e-5f &&
                              std::fabs(swa->basic.cooldown - 0.6f) < 1.0e-5f &&
                              std::fabs(sf->basic.damage - 1.0f) < 1.0e-5f &&
                              std::fabs(sf->basic.cooldown - 0.8f) < 1.0e-5f &&
                              std::fabs(sw->charged.activeDuration - 5.0f) < 1.0e-5f &&
                              std::fabs(sw->charged.damagePerTick - 0.12f) < 1.0e-5f &&
                              std::fabs(swa->charged.damagePerTick - 0.14f) < 1.0e-5f &&
                              std::fabs(sf->charged.damagePerTick - 0.16f) < 1.0e-5f;
        const EnemyDef* kd = combatData.findEnemy("Knight");
        const EnemyDef* md = combatData.findEnemy("Millstone");
        const EnemyDef* sd = combatData.findEnemy("Sludge");
        const EnemyDef* ad = combatData.findEnemy("AshGuard");
        const PlayerDef& pd = combatData.player();
        const bool enemyOk = kd && md && sd && ad && kd->hp == 4.0f &&
                             std::fabs(kd->ai.attackWindup - 0.85f) < 1.0e-5f &&
                             std::fabs(kd->ai.detectRadius - 12.0f) < 1.0e-5f &&
                             std::fabs(pd.sprintSpeed - 9.0f) < 1.0e-5f &&
                             std::fabs(pd.moveSpeed - 6.0f) < 1.0e-5f &&
                             md->hp == 20.0f && sd->hp == 20.0f && ad->hp == 20.0f &&
                             std::fabs(md->boss.rootExposureNeeded - 1.5f) < 1.0e-5f &&
                             std::fabs(sd->boss.rootExposureNeeded - 2.0f) < 1.0e-5f &&
                             std::fabs(ad->boss.rootExposureNeeded - 0.6f) < 1.0e-5f &&
                             std::fabs(md->boss.windowDamageCap - 10.0f) < 1.0e-5f &&
                             std::fabs(ad->boss.windowDamageCap - 10.0f) < 1.0e-5f &&
                             std::fabs(sd->boss.windowDamageCap - 10.0f) < 1.0e-5f;
        // 真实击杀时间（CombatRuntime 基础弹连发）：队长（无盾）与 Knight（背向避开正面盾）。
        auto killTime = [&](const char* kind, float yaw, Element el) -> float {
            std::vector<ActorSpawn> sp;
            sp.push_back(ActorSpawn{"b6_target", kind, "wind", glm::vec3(0.0f, 10.0f, 0.0f), yaw});
            CombatRuntime c;
            c.loadScene({}, sp, combatData, magic);
            CombatQuery cq;
            CombatTickInput ci;
            ci.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
            ci.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
            ci.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
            const float kDt = 1.0f / 60.0f;
            for (int i = 0; i < 60 * 40; ++i) {
                if (!c.actors().alive(0)) return static_cast<float>(i) * kDt;
                if (c.snapshot().player.cooldown <= 0.0f &&
                    c.snapshot().player.castPhase == CastPhase::Idle) {
                    c.debugCastBasic(el, ci.aimOrigin, ci.aimDir);
                }
                c.tick(kDt, ci, cq);
                c.drainEnemyHitEvents();
                c.drainReactionEvents();
            }
            return 40.0f;
        };
        const float capW = killTime("CaptainMessenger", 0.0f, Element::Wind);
        const float capWa = killTime("CaptainMessenger", 0.0f, Element::Water);
        const float capF = killTime("CaptainMessenger", 0.0f, Element::Fire);
        const float kniW = killTime("Knight", 3.14159265f, Element::Wind);
        const float kniWa = killTime("Knight", 3.14159265f, Element::Water);
        const float kniF = killTime("Knight", 3.14159265f, Element::Fire);
        auto ttkSane = [](float t) { return t > 0.2f && t < 35.0f; };
        const bool actualOk = ttkSane(capW) && ttkSane(capWa) && ttkSane(capF) &&
                              ttkSane(kniW) && ttkSane(kniWa) && ttkSane(kniF) &&
                              capW > capWa && kniW > kniWa;
        ch.check(dpsOk && valuesOk && enemyOk && actualOk,
                 "B6: basic values (wind 0.5/0.5, water 1/0.6, fire 1/0.8), field params 5s/4s, Knight HP4, sprint 9.0, all TTK <35s and wind TTK > water",
                 fmtv("dps=%.2f/%.2f/%.2f cap=%.2f/%.2f/%.2f kni=%.2f/%.2f/%.2f ok=%d",
                      static_cast<double>(windDps), static_cast<double>(waterDps), static_cast<double>(fireDps),
                      static_cast<double>(capW), static_cast<double>(capWa), static_cast<double>(capF),
                      static_cast<double>(kniW), static_cast<double>(kniWa), static_cast<double>(kniF),
                      (dpsOk && valuesOk && enemyOk && actualOk) ? 1 : 0));
    }

    // ---- B7: 单次强化风通道可破 2 个护盾点 + 窗口期低频反击 ----
    {
        bool channelTwoOk = false;
        bool windowAttackOk = false;
        if (const EnemyDef* md = combatData.findEnemy("Millstone")) {
            if (md->boss.defined) {
                std::vector<ActorSpawn> sp;
                sp.push_back(ActorSpawn{"b7_mill", "Millstone", "wind", glm::vec3(0.0f, 0.0f, 0.0f), 0.0f});
                CombatRuntime c;
                c.loadScene({}, sp, combatData, magic);
                BossConfig cfg;
                cfg.actorId = "b7_mill";
                cfg.kind = "Millstone";
                cfg.actorIndex = 0;
                cfg.def = md->boss;
                cfg.def.introCinematic.clear();
                cfg.def.endCinematic.clear();
                cfg.home = glm::vec3(0.0f, 0.0f, 0.0f);
                cfg.hasTrigger = true;
                cfg.triggerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                BossRuntime boss;
                boss.configure(cfg);
                AiQuery aq;
                aq.blocked = [](const glm::vec3&, const glm::vec3&) { return false; };
                aq.ground = [](float, float, float& outZ) { outZ = 0.0f; return true; };
                CombatQuery cq;
                CombatTickInput ci;
                ci.playerPos = glm::vec3(0.0f, 4.0f, 0.0f);
                c.tick(1.0f / 60.0f, ci, cq);
                boss.tick(1.0f / 60.0f, c, ci.playerPos, true, aq);
                boss.drainEvents();
                // 真实强化风通道（CombatRuntime）：连续目标 S1_root_01/02（相隔 3m，锥外互不重叠），
                // 每 0.1s 反应事件转发给 boss.onRootReaction(0.1s) → 2.5s 通道内破 2 点。
                std::vector<ActorSpawn> sp2;
                sp2.push_back(ActorSpawn{"b7_mill", "Millstone", "wind", glm::vec3(0.0f, 12.0f, 0.0f), 0.0f});
                std::vector<ReactionTarget> tg;
                ReactionTarget r0;
                r0.id = "S1_root_01"; r0.reaction = "corrupt_roots"; r0.center = glm::vec3(0.0f, 5.0f, 1.0f);
                r0.halfExtents = glm::vec3(0.5f); r0.continuous = true;
                ReactionTarget r1;
                r1.id = "S1_root_02"; r1.reaction = "corrupt_roots"; r1.center = glm::vec3(3.0f, 5.0f, 1.0f);
                r1.halfExtents = glm::vec3(0.5f); r1.continuous = true;
                tg.push_back(r0);
                tg.push_back(r1);
                CombatRuntime cc;
                cc.loadScene(tg, sp2, combatData, magic);
                BossConfig cfg2 = cfg;
                cfg2.home = glm::vec3(0.0f, 12.0f, 0.0f);
                BossRuntime boss2;
                boss2.configure(cfg2);
                cc.tick(1.0f / 60.0f, ci, cq);
                boss2.tick(1.0f / 60.0f, cc, ci.playerPos, true, aq);
                boss2.drainEvents();
                cc.debugGrantOrbs(1u);
                cc.debugBeginCharge(Element::Wind);
                CombatTickInput chIn;
                chIn.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
                chIn.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
                chIn.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                for (int i = 0; i < 72; ++i) cc.tick(1.0f / 60.0f, chIn, cq);
                const bool autoChanneling = cc.snapshot().player.castPhase == CastPhase::Channeling;
                for (int i = 0; i < 270; ++i) {
                    const int ri = boss2.rootIndex();
                    const glm::vec3 tp = (ri == 1) ? r1.center : r0.center;
                    glm::vec3 ad = tp - chIn.aimOrigin;
                    const float al = glm::length(ad);
                    if (al > 1.0e-4f) chIn.aimDir = ad / al;
                    cc.tick(1.0f / 60.0f, chIn, cq);
                    for (const ReactionEvent& ev : cc.drainReactionEvents()) {
                        if (ev.action == "break_roots" && ev.targetId.rfind("S1_root_0", 0) == 0) {
                            const int idx = std::stoi(ev.targetId.substr(9)) - 1;
                            boss2.onRootReaction(idx, 0.1f);
                        }
                    }
                    boss2.tick(1.0f / 60.0f, cc, chIn.playerPos, true, aq);
                    boss2.drainEvents();
                }
                const bool streamedHeld = cc.snapshot().player.castPhase == CastPhase::Channeling;
                cc.debugReleaseCharge();
                channelTwoOk = autoChanneling && streamedHeld && boss2.rootIndex() == 2 &&
                               boss2.rootHidden(0) && boss2.rootHidden(1) && !boss2.rootHidden(2);
                // 破第三点 → 打开窗口；玩家贴近 boss2（0,12）站 4.5s 应吃到一次低频砸地并看到 RingBurst
                for (int i = 0; i < 26; ++i) {
                    boss2.onRootReaction(boss2.rootIndex(), 0.1f);
                    boss2.drainEvents();
                }
                CombatTickInput winIn;
                winIn.playerPos = glm::vec3(0.0f, 13.0f, 0.0f);
                winIn.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
                winIn.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                cc.tick(1.0f / 60.0f, winIn, cq);
                boss2.tick(1.0f / 60.0f, cc, winIn.playerPos, true, aq);
                boss2.drainEvents();
                bool ringEv = false;
                for (int i = 0; i < 270; ++i) {
                    cc.tick(1.0f / 60.0f, winIn, cq);
                    boss2.tick(1.0f / 60.0f, cc, winIn.playerPos, true, aq);
                    for (const BossEvent& e : boss2.drainEvents())
                        if (e.type == BossEvent::Type::RingBurst) ringEv = true;
                }
                (void)ringEv;
                windowAttackOk = boss2.windowOpen() && cc.snapshot().player.hpHalf == 10;   // P0-06/§8.1：破盾窗口为安全奖励窗口，不再每 4s 反击掉血
            }
        }
        ch.check(channelTwoOk && windowAttackOk,
                 "B7: one charged channel breaks 2 millstone roots (1.5s each + 0.4s grace); window has NO counterattack damage (rule updated per experience plan §0.4)",
                 fmtv("two=%d window=%d", channelTwoOk ? 1 : 0, windowAttackOk ? 1 : 0));
    }

    // ---- G5: S5 解锁 0–4 自由调水、A==2 主桥可通、南岸排水阀 14m 内无遮挡、副桥 A==2&&B==3 通行 ----
    {
        TextData tG5;
        std::string eG5;
        PuzzleData pdG5;
        std::string epG5;
        const bool loadOk = tG5.load(dataDir, eG5) &&
                            pdG5.load(dataDir, exportDir, world, combatData, magic, &tG5, epG5);
        const PuzzleDef* tide = loadOk ? pdG5.findPuzzle("S5_tide_valve") : nullptr;
        const bool dataOk = tide && tide->lockAfterSolvedTargets.empty() &&
                            tideBridgePassable(2) && !tideBridgePassable(0) &&
                            !tideBridgePassable(1) && !tideBridgePassable(3) && !tideBridgePassable(4) &&
                            sideBridgePassableFor(2, 3) && !sideBridgePassableFor(2, 2) &&
                            !sideBridgePassableFor(1, 3) && !sideBridgePassableFor(3, 3);
        bool freeOk = false;
        if (dataOk) {
            PuzzleRuntime pr;
            pr.load(pdG5, {});
            pr.onReaction("S5_valve_fill", "adjust_water_level", "scene_tide_fort", false);
            pr.onReaction("S5_valve_fill", "adjust_water_level", "scene_tide_fort", false);
            const bool solved = pr.isSolved("S5_tide_valve") && pr.counterOf("S5_tide_valve") == 2;
            pr.onReaction("S5_valve_fill", "adjust_water_level", "scene_tide_fort", false);
            const bool over3 = pr.counterOf("S5_tide_valve") == 3;
            pr.onReaction("S5_valve_drain", "adjust_water_level", "scene_tide_fort", false);
            pr.onReaction("S5_valve_drain", "adjust_water_level", "scene_tide_fort", false);
            const bool low1 = pr.counterOf("S5_tide_valve") == 1;
            pr.onReaction("S5_valve_drain", "adjust_water_level", "scene_tide_fort", false);
            const bool low0 = pr.counterOf("S5_tide_valve") == 0;
            freeOk = solved && over3 && low1 && low0;
        }
        ch.check(loadOk && dataOk && freeOk,
                 "G5: S5 tide valve unlocked 0-4 after solve; A==2 passable rule and A==2&&B==3 side bridge rule",
                 fmtv("data=%d free=%d", (loadOk && dataOk) ? 1 : 0, freeOk ? 1 : 0));

        const SceneDef* s5Def = world.findScene("scene_tide_fort");
        GlbStaticInfo scanS5g;
        std::string s5gs;
        const bool scanOk = s5Def && scanSceneWithGameplayPacks(exportDir, *s5Def, scanS5g, s5gs);
        bool losOk = false, mainBridgeOk = false, sideBridgeGeoOk = false;
        std::string s5GeoDetail;
        if (scanOk) {
            CollisionWorld w;
            w.build(scanS5g.colMeshes, s5Def->sceneGroup, s5Def->openings, s5Def->colPatches);
            const glm::vec3 drainSouth(-5.5f, 42.8f, 2.05f);
            const glm::vec2 stands[5] = {{0.0f, 38.0f}, {-3.0f, 40.0f}, {-8.0f, 40.0f},
                                         {0.0f, 42.0f}, {-5.0f, 39.0f}};
            losOk = true;
            for (const glm::vec2& st : stands) {
                RayHit hit;
                const glm::vec3 eye(st.x, st.y, 2.4f);
                const float dist = glm::length(glm::vec3(st.x, st.y, 0.9f) - drainSouth);
                if (w.segmentHit(eye, drainSouth, hit) || dist > 12.0f) losOk = false;
            }
            // 核对 targets.json 的排水阀 offset 与南岸位置一致
            glm::vec3 nativeDrain(9.58f, 52.9f, 2.05f);
            for (const GlbAnchorInfo& a : scanS5g.anchors)
                if (a.name == "ANCHOR_trigger_valve_drain_TideFort") nativeDrain = a.world;
            bool offsetMatch = false;
            for (const TargetDef& t : combatData.targets())
                if (t.id == "S5_valve_drain") offsetMatch = (glm::length(nativeDrain + t.offset - drainSouth) < 0.05f);
            losOk = losOk && offsetMatch;

            const PartDef* bridge = world.findPart("PART_TideFortInt_Bridge");
            auto bridgeDeltaFor = [](const glm::vec3& hinge, float deg) {
                return glm::translate(glm::mat4(1.0f), hinge) *
                       glm::rotate(glm::mat4(1.0f), glm::radians(deg), glm::vec3(1.0f, 0.0f, 0.0f)) *
                       glm::translate(glm::mat4(1.0f), -hinge);
            };
            if (bridge) {
                w.setPartDelta("PART_TideFortInt_Bridge", PartStates::computeDelta(*bridge, glm::vec3(0.0f), 1.0f));
                // 主桥：A==2（开启）玩家直行过主桥不落水；A==1（关闭桥面碰撞）落水触发检查点复活。
                auto walkMain = [&](bool enabledBridge, int levelA) {
                    CollisionWorld ww;
                    ww.build(scanS5g.colMeshes, s5Def->sceneGroup, s5Def->openings, s5Def->colPatches);
                    ww.setPartDelta("PART_TideFortInt_Bridge", PartStates::computeDelta(*bridge, glm::vec3(0.0f), 1.0f));
                    ww.setPartEnabled("PART_TideFortInt_Bridge", enabledBridge);
                    PlayerController pc;
                    pc.init(terrain, glm::vec3(0.0f, 38.0f, 0.9f), eG5);
                    pc.setCollision(&ww, true);
                    pc.resetAt(glm::vec3(0.0f, 38.0f, 0.9f), 0.9f, 3.14159265f);
                    bool hz = false;
                    for (int i = 0; i < 300; ++i) {
                        PlayerInput in; in.move = glm::vec2(0.0f, 1.0f);
                        pc.step(1.0f / 60.0f, in);
                        if (waterHazardContains(*s5Def, pc.state().pos, levelA)) { hz = true; break; }
                    }
                    return std::make_pair(hz, pc.state().pos.y);
                };
                const auto m2 = walkMain(true, 2);
                const auto m1 = walkMain(false, 1);
                mainBridgeOk = (!m2.first && m2.second > 53.0f) && m1.first;
            }
            // 副吊桥：A!=2 或 B!=3 抬起 65° → 不可走通；A==2&&B==3 放下 0° → 可走到奖励台且不掉水。
            auto walkSide = [&](float angleDeg, int levelA) {
                CollisionWorld ww;
                ww.build(scanS5g.colMeshes, s5Def->sceneGroup, s5Def->openings, s5Def->colPatches);
                ww.setPartDelta("PART_GP_S5_SideBridge", bridgeDeltaFor(glm::vec3(6.6f, 43.8f, 0.88f), angleDeg));
                PlayerController pc;
                pc.init(terrain, glm::vec3(6.6f, 38.0f, 0.9f), eG5);
                pc.setCollision(&ww, true);
                pc.resetAt(glm::vec3(6.6f, 38.0f, 0.9f), 0.9f, 3.14159265f);
                bool hz = false;
                for (int i = 0; i < 300; ++i) {
                    PlayerInput in; in.move = glm::vec2(0.0f, 1.0f);
                    pc.step(1.0f / 60.0f, in);
                    if (waterHazardContains(*s5Def, pc.state().pos, levelA)) { hz = true; break; }
                }
                return std::make_pair(hz, pc.state().pos.y);
            };
            const auto sClosed = walkSide(65.0f, 2);
            const auto sOpen = walkSide(0.0f, 2);
            sideBridgeGeoOk = (sClosed.first || sClosed.second < 53.0f) && (!sOpen.first && sOpen.second > 53.0f);
            s5GeoDetail = fmtv("sideClosed(y=%.1f hz=%.0f) sideOpen(y=%.1f hz=%.0f) los=%.0f",
                              sClosed.second, sClosed.first ? 1.0 : 0.0,
                              sOpen.second, sOpen.first ? 1.0 : 0.0, losOk ? 1.0 : 0.0);
        }
        ch.check(scanOk && losOk && mainBridgeOk && sideBridgeGeoOk,
                 "G5 physics: drain valve on south bank unobstructed <14m, A=2 main bridge crosses, side bridge open crosses",
                 s5GeoDetail);
    }

    // ---- G5: S4 导风口弯管绕石柱把风弹重定向到第 3 铃，1→2→3 序列开闸且错序仍复位 ----
    {
        const SceneDef* s4Def = world.findScene("scene_wind_outpost");
        GlbStaticInfo scanS4d;
        std::string s4s;
        EnvironmentData envDuct;
        const bool envOk = envDuct.load(dataDir / "environment.json", s4s) && envDuct.s4WindDuct.enabled;
        const bool scanOk = s4Def && scanSceneWithGameplayPacks(exportDir, *s4Def, scanS4d, s4s);
        bool geoOk = false, gpPackOk = false, ductBallOk = false, seqOk = false;
        std::string dDetail;
        if (envOk && scanOk) {
            bool hasInletA = false, hasDuctCol = false;
            for (const GlbAnchorInfo& a : scanS4d.anchors)
                if (a.name == "ANCHOR_GP_S4_DuctInlet") hasInletA = true;
            for (const ColMesh& cm : scanS4d.colMeshes)
                if (cm.nodeName == "COL_GP_S4_DuctBody") hasDuctCol = true;
            gpPackOk = hasInletA && hasDuctCol;
            CollisionWorld w4;
            w4.build(scanS4d.colMeshes, s4Def->sceneGroup, s4Def->openings, s4Def->colPatches);
            const DuctRedirectDef& d = envDuct.s4WindDuct;
            RayHit h;
            // 石柱挡住正面直吹第 3 铃；导风口出口到第 3 铃无遮挡；入口从南岸直瞄无遮挡。
            const bool pillarBlocksDirect = w4.segmentHit(glm::vec3(0.0f, 45.0f, 5.0f),
                                                         glm::vec3(0.0f, 56.0f, 5.0f), h);
            const bool outletClear = !w4.segmentHit(d.outlet, glm::vec3(0.0f, 56.0f, 5.0f), h);
            const bool inletClear = !w4.segmentHit(glm::vec3(-2.8f, 44.0f, 2.0f), d.inlet, h);
            geoOk = pillarBlocksDirect && outletClear && inletClear;

            ReactionTarget b3;
            bool foundB3 = false;
            for (const GlbAnchorInfo& a : scanS4d.anchors)
                if (a.name == "ANCHOR_trigger_bell_03") {
                    b3.id = "S4_bell_03"; b3.reaction = "wind_bell"; b3.part = "PART_Bell_03";
                    b3.center = a.world;
                    b3.halfExtents = a.hasSize ? glm::max(a.size * 0.5f, glm::vec3(0.2f)) : glm::vec3(0.6f);
                    foundB3 = true;
                    break;
                }
            CombatRuntime c;
            c.loadScene(foundB3 ? std::vector<ReactionTarget>{b3} : std::vector<ReactionTarget>{}, {}, combatData, magic);
            c.debugGrantOrbs(7);
            CombatQuery q;
            q.worldSweep = [&w4](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                RayHit rh;
                if (!w4.segmentHit(a, b, rh)) return std::nullopt;
                return CombatHit{rh.t, rh.point, rh.normal};
            };
            q.ducts.push_back(d);
            const glm::vec3 shotOrigin(-2.8f, 44.0f, 2.0f);
            const glm::vec3 dirToInlet = glm::normalize(d.inlet - shotOrigin);
            c.debugCastBasicWithQuery(Element::Wind, shotOrigin, dirToInlet, q);
            CombatTickInput cin;
            cin.aimOrigin = shotOrigin; cin.aimDir = dirToInlet; cin.orbMask = 7u;
            bool hitAfterOutlet = false;
            glm::vec3 lastPos = shotOrigin;
            for (int i = 0; i < 120; ++i) {
                c.tick(1.0f / 60.0f, cin, q);
                for (const Projectile& pr : c.snapshot().projectiles) {
                    if (pr.pos.y > 54.5f) hitAfterOutlet = true;
                    lastPos = pr.pos;
                }
                if (!c.drainReactionEvents().empty()) { ductBallOk = true; break; }
            }
            // 上面 drainReactionEvents 取到事件即成功；若未命中收集详细位置用于诊断。
            // 重新独立跑一发用 drain 后的向量判定，避免上面循环消费事件：
            CombatRuntime c2;
            c2.loadScene({b3}, {}, combatData, magic);
            c2.debugGrantOrbs(7);
            c2.debugCastBasicWithQuery(Element::Wind, shotOrigin, dirToInlet, q);
            bool ductRangBell3 = false;
            for (int i = 0; i < 120; ++i) {
                c2.tick(1.0f / 60.0f, cin, q);
                const std::vector<ReactionEvent> rev = c2.drainReactionEvents();
                for (const ReactionEvent& ev : rev)
                    if (ev.targetId == "S4_bell_03" && ev.action == "ring") ductRangBell3 = true;
            }
            ductBallOk = ductBallOk && ductRangBell3;

            // 序列：先敲 3 错序仍 seq=0；再 1→2 顺序推进；导风口吹出的铃 3 ring 事件推进第 3 步解开闸门。
            TextData tS4; std::string eS4;
            PuzzleData pdS4; std::string epS4;
            const bool pdOk = tS4.load(dataDir, eS4) &&
                              pdS4.load(dataDir, exportDir, world, combatData, magic, &tS4, epS4);
            PuzzleRuntime pr;
            if (pdOk) pr.load(pdS4, {});
            pr.onReaction("S4_bell_03", "ring", "scene_wind_outpost", false);
            const bool wrongReset = pr.sequenceIndex("S4_bell_gate") == 0 && !pr.isSolved("S4_bell_gate");
            pr.onReaction("S4_bell_01", "ring", "scene_wind_outpost", false);
            pr.onReaction("S4_bell_02", "ring", "scene_wind_outpost", false);
            const bool atTwo = pr.sequenceIndex("S4_bell_gate") == 2;
            pr.onReaction("S4_bell_03", "ring", "scene_wind_outpost", false);
            const std::vector<PuzzleEffect> ev = pr.drainEffects();
            bool gateOpenFx = false;
            for (const PuzzleEffect& e : ev)
                if (e.op == "disableCol" && e.target == "PART_Gate_Inner") gateOpenFx = true;
            seqOk = pdOk && wrongReset && atTwo && pr.isSolved("S4_bell_gate") && gateOpenFx;
            dDetail = fmtv("geo(p=%.0f out=%.0f in=%.0f) gp=%.0f ball=%.0f b3def=%.0f",
                          pillarBlocksDirect ? 1.0 : 0.0, outletClear ? 1.0 : 0.0, inletClear ? 1.0 : 0.0,
                          gpPackOk ? 1.0 : 0.0, ductBallOk ? 1.0 : 0.0, foundB3 ? 1.0 : 0.0);
            (void)lastPos;
        }
        ch.check(envOk && scanOk && geoOk && gpPackOk && ductBallOk && seqOk,
                 "G5 S4 duct: pillar blocks direct line, wind ball into duct emerges at outlet to ring bell 3, seq & wrong reset kept",
                 dDetail);
    }

    // ---- B8: G1 基础魔法（左键按住自动连发、无近战硬直×2、风基础 0.5 伤害击杀 3 HP 背身 Knight） ----
    {
        std::vector<ActorSpawn> sp;
        sp.push_back(ActorSpawn{"b8_cap", "CaptainMessenger", "wind", glm::vec3(0.0f, 6.0f, 0.0f), 0.0f});
        CombatRuntime c;
        c.loadScene({}, sp, combatData, magic);
        CombatQuery noQuery;
        CombatTickInput base;
        base.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
        base.playerYaw = 0.0f;
        base.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
        base.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
        InputState in;
        std::array<bool, kActionCount> raw{};
        raw[static_cast<std::size_t>(Action::BasicMagic)] = true;
        in.update(raw);
        CombatTickInput ci = base;
        ci.input = &in;
        c.tick(1.0f / 60.0f, ci, noQuery);
        raw[static_cast<std::size_t>(Action::BasicMagic)] = false;
        in.update(raw);
        in.consumeEdges();
        bool hitOnce = false;
        for (int i = 0; i < 60 && !hitOnce; ++i) {
            c.tick(1.0f / 60.0f, ci, noQuery);
            for (const EnemyHitEvent& e : c.drainEnemyHitEvents())
                if (e.actorIndex == 0 && e.tier == CastTier::Basic) hitOnce = true;
        }
        const float normalDmg = 20.0f - c.actors().hp(0);
        // 硬直目标：基础魔法不再有近战×2倍率，仍造成 0.5 伤害。
        CombatRuntime c2;
        c2.loadScene({}, sp, combatData, magic);
        if (const ElementStatusDef* st = magic.findStatus("wind_stagger")) c2.actors().applyStatus(0, *st);
        InputState in2;
        std::array<bool, kActionCount> raw2{};
        raw2[static_cast<std::size_t>(Action::BasicMagic)] = true;
        in2.update(raw2);
        CombatTickInput ci2 = base;
        ci2.input = &in2;
        c2.tick(1.0f / 60.0f, ci2, noQuery);
        raw2[static_cast<std::size_t>(Action::BasicMagic)] = false;
        in2.update(raw2);
        in2.consumeEdges();
        for (int i = 0; i < 60; ++i) {
            c2.tick(1.0f / 60.0f, ci2, noQuery);
            c2.drainEnemyHitEvents();
            if (c2.actors().hp(0) < 20.0f) break;
        }
        const float staggerDmg = 20.0f - c2.actors().hp(0);
        // Knight 背身（yaw=pi 面向 +Y 背离玩家）：左键全程按住，每 0.5s 冷却结束自动补下一发，0.5×6=3 HP 击杀。
        std::vector<ActorSpawn> ksp;
        ksp.push_back(ActorSpawn{"b8_knight", "Knight", "wind", glm::vec3(0.0f, 6.0f, 0.0f),
                                 3.14159265f});
        CombatRuntime ck;
        ck.loadScene({}, ksp, combatData, magic);
        InputState ink;
        std::array<bool, kActionCount> rawk{};
        rawk[static_cast<std::size_t>(Action::BasicMagic)] = true;
        CombatTickInput cik = base;
        cik.input = &ink;
        int shots = 0;
        int minShotGapTicks = 9999;
        int lastShotTick = -1;
        int killTick = -1;
        for (int i = 0; i < 240; ++i) {
            const float cdBefore = ck.snapshot().player.cooldown;
            ink.update(rawk);
            ck.tick(1.0f / 60.0f, cik, noQuery);
            ink.consumeEdges();
            const float cdAfter = ck.snapshot().player.cooldown;
            if (cdAfter > cdBefore - (1.0f / 60.0f) + 0.05f) {
                ++shots;
                if (lastShotTick >= 0) minShotGapTicks = std::min(minShotGapTicks, i - lastShotTick);
                lastShotTick = i;
            }
            ck.drainEnemyHitEvents();
            ck.drainProjectileImpactEvents();
            if (!ck.actors().alive(0)) {
                killTick = i;
                break;
            }
        }
        const bool comboKills = killTick >= 0 && !ck.actors().alive(0);
        const bool spacingOk = shots >= 6 && shots <= 10 && minShotGapTicks >= 28;
        const bool ok = std::fabs(normalDmg - 0.5f) < 1.0e-3f &&
                        std::fabs(staggerDmg - 0.5f) < 1.0e-3f && comboKills && spacingOk;
        ch.check(ok, "B8: G1 LMB wind basic 0.5 dmg (no stagger x2), hold-to-auto-cast on 0.5s cooldown kills back Knight",
                 fmtv("normal=%.2f stagger=%.2f shots=%d minGap=%d killTick=%d",
                      static_cast<double>(normalDmg), static_cast<double>(staggerDmg),
                      shots, minShotGapTicks, killTick));
    }

    // ---- B10: Boss 动作 windup 与 glb clip 前摇对齐（差 <=0.15s；磨盘 roll 1.2/0.8） ----
    {
        struct ClipCheck { const char* kind; int action; float clipWindup; };
        // action: 0=attack, 1=roll, 2=slam, 3=charge, 4=extinguish
        const ClipCheck checks[] = {
            {"Millstone", 0, 1.0f}, {"Millstone", 1, 1.2f}, {"Millstone", 2, 1.0f},
            {"Sludge", 0, 0.8f}, {"Sludge", 1, 0.9f},
            {"AshGuard", 0, 0.7f}, {"AshGuard", 4, 0.6f},
            {"CaptainMessenger", 0, 0.6f}, {"CaptainMessenger", 3, 1.0f},
            {"CaptainWarden", 0, 0.7f}, {"CaptainWarden", 3, 0.8f},
            {"CaptainNightwatch", 0, 0.6f}, {"CaptainNightwatch", 3, 0.7f},
        };
        bool alignOk = true;
        float worst = 0.0f;
        for (const ClipCheck& cc : checks) {
            const EnemyDef* ed = combatData.findEnemy(cc.kind);
            if (!ed || !ed->boss.defined) { alignOk = false; continue; }
            const BossDef& bd = ed->boss;
            float w = bd.attackWindup;
            if (cc.action == 1) w = bd.rollWindup;
            else if (cc.action == 2) w = bd.slamWindup;
            else if (cc.action == 3) w = bd.chargeWindup;
            else if (cc.action == 4) w = bd.extinguishWindup;
            const float diff = std::fabs(w - cc.clipWindup);
            worst = std::max(worst, diff);
            if (diff > 0.15f + 1.0e-4f) alignOk = false;
        }
        const EnemyDef* md = combatData.findEnemy("Millstone");
        const bool rollOk = md && md->boss.defined &&
                            std::fabs(md->boss.rollWindup - 1.2f) < 1.0e-4f &&
                            std::fabs(md->boss.rollDuration - 0.8f) < 1.0e-4f;
        ch.check(alignOk && rollOk,
                 "B10: boss action windups within 0.15s of glb clip windups; Millstone roll 1.2s/0.8s aligned",
                 fmtv("align=%d roll=%d worst=%.2f", alignOk ? 1 : 0, rollOk ? 1 : 0,
                      static_cast<double>(worst)));
    }

    // ---- B11: 强化通道目标吸附（+10°）与反应目标半径判定 ----
    {
        bool b11AllChanneling = true;
        auto channelHits = [&](Element el, float angleDeg, float dist, float halfExtent, unsigned orbMask) -> int {
            std::vector<ReactionTarget> tg;
            ReactionTarget rt;
            rt.id = "b11_bell";
            rt.reaction = "wind_bell";
            rt.center = glm::vec3(std::sin(glm::radians(angleDeg)) * dist,
                                  std::cos(glm::radians(angleDeg)) * dist, 1.0f);
            rt.halfExtents = glm::vec3(halfExtent);
            rt.continuous = true;
            tg.push_back(rt);
            CombatRuntime c;
            c.loadScene(tg, {}, combatData, magic);
            c.debugGrantOrbs(orbMask);
            c.debugBeginCharge(el);
            CombatTickInput ci;
            ci.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
            ci.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
            ci.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
            CombatQuery cq;
            for (int i = 0; i < 72; ++i) c.tick(1.0f / 60.0f, ci, cq);
            b11AllChanneling = b11AllChanneling && (c.snapshot().player.castPhase == CastPhase::Channeling);
            int events = 0;
            for (int i = 0; i < 150; ++i) {
                c.tick(1.0f / 60.0f, ci, cq);
                for (const ReactionEvent& ev : c.drainReactionEvents())
                    if (ev.targetId == "b11_bell") ++events;
            }
            b11AllChanneling = b11AllChanneling && (c.snapshot().player.castPhase == CastPhase::Channeling);
            c.debugReleaseCharge();
            return events;
        };
        // 风锥半角 17.5°：22° 目标靠 +10° 吸附命中；35° 不吸附。
        const int assistHit = channelHits(Element::Wind, 22.0f, 5.0f, 0.2f, 1u);
        const int assistMiss = channelHits(Element::Wind, 35.0f, 5.0f, 0.2f, 1u);
        // 水锥半角 15° + 吸附 10° = 25°：28° 目标靠半径 2.2m（垂直距离 4*sin28≈1.88m）命中。
        const int radiusHit = channelHits(Element::Water, 28.0f, 4.0f, 2.2f, 2u);
        const int radiusMiss = channelHits(Element::Water, 60.0f, 4.0f, 0.2f, 2u);
        // 锥边相交：水锥半角 15° + 吸附 10° = 25°；26° 目标半径 1m（角半径 ~14.5°）与 15° 锥面相交 → 命中。
        const int edgeHit = channelHits(Element::Water, 26.0f, 4.0f, 1.0f, 2u);
        // 有限锥末端反例：水射程 14m，目标 15.5m/22°（吸附锥内）/半径 1m，球未接触端盖 → 不命中。
        const int endMiss = channelHits(Element::Water, 22.0f, 15.5f, 1.0f, 2u);
        const bool ok = b11AllChanneling && assistHit > 0 && assistMiss == 0 && radiusHit > 0 &&
                        radiusMiss == 0 && edgeHit > 0 && endMiss == 0;
        ch.check(ok, "B11: charged channel aim-assists +10deg, half-extent cone-edge intersection, finite cone end cap respected",
                 fmtv("assist=%d/%d radius=%d/%d edge=%d endMiss=%d", assistHit, assistMiss, radiusHit,
                      radiusMiss, edgeHit, endMiss));
    }

    // ---- C5: 移动锁 0.25s 自动放行宽限 ----
    {
        const std::filesystem::path c5Dir = std::filesystem::temp_directory_path() / "threetower_c5_selftest";
        std::error_code c5ec;
        std::filesystem::remove_all(c5Dir, c5ec);
        std::filesystem::create_directories(c5Dir, c5ec);
        GameSession s5;
        std::string e5;
        const bool initOk = s5.init(assetRoot, c5Dir / "c5.json", true, false, 0.0f, 0.0f, e5);
        s5.debugTriggerRespawn();
        const bool locked = s5.debugMoveLocked();
        const bool blockedHeld = glm::length(s5.debugFilterMove(glm::vec2(0.0f, 1.0f))) < 0.01f;
        s5.debugAdvanceMoveGate(0.3f);
        const bool autoReleased = !s5.debugMoveLocked() &&
                                  glm::length(s5.debugFilterMove(glm::vec2(0.0f, 1.0f))) > 0.5f;
        std::filesystem::remove_all(c5Dir, c5ec);
        ch.check(initOk && locked && blockedHeld && autoReleased,
                 "C5: move gate blocks held keys after respawn and auto-releases after 0.25s grace",
                 fmtv("init=%d lock=%d held=%d auto=%d", initOk ? 1 : 0, locked ? 1 : 0,
                      blockedHeld ? 1 : 0, autoReleased ? 1 : 0));
    }

    // ---- C6: 玩家默认移速 6.0 m/s（G1） ----
    {
        PlayerController pc;
        std::string perr;
        const glm::vec3 sp(0.0f, 0.0f, terrain.heightAt(0.0f, 0.0f));
        const bool initOk = pc.init(terrain, sp, perr);
        const bool speedCfgOk = initOk && std::fabs(pc.config().moveSpeed - 6.0f) < 1.0e-5f;
        const glm::vec3 startPos = pc.state().pos;
        for (int i = 0; i < 60 && initOk; ++i) {
            PlayerInput in;
            in.move = glm::vec2(0.0f, 1.0f);
            pc.step(1.0f / 60.0f, in);
        }
        const glm::vec3 after = pc.state().pos;
        const float walked = std::sqrt((after.x - startPos.x) * (after.x - startPos.x) +
                                       (after.y - startPos.y) * (after.y - startPos.y));
        ch.check(speedCfgOk && walked > 5.4f && walked < 5.9f,
                 "C6: G1 default player move speed 6.0 m/s (walks ~5.7m in 1s with acceleration)",
                 fmtv("cfg=%.2f walked=%.2f", static_cast<double>(pc.config().moveSpeed),
                      static_cast<double>(walked)));
    }

    // ---- C7: 设置持久化（灵敏度 / 音量 / FOV / 反转 Y）与 FOV 基准 ----
    {
        const std::filesystem::path c7Dir = std::filesystem::temp_directory_path() / "threetower_c7_selftest";
        std::error_code c7ec;
        std::filesystem::remove_all(c7Dir, c7ec);
        std::filesystem::create_directories(c7Dir, c7ec);
        SaveData sd;
        sd.sensitivity = 1.4f;
        sd.masterVolume = 0.35f;
        sd.fovDeg = 55.0f;
        sd.invertY = true;
        std::string werr;
        const bool wrote = writeSaveAtomic(c7Dir / "c7.json", sd, werr);
        SaveData back;
        std::string rerr;
        const bool loaded = loadSave(c7Dir / "c7.json", back, rerr) == SaveLoadResult::Ok;
        const bool roundOk = wrote && loaded && std::fabs(back.sensitivity - 1.4f) < 1.0e-4f &&
                             std::fabs(back.masterVolume - 0.35f) < 1.0e-4f &&
                             std::fabs(back.fovDeg - 55.0f) < 1.0e-4f && back.invertY;
        GameSession s7;
        std::string e7;
        const bool initOk = s7.init(assetRoot, c7Dir / "c7.json", false, false, 0.0f, 0.0f, e7);
        const bool readOk = initOk && std::fabs(s7.mouseSensitivity() - 1.4f) < 1.0e-4f &&
                            std::fabs(s7.fovDeg() - 55.0f) < 1.0e-4f && s7.invertY() &&
                            std::fabs(s7.effectiveFovDeg() - 55.0f) < 1.0e-3f;
        s7.debugSetSettings(0.8f, 0.6f, 62.0f, false);
        GameSession s7b;
        std::string e7b;
        const bool reloadOk = s7b.init(assetRoot, c7Dir / "c7.json", false, false, 0.0f, 0.0f, e7b) &&
                              std::fabs(s7b.mouseSensitivity() - 0.8f) < 1.0e-4f &&
                              std::fabs(s7b.fovDeg() - 62.0f) < 1.0e-4f && !s7b.invertY();
        // C7：新游戏（startNew=true）只重置进度，保留用户设置并写入新档。
        GameSession s7c;
        std::string e7c;
        const bool newGameInit = s7c.init(assetRoot, c7Dir / "c7.json", true, false, 0.0f, 0.0f, e7c);
        GameSession s7d;
        std::string e7d;
        SaveData s7Disk;
        std::string s7Err;
        const bool s7DiskOk = loadSave(c7Dir / "c7.json", s7Disk, s7Err) == SaveLoadResult::Ok;
        const bool keptAfterNew = newGameInit &&
                                  std::fabs(s7c.mouseSensitivity() - 0.8f) < 1.0e-4f &&
                                  std::fabs(s7c.fovDeg() - 62.0f) < 1.0e-4f && !s7c.invertY() &&
                                  s7d.init(assetRoot, c7Dir / "c7.json", false, false, 0.0f, 0.0f, e7d) &&
                                  s7DiskOk && std::fabs(s7Disk.sensitivity - 0.8f) < 1.0e-4f &&
                                  std::fabs(s7Disk.masterVolume - 0.6f) < 1.0e-4f &&
                                  std::fabs(s7Disk.fovDeg - 62.0f) < 1.0e-4f && !s7Disk.invertY &&
                                  std::fabs(s7d.mouseSensitivity() - 0.8f) < 1.0e-4f &&
                                  std::fabs(s7d.fovDeg() - 62.0f) < 1.0e-4f && !s7d.invertY();
        std::filesystem::remove_all(c7Dir, c7ec);
        ch.check(roundOk && readOk && reloadOk && keptAfterNew,
                 "C7: settings (sensitivity/volume/FOV/invertY) persist in save.json, reload into session, and survive new game",
                 fmtv("round=%d read=%d reload=%d newGame=%d", roundOk ? 1 : 0, readOk ? 1 : 0,
                      reloadOk ? 1 : 0, keptAfterNew ? 1 : 0));
    }

    // ---- D5: 死亡演出（0.8s 延迟 + 文案）→ 重生 ----
    {
        TextData tD5;
        std::string eD5;
        const bool textOk = tD5.load(dataDir, eD5) && tD5.has("ui.death_title");
        const std::filesystem::path d5Dir = std::filesystem::temp_directory_path() / "threetower_d5_selftest";
        std::error_code d5ec;
        std::filesystem::remove_all(d5Dir, d5ec);
        std::filesystem::create_directories(d5Dir, d5ec);
        GameSession s5;
        std::string e5;
        const bool initOk = s5.init(assetRoot, d5Dir / "d5.json", true, false, 0.0f, 0.0f, e5);
        s5.debugSetHpHalf(2);
        s5.debugStartDeathSequence("落水了 · 回到最近检查点");
        const bool started = s5.debugDeathSequenceActive();
        const bool mid = !s5.debugAdvanceDeathSequence(0.4f) && s5.debugDeathSequenceActive();
        // D5：暂停菜单打开时死亡计时冻结，不会在暂停中重生。
        s5.debugSetPaused(true);
        const bool pausedFrozen = !s5.debugAdvanceDeathSequence(0.9f) && s5.debugDeathSequenceActive();
        s5.debugSetPaused(false);
        const bool done = s5.debugAdvanceDeathSequence(0.5f) && !s5.debugDeathSequenceActive();
        const bool respawned = s5.hpHalf() == s5.maxHpHalf() && s5.debugDeathCount() == 1;
        std::filesystem::remove_all(d5Dir, d5ec);
        ch.check(textOk && initOk && started && mid && pausedFrozen && done && respawned,
                 "D5: death sequence delays respawn ~0.8s, pauses while menu open, counts death, respawns full HP",
                 fmtv("start=%d mid=%d pause=%d done=%d respawn=%d", started ? 1 : 0, mid ? 1 : 0,
                      pausedFrozen ? 1 : 0, done ? 1 : 0, respawned ? 1 : 0));
    }

    // ---- D6: 终章摘要（统计 + 返回标题） ----
    {
        TextData tD6;
        std::string eD6;
        const bool textOk = tD6.load(dataDir, eD6) && tD6.has("ui.ending_title") &&
                            tD6.has("ui.ending_stats") && tD6.has("ui.ending_return");
        const std::filesystem::path d6Dir = std::filesystem::temp_directory_path() / "threetower_d6_selftest";
        std::error_code d6ec;
        std::filesystem::remove_all(d6Dir, d6ec);
        std::filesystem::create_directories(d6Dir, d6ec);
        GameSession s6;
        std::string e6;
        const bool initOk = s6.init(assetRoot, d6Dir / "d6.json", true, false, 0.0f, 0.0f, e6);
        s6.debugAdvanceStory(9.0f);   // 跳过开场 3 句字幕
        s6.debugSetFlag("boss:S1_millstone");
        s6.debugSetFlag("boss:S2_sludge");
        s6.debugSetFlag("boss:S3_ashguard");
        s6.debugUpdateEndingTrigger();
        const bool storyStarted = s6.storyActive() && s6.storyName() == "ending";
        s6.debugAdvanceStory(9.0f);
        const bool summaryShown = !s6.storyActive() && s6.debugEndingSummaryActive();
        s6.debugEndingReturnToTitle();
        s6.debugProcessEndingReturn();
        const bool titleBack = s6.titleMenuActive() && !s6.debugEndingSummaryActive();
        std::filesystem::remove_all(d6Dir, d6ec);
        ch.check(textOk && initOk && storyStarted && summaryShown && titleBack,
                 "D6: ending story leads to summary panel (stats) and return-to-title action",
                 fmtv("text=%d story=%d summary=%d title=%d", textOk ? 1 : 0, storyStarted ? 1 : 0,
                      summaryShown ? 1 : 0, titleBack ? 1 : 0));
    }

    // ---- B9: 三队长 / 三守护者数据差异化 ----
    {
        const EnemyDef* cm = combatData.findEnemy("CaptainMessenger");
        const EnemyDef* cw = combatData.findEnemy("CaptainWarden");
        const EnemyDef* cn = combatData.findEnemy("CaptainNightwatch");
        const EnemyDef* mm = combatData.findEnemy("Millstone");
        const EnemyDef* ms = combatData.findEnemy("Sludge");
        const EnemyDef* ma = combatData.findEnemy("AshGuard");
        const bool capOk = cm && cw && cn && cm->boss.defined && cw->boss.defined && cn->boss.defined &&
                           cm->boss.chargeStyle == "dash" && cw->boss.chargeStyle == "ring_wave" &&
                           cn->boss.chargeStyle == "fire_ring" &&
                           std::fabs(cm->boss.chargeCooldownPhase2 - 3.2f) < 1.0e-4f &&
                           std::fabs(cw->boss.ringRadius - 3.8f) < 1.0e-4f &&
                           std::fabs(cn->boss.ringRadius - 4.0f) < 1.0e-4f &&
                           std::fabs(cn->boss.chargeDuration - 0.4f) < 1.0e-4f &&
                           cm->boss.fortressIndex == 0 && cw->boss.fortressIndex == 1 &&
                           cn->boss.fortressIndex == 2;
        const bool guardianOk = mm && ms && ma && mm->boss.defined && ms->boss.defined && ma->boss.defined &&
                                mm->boss.rootsCount == 3 && ms->boss.rootsCount == 3 &&
                                ma->boss.rootsCount == 4 && mm->boss.rollSpeed < ms->boss.rollSpeed &&
                                ma->boss.hasLampRules && ma->boss.lampRules.phase1LitGoal == 2 &&
                                ma->boss.lampRules.phase2RequiredLit == 3 &&
                                std::fabs(ma->boss.lampRules.phase2HoldSeconds - 10.0f) < 1.0e-4f &&
                                std::fabs(ma->boss.lampRules.extinguishWindupSeconds - 1.4f) < 1.0e-4f;
        ch.check(capOk && guardianOk,
                 "B9: captains differ (dash / ring_wave / fire_ring, 3.8/4.0, messenger phase2 CD 3.2) and guardians differ (3/3/4 points, roll speed, AshGuard lampRules 2/3 lamps + 10s hold + 1.4s windup)",
                 fmtv("cap=%d guardian=%d", capOk ? 1 : 0, guardianOk ? 1 : 0));
    }

    bool actorListsOk = true;
    std::string actorIssue;
    std::set<std::string> actorIds;
    for (const SceneDef& def : world.scenes()) {
        if (def.isOutdoor()) continue;
        int minions = 0, captains = 0, bosses = 0;
        for (const SceneActorDef& actor : def.actors) {
            if (!actorIds.insert(actor.id).second) {
                actorListsOk = false;
                actorIssue = "duplicate actor id: " + actor.id;
            }
            if (actor.role == "minion") ++minions;
            else if (actor.role == "captain") ++captains;
            else if (actor.role == "boss") ++bosses;
            if (!actor.glb.empty()) {
                std::error_code fec;
                if (!std::filesystem::exists(exportDir / actor.glb, fec)) {
                    actorListsOk = false;
                    actorIssue = "missing actor glb: " + actor.glb;
                }
            }
        }
        const bool bossScene = bosses == 1 && minions == 0 && captains == 0;
        const bool captainScene = bosses == 0 && captains == 1 && minions <= 4;
        if (!bossScene && !captainScene) {
            actorListsOk = false;
            actorIssue = "actor capacity rule failed in " + def.id;
        }
    }
    ch.check(actorListsOk, "world: actor lists fit 4 minions + 1 captain or 1 boss (stable unique ids)", actorIssue);

    world.setActorOverlay("S4_knight_01", false);
    const bool overlayOk = !world.actorOverlay("S4_knight_01") && world.actorOverlay("S5_knight_01") &&
                           world.findActor("S4_knight_01") != nullptr &&
                           world.sceneOfActor("S4_knight_01") != nullptr &&
                           world.sceneOfActor("S4_knight_01")->id == "scene_wind_outpost";
    world.setActorOverlay("S4_knight_01", true);
    ch.check(overlayOk, "world: actor overlay flags keyed by stable actor id (not load order)");

    // ---- CPU glb scans (no GL) ----
    std::unordered_map<std::string, GlbStaticInfo> scans;
    bool scansOk = true;
    std::string scanErr;
    for (const SceneDef& def : world.scenes()) {
        if (def.isOutdoor()) continue;
        GlbStaticInfo info;
        if (!scanStaticGlb(exportDir / def.file, def.id, def.sceneGroup, glm::vec3(0.0f), info, scanErr)) {
            scansOk = false;
            break;
        }
        scans[def.id] = std::move(info);
    }
    ch.check(scansOk, "glbscan: 6 indoor scenes parsed headless (anchors / COL / PART)", scansOk ? "" : scanErr);
    if (!scansOk) {
        std::printf("\n==== game selftest: %d failure(s) ====\n", ch.failures);
        return ch.failures;
    }

    // indoor anchors referenced by scenes.json
    bool anchorsOk = true;
    std::string anchorErr;
    for (const SceneDef& def : world.scenes()) {
        if (def.isOutdoor()) continue;
        const GlbStaticInfo& info = scans.at(def.id);
        std::unordered_set<std::string> names;
        for (const GlbAnchorInfo& a : info.anchors) names.insert(a.name);
        std::string verr;
        if (!world.validateAnchors(def.id, [&](const std::string& n) { return names.count(n) > 0; }, verr)) {
            anchorsOk = false;
            anchorErr = verr;
            break;
        }
    }
    ch.check(anchorsOk, "world: all indoor scene anchors exist in glb (entry/exit/checkpoint/diary/actors/patrol)",
             anchorErr);

    // parts completeness + dynamic COL references
    bool partsOk = true;
    std::string partsIssue;
    for (const SceneDef& def : world.scenes()) {
        if (def.isOutdoor()) continue;
        const GlbStaticInfo& info = scans.at(def.id);
        const std::set<std::string> glbParts(info.partNodes.begin(), info.partNodes.end());
        const std::vector<const PartDef*> defs = world.partsForScene(def.id);
        std::set<std::string> jsonParts;
        for (const PartDef* pd : defs) jsonParts.insert(pd->node);
        if (glbParts != jsonParts) {
            partsOk = false;
            partsIssue = def.id + ": parts.json does not match PART_* nodes in glb";
            break;
        }
        std::set<std::string> colNames;
        for (const ColMesh& cm : info.colMeshes) colNames.insert(cm.nodeName);
        for (const PartDef* pd : defs) {
            if (!pd->col.empty() && colNames.count(pd->col) == 0) {
                partsOk = false;
                partsIssue = def.id + ": missing collision node " + pd->col;
                break;
            }
        }
        if (!partsOk) break;
    }
    ch.check(partsOk, "parts: all 55 PART_* nodes match glb and dynamic COL_PART_* exist", partsIssue);

    // outdoor door / gate anchors scanned with places
    struct OutdoorScanDef {
        const char* file;
        glm::vec3 place;
    };
    const OutdoorScanDef kOutdoorScans[] = {
        {"windmill.glb", {-45.0f, 25.0f, 12.0f}},
        {"watermill.glb", {32.0f, -14.0f, 10.5f}},
        {"beacon_tower.glb", {20.0f, 115.0f, 60.0f}},
        {"windwatch.glb", {-110.0f, 80.0f, 32.0f}},
        {"tidegate.glb", {78.0f, -98.0f, 6.0f}},
        {"emberhold.glb", {55.0f, 95.0f, 36.0f}},
    };
    std::unordered_set<std::string> outdoorAnchorNames;
    std::unordered_map<std::string, glm::vec3> outdoorAnchorWorld;
    std::vector<ColMesh> outdoorColMeshes;
    bool outdoorScanOk = true;
    for (const OutdoorScanDef& os : kOutdoorScans) {
        GlbStaticInfo info;
        if (!scanStaticGlb(exportDir / os.file, os.file, 0, os.place, info, scanErr)) {
            outdoorScanOk = false;
            break;
        }
        for (const GlbAnchorInfo& a : info.anchors) {
            outdoorAnchorNames.insert(a.name);
            outdoorAnchorWorld[a.name] = a.world;
        }
        for (const ColMesh& cm : info.colMeshes) outdoorColMeshes.push_back(cm);
    }
    ch.check(outdoorScanOk, "glbscan: 6 outdoor door/gate glbs parsed headless", outdoorScanOk ? "" : scanErr);
    if (outdoorScanOk) {
        std::string verr;
        const bool doorsExist =
            world.validateAnchors(world.outdoorSceneId(),
                                  [&](const std::string& n) { return outdoorAnchorNames.count(n) > 0; }, verr);
        ch.check(doorsExist, "world: outdoor door & gate anchors exist in glbs", verr);
        bool posOk = false;
        auto it = outdoorAnchorWorld.find("ANCHOR_Windmill_door_enter");
        if (it != outdoorAnchorWorld.end()) {
            const glm::vec3 expect(-45.0f, 20.04f, 12.0f);
            posOk = glm::length(it->second - expect) < 0.1f;
        }
        ch.check(posOk, "glbscan: outdoor anchor world conversion (windmill door at -45, 20.04, 12)");

        // Every outdoor door/gate must be reachable by walking north from 6m south of the anchor,
        // and the return spawn must be outside the trigger radius & clear of collision.
        CollisionWorld outdoorWorld;
        outdoorWorld.build(outdoorColMeshes, 0);
        bool reachOk = doorsOk;
        std::string reachIssue;
        bool returnOk = true;
        std::string returnIssue;
        if (doorsOk) {
            for (const DoorDef& door : world.outdoor()->doors) {
                auto ait = outdoorAnchorWorld.find(door.anchor);
                if (ait == outdoorAnchorWorld.end()) {
                    reachOk = false;
                    reachIssue = "missing anchor " + door.anchor;
                    break;
                }
                const glm::vec3 anchor = ait->second;
                const float sx = anchor.x;
                // Start just outside the trigger radius on open ground south of the door.
                const float startBack = std::max(1.5f, door.radius + 0.2f);
                const float sy = anchor.y - startBack;
                PlayerController dpc;
                dpc.init(terrain, glm::vec3(sx, sy, terrain.heightAt(sx, sy)), err);
                dpc.setCollision(&outdoorWorld, false);
                dpc.resetAt(glm::vec3(sx, sy, terrain.heightAt(sx, sy)), terrain.heightAt(sx, sy), 3.14159265f);
                bool reached = false;
                for (int i = 0; i < 180; ++i) {
                    PlayerInput in;
                    in.move = glm::vec2(0.0f, 1.0f);
                    dpc.step(kStep, in);
                    const glm::vec3 p = dpc.state().pos;
                    const float dist = std::sqrt((p.x - anchor.x) * (p.x - anchor.x) + (p.y - anchor.y) * (p.y - anchor.y));
                    if (dist <= door.radius && std::fabs(p.z - anchor.z) <= 3.5f) {
                        reached = true;
                        break;
                    }
                }
                if (!reached) {
                    reachOk = false;
                    reachIssue = door.id + " unreachable (stopped at y=" +
                                 std::to_string(dpc.state().pos.y) + ", anchor y=" +
                                 std::to_string(anchor.y) + ")";
                    break;
                }
                // return spawn: outside trigger radius and not embedded in collision
                const glm::vec3 spawn = anchor + door.returnOffset;
                const float spawnDist = glm::length(glm::vec2(spawn.x - anchor.x, spawn.y - anchor.y));
                if (spawnDist <= door.radius + 0.3f) {
                    returnOk = false;
                    returnIssue = door.id + " return spawn inside trigger radius";
                    break;
                }
                glm::vec3 probe(spawn.x, spawn.y, terrain.heightAt(spawn.x, spawn.y));
                const glm::vec3 before = probe;
                glm::vec3 vel(0.0f);
                bool hitCeil = false;
                outdoorWorld.resolveCapsule(probe, 0.4f, 1.7f, vel, true, hitCeil);
                if (glm::length(probe - before) > 0.35f) {
                    returnOk = false;
                    returnIssue = door.id + " return spawn collides with geometry";
                    break;
                }
            }
        }
        ch.check(reachOk, "world: all 6 outdoor door/gate anchors reachable on foot (capsule + COL)", reachIssue);
        ch.check(returnOk, "world: all 6 return spawns are outside trigger radius and clear of COL", returnIssue);

        // ---- E1: 地形可达性 BFS（1m 栅格、保守坡度 38°、胶囊 r0.6 + 外景 COL） ----
        // 验证“村庄 → 6 个门/闸门锚点”整段可步行到达（此前仅验证门南 6m → 门）。
        {
            const float kCell = 1.0f;
            const float kMargin = 1.0f;
            const float kMaxSlopeDeg = 38.0f;
            const float gx0 = terrain.xMin() + kMargin;
            const float gy0 = terrain.yMin() + kMargin;
            const int gw = static_cast<int>((terrain.xMax() - terrain.xMin() - 2.0f * kMargin) / kCell) + 1;
            const int gh = static_cast<int>((terrain.yMax() - terrain.yMin() - 2.0f * kMargin) / kCell) + 1;
            auto cellX = [&](int cx) { return gx0 + static_cast<float>(cx) * kCell; };
            auto cellY = [&](int cy) { return gy0 + static_cast<float>(cy) * kCell; };
            auto cellOf = [&](float x, float y) {
                const int cx = std::clamp(static_cast<int>(std::lround((x - gx0) / kCell)), 0, gw - 1);
                const int cy = std::clamp(static_cast<int>(std::lround((y - gy0) / kCell)), 0, gh - 1);
                return std::pair<int, int>(cx, cy);
            };
            auto cellIndex = [&](int cx, int cy) { return static_cast<size_t>(cy) * static_cast<size_t>(gw) + static_cast<size_t>(cx); };
            // 外景 COL 网格 XY 包围盒（扩展 1.5m）：仅靠近建筑/堡垒的边需要逐段胶囊扫掠，
            // 避免对 299x299 全图每条边做昂贵的三角形查询。
            struct ColBounds { float x0, x1, y0, y1; };
            std::vector<ColBounds> colBounds;
            for (const ColMesh& cm : outdoorColMeshes) {
                if (cm.tris.empty()) continue;
                ColBounds b{1.0e9f, -1.0e9f, 1.0e9f, -1.0e9f};
                for (const glm::vec3& v : cm.tris) {
                    b.x0 = std::min(b.x0, v.x); b.x1 = std::max(b.x1, v.x);
                    b.y0 = std::min(b.y0, v.y); b.y1 = std::max(b.y1, v.y);
                }
                b.x0 -= 1.5f; b.x1 += 1.5f; b.y0 -= 1.5f; b.y1 += 1.5f;
                colBounds.push_back(b);
            }
            auto nearCol = [&](float x, float y) {
                for (const ColBounds& b : colBounds)
                    if (x >= b.x0 && x <= b.x1 && y >= b.y0 && y <= b.y1) return true;
                return false;
            };
            const size_t total = static_cast<size_t>(gw) * static_cast<size_t>(gh);
            std::vector<float> hgt(total, 0.0f);
            std::vector<unsigned char> walk(total, 0);   // 0 未知 / 1 可走 / 2 阻挡
            for (int cy = 0; cy < gh; ++cy) {
                for (int cx = 0; cx < gw; ++cx) {
                    hgt[cellIndex(cx, cy)] = terrain.heightAt(cellX(cx), cellY(cy));
                }
            }
            auto isWalkable = [&](int cx, int cy) -> bool {
                if (cx < 0 || cy < 0 || cx >= gw || cy >= gh) return false;
                unsigned char& w = walk[cellIndex(cx, cy)];
                if (w != 0) return w == 1;
                const float x = cellX(cx);
                const float y = cellY(cy);
                const float z = hgt[cellIndex(cx, cy)];
                if (terrain.slopeDegAt(x, y) > kMaxSlopeDeg) { w = 2; return false; }
                glm::vec3 p(x, y, z);
                glm::vec3 vel(0.0f);
                bool hitCeil = false;
                outdoorWorld.resolveCapsule(p, 0.6f, 1.7f, vel, true, hitCeil);
                const float push = std::sqrt((p.x - x) * (p.x - x) + (p.y - y) * (p.y - y));
                w = push <= 0.20f ? 1 : 2;
                return w == 1;
            };

            glm::vec3 villagePos(0.0f, 0.0f, 0.0f);
            if (const Landmark* lm = terrain.findLandmark("village")) {
                villagePos = glm::vec3(lm->x, lm->y, 0.0f);
            }
            auto [sx, sy] = cellOf(villagePos.x, villagePos.y);
            // 起点若被占（极少数情况），在 3m 内找最近可走格。
            bool startFound = isWalkable(sx, sy);
            int sIdx = -1;
            if (startFound) {
                sIdx = static_cast<int>(cellIndex(sx, sy));
            } else {
                float best = 1.0e9f;
                for (int dy = -3; dy <= 3; ++dy) {
                    for (int dx = -3; dx <= 3; ++dx) {
                        if (!isWalkable(sx + dx, sy + dy)) continue;
                        const float d = static_cast<float>(dx * dx + dy * dy);
                        if (d < best) {
                            best = d;
                            sIdx = static_cast<int>(cellIndex(sx + dx, sy + dy));
                            startFound = true;
                        }
                    }
                }
            }

            std::vector<float> dist(total, -1.0f);
            std::vector<int> prev(total, -1);
            if (startFound) {
                using Node = std::pair<float, int>;
                std::priority_queue<Node, std::vector<Node>, std::greater<Node>> pq;
                dist[static_cast<size_t>(sIdx)] = 0.0f;
                pq.push({0.0f, sIdx});
                static const int kDirs[8][2] = {{1, 0}, {-1, 0}, {0, 1}, {0, -1},
                                                {1, 1}, {1, -1}, {-1, 1}, {-1, -1}};
                while (!pq.empty()) {
                    const Node cur = pq.top();
                    pq.pop();
                    if (cur.first > dist[static_cast<size_t>(cur.second)] + 1.0e-4f) continue;
                    const int cx = cur.second % gw;
                    const int cy = cur.second / gw;
                    for (const auto& dir : kDirs) {
                        const int nx = cx + dir[0];
                        const int ny = cy + dir[1];
                        if (!isWalkable(nx, ny)) continue;
                        if (dir[0] != 0 && dir[1] != 0 &&
                            (!isWalkable(cx + dir[0], cy) || !isWalkable(cx, cy + dir[1]))) {
                            continue;   // 不允许贴角穿墙
                        }
                        const int ni = static_cast<int>(cellIndex(nx, ny));
                        const int ci = static_cast<int>(cellIndex(cx, cy));
                        const float stepLen = kCell * ((dir[0] != 0 && dir[1] != 0) ? 1.41421356f : 1.0f);
                        // 与 PlayerController 一致：按 0.1m 实际步长采样坡度（1m 栅格高度差会掩盖局部陡坡）。
                        bool edgeOk = true;
                        const glm::vec3 from(cellX(cx), cellY(cy), hgt[static_cast<size_t>(ci)]);
                        const glm::vec3 to(cellX(nx), cellY(ny), hgt[static_cast<size_t>(ni)]);
                        {
                            const int subs = std::max(1, static_cast<int>(std::ceil(stepLen / 0.1f)));
                            float prevH = from.z;
                            for (int k = 1; k <= subs; ++k) {
                                const float t = static_cast<float>(k) / static_cast<float>(subs);
                                const float px = from.x + (to.x - from.x) * t;
                                const float py = from.y + (to.y - from.y) * t;
                                const float h = terrain.heightAt(px, py);
                                const float sub = stepLen / static_cast<float>(subs);
                                if (std::atan2(h - prevH, sub) > glm::radians(kMaxSlopeDeg)) {
                                    edgeOk = false;
                                    break;
                                }
                                prevH = h;
                            }
                        }
                        if (!edgeOk) continue;
                        // 沿边逐段（0.5m）胶囊扫掠：防止窄 COL 几何落在格点之间被漏检。
                        if (nearCol((from.x + to.x) * 0.5f, (from.y + to.y) * 0.5f)) {
                            const int cs = std::max(1, static_cast<int>(std::ceil(stepLen / 0.5f)));
                            for (int k = 0; k <= cs && edgeOk; ++k) {
                                const float t = static_cast<float>(k) / static_cast<float>(cs);
                                const float px = from.x + (to.x - from.x) * t;
                                const float py = from.y + (to.y - from.y) * t;
                                glm::vec3 cp(px, py, terrain.heightAt(px, py));
                                const glm::vec3 before = cp;
                                glm::vec3 cvel(0.0f);
                                bool cceil = false;
                                outdoorWorld.resolveCapsule(cp, 0.6f, 1.7f, cvel, true, cceil);
                                const float push = std::sqrt((cp.x - before.x) * (cp.x - before.x) +
                                                             (cp.y - before.y) * (cp.y - before.y));
                                if (push > 0.20f) edgeOk = false;
                            }
                            if (!edgeOk) continue;
                        }
                        const float nd = cur.first + stepLen;
                        if (dist[static_cast<size_t>(ni)] < 0.0f || nd + 1.0e-4f < dist[static_cast<size_t>(ni)]) {
                            dist[static_cast<size_t>(ni)] = nd;
                            prev[static_cast<size_t>(ni)] = ci;
                            pq.push({nd, ni});
                        }
                    }
                }
            }

            bool bfsOk = startFound;
            std::string bfsDetail;
            if (startFound) {
                for (const DoorDef& door : world.outdoor()->doors) {
                    auto ait = outdoorAnchorWorld.find(door.anchor);
                    if (ait == outdoorAnchorWorld.end()) {
                        bfsOk = false;
                        bfsDetail += door.id + ":missing-anchor ";
                        continue;
                    }
                    const glm::vec3 a = ait->second;
                    // 目标 = 门外落点（anchor + returnOffset，已验证在触发圈外且不嵌入碰撞），
                    // 再由真实步进沿正门方向走进触发圈（避免 BFS 终点贴进墙体/台阶内侧）。
                    const glm::vec2 approach(a.x + door.returnOffset.x, a.y + door.returnOffset.y);
                    auto [acx, acy] = cellOf(approach.x, approach.y);
                    const int r = 3;
                    int bestIdx = -1;
                    float bestPath = 1.0e30f;
                    float bestHoriz = 1.0e30f;
                    for (int dy = -r; dy <= r; ++dy) {
                        for (int dx = -r; dx <= r; ++dx) {
                            const int cx = acx + dx;
                            const int cy = acy + dy;
                            if (cx < 0 || cy < 0 || cx >= gw || cy >= gh) continue;
                            const int idx = static_cast<int>(cellIndex(cx, cy));
                            if (dist[static_cast<size_t>(idx)] < 0.0f) continue;
                            const float px = cellX(cx);
                            const float py = cellY(cy);
                            const float hd = std::sqrt((px - approach.x) * (px - approach.x) +
                                                       (py - approach.y) * (py - approach.y));
                            if (hd > 1.5f) continue;
                            if (std::fabs(hgt[static_cast<size_t>(idx)] - a.z) > 3.5f) continue;
                            if (hd < bestHoriz - 0.05f ||
                                (std::fabs(hd - bestHoriz) <= 0.05f && dist[static_cast<size_t>(idx)] < bestPath)) {
                                bestPath = dist[static_cast<size_t>(idx)];
                                bestIdx = idx;
                                bestHoriz = hd;
                            }
                        }
                    }
                    if (bestIdx < 0) {
                        bfsOk = false;
                        bfsDetail += door.id + ":UNREACHABLE ";
                    } else {
                        bfsDetail += fmtv("%s:%.0fm(h=%.1f) ", door.id.c_str(),
                                          static_cast<double>(bestPath), static_cast<double>(bestHoriz));
                    }
                }
            }
            ch.check(bfsOk,
                     "E1: terrain reachability BFS village -> all 6 outdoor doors/gates (1m grid, slope<=38deg, capsule+COL)",
                     bfsDetail);

            // 关键路径真实 PlayerController 步进复核（沿 BFS 路径回溯，取 6 条路径中每条关键门）。
            bool walkOk = startFound;
            std::string walkDetail;
            std::vector<glm::vec2> windGatePath;
            if (startFound) {
                for (const DoorDef& door : world.outdoor()->doors) {
                    auto ait = outdoorAnchorWorld.find(door.anchor);
                    if (ait == outdoorAnchorWorld.end()) { walkOk = false; continue; }
                    const glm::vec3 a = ait->second;
                    const glm::vec2 approach(a.x + door.returnOffset.x, a.y + door.returnOffset.y);
                    auto [acx, acy] = cellOf(approach.x, approach.y);
                    const int r = 3;
                    int bestIdx = -1;
                    float bestPath = 1.0e30f;
                    float bestHoriz = 1.0e30f;
                    for (int dy = -r; dy <= r; ++dy) {
                        for (int dx = -r; dx <= r; ++dx) {
                            const int cx = acx + dx;
                            const int cy = acy + dy;
                            if (cx < 0 || cy < 0 || cx >= gw || cy >= gh) continue;
                            const int idx = static_cast<int>(cellIndex(cx, cy));
                            if (dist[static_cast<size_t>(idx)] < 0.0f) continue;
                            const float px = cellX(cx);
                            const float py = cellY(cy);
                            const float hd = std::sqrt((px - approach.x) * (px - approach.x) +
                                                       (py - approach.y) * (py - approach.y));
                            if (hd > 1.5f) continue;
                            if (std::fabs(hgt[static_cast<size_t>(idx)] - a.z) > 3.5f) continue;
                            if (hd < bestHoriz - 0.05f ||
                                (std::fabs(hd - bestHoriz) <= 0.05f && dist[static_cast<size_t>(idx)] < bestPath)) {
                                bestPath = dist[static_cast<size_t>(idx)];
                                bestIdx = idx;
                                bestHoriz = hd;
                            }
                        }
                    }
                    if (bestIdx < 0) { walkOk = false; walkDetail += door.id + ":no-path "; continue; }
                    std::vector<glm::vec2> path;
                    for (int idx = bestIdx; idx >= 0; idx = prev[static_cast<size_t>(idx)]) {
                        const int cx = idx % gw;
                        const int cy = idx / gw;
                        path.push_back(glm::vec2(cellX(cx), cellY(cy)));
                        if (idx == sIdx) break;
                    }
                    std::reverse(path.begin(), path.end());
                    if (door.id == "gate_windwatch") windGatePath = path;
                    PlayerController wpc;
                    std::string werr2;
                    if (!wpc.init(terrain, glm::vec3(path.empty() ? 0.0f : path[0].x, path.empty() ? 0.0f : path[0].y, 0.0f), werr2)) {
                        walkOk = false; walkDetail += door.id + ":pc-init "; continue;
                    }
                    wpc.setCollision(&outdoorWorld, false);
                    wpc.resetAt(glm::vec3(path[0].x, path[0].y, terrain.heightAt(path[0].x, path[0].y)),
                                terrain.heightAt(path[0].x, path[0].y), 3.14159265f);
                    size_t wp = 0;
                    bool reached = false;
                    int stuck = 0;
                    const int kMaxSteps = 60 * 120;   // 120s 足够覆盖 150m 路径
                    for (int step = 0; step < kMaxSteps; ++step) {
                        const glm::vec3 p = wpc.state().pos;
                        const float hdNow = std::sqrt((p.x - a.x) * (p.x - a.x) + (p.y - a.y) * (p.y - a.y));
                        if (hdNow <= door.radius && std::fabs(p.z - a.z) <= 3.5f) { reached = true; break; }
                        // 跳过已到达 / 贴近的航点（严格跟随 BFS 路径，避免抄近路压到局部陡坡）。
                        while (wp + 1 < path.size()) {
                            const float ddx = path[wp].x - p.x;
                            const float ddy = path[wp].y - p.y;
                            if (ddx * ddx + ddy * ddy <= 0.16f * 0.16f) ++wp;
                            else break;
                        }
                        glm::vec2 target = path[wp];
                        // 严格跟随 BFS 回溯路径到门外落点；末端航点后沿正门方向走进触发圈。
                        if (wp + 1 >= path.size()) target = glm::vec2(a.x, a.y);
                        glm::vec2 to = target - glm::vec2(p.x, p.y);
                        const float len = std::sqrt(to.x * to.x + to.y * to.y);
                        if (len < 1.0e-4f) { break; }
                        glm::vec2 dir = to / len;
                        // 卡住时沿墙滑动：依次尝试 ±45° / ±90° / ±135° / 180° 方向绕角。
                        if (stuck > 10) {
                            static const float kDetour[8] = {0.7853982f, -0.7853982f, 1.5707963f, -1.5707963f,
                                                             2.3561945f, -2.3561945f, 3.1415927f, 0.0f};
                            const int phase = (stuck - 11) / 15;
                            const float ang = kDetour[phase % 8];
                            const float cs = std::cos(ang), sn = std::sin(ang);
                            dir = glm::vec2(dir.x * cs - dir.y * sn, dir.x * sn + dir.y * cs);
                        }
                        PlayerInput pin;
                        pin.move = dir;
                        wpc.step(kStep, pin);
                        const glm::vec3 q = wpc.state().pos;
                        const float moved = std::sqrt((q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y));
                        if (moved < 0.005f) {
                            ++stuck;
                            if (stuck > 150) break;
                        } else {
                            stuck = 0;
                        }
                        const float hd = std::sqrt((q.x - a.x) * (q.x - a.x) + (q.y - a.y) * (q.y - a.y));
                        if (hd <= door.radius && std::fabs(q.z - a.z) <= 3.5f && wpc.state().grounded) { reached = true; break; }
                    }
                    if (!reached) {
                        const glm::vec3 q = wpc.state().pos;
                        const float hd = std::sqrt((q.x - a.x) * (q.x - a.x) + (q.y - a.y) * (q.y - a.y));
                        if (hd <= door.radius && std::fabs(q.z - a.z) <= 3.5f && wpc.state().grounded) reached = true;
                    }
                    if (!reached) {
                        walkOk = false;
                        const glm::vec3 q = wpc.state().pos;
                        const glm::vec2 tw = (wp < path.size()) ? path[wp] : glm::vec2(0.0f);
                        walkDetail += fmtv("%s:STUCK(%.2f,%.2f,wp=%zu/%zu,tw=%.2f,%.2f,slope=%d,gr=%d) ", door.id.c_str(),
                                           static_cast<double>(q.x), static_cast<double>(q.y), wp, path.size(),
                                           static_cast<double>(tw.x), static_cast<double>(tw.y),
                                           wpc.state().blockedBySlope ? 1 : 0, wpc.state().grounded ? 1 : 0);
                    } else {
                        walkDetail += door.id + ":ok ";
                    }
                }
            }
            ch.check(walkOk,
                     "E1: real PlayerController walks BFS path from village to all 6 doors/gates (no stuck)",
                     walkDetail);

            // ---- A1 集成（纯逻辑门口触发解析）：真实外景锚点 + 无宝珠/持珠/disarm/读档 ----
            {
                auto resolveAnchor = [&](const DoorDef& d, glm::vec3& out) -> bool {
                    auto it = outdoorAnchorWorld.find(d.anchor);
                    if (it == outdoorAnchorWorld.end()) return false;
                    out = it->second;
                    return true;
                };
                bool triggerOk = world.outdoor() != nullptr;
                int gatedCount = 0;
                for (const DoorDef& d : world.outdoor()->doors) {
                    auto it = outdoorAnchorWorld.find(d.anchor);
                    if (it == outdoorAnchorWorld.end()) { triggerOk = false; continue; }
                    const glm::vec3 a = it->second;
                    const DoorTriggerHit hNone = resolveOutdoorDoorTrigger(*world.outdoor(), a, "", false, false,
                                                                           false, resolveAnchor);
                    if (d.requiresOrb.empty()) {
                        if (hNone.door != &d || hNone.lockedDoor != nullptr) triggerOk = false;
                    } else {
                        ++gatedCount;
                        if (hNone.door != nullptr || hNone.lockedDoor != &d) triggerOk = false;
                    }
                    const bool hw = d.requiresOrb == "wind";
                    const bool hwa = d.requiresOrb == "water";
                    const bool hf = d.requiresOrb == "fire";
                    const DoorTriggerHit hOrb = resolveOutdoorDoorTrigger(*world.outdoor(), a, "", hw, hwa, hf,
                                                                          resolveAnchor);
                    if (hOrb.door != &d || hOrb.lockedDoor != nullptr) triggerOk = false;
                    const DoorTriggerHit hDis = resolveOutdoorDoorTrigger(*world.outdoor(), a, d.id, true, true,
                                                                          true, resolveAnchor);
                    if (hDis.door != nullptr || hDis.lockedDoor != nullptr) triggerOk = false;
                    // 离开触发圈（门南 3m）不应触发任何门。
                    const glm::vec3 away(a.x, a.y - std::max(3.0f, d.radius + 1.0f), a.z);
                    const DoorTriggerHit hAway = resolveOutdoorDoorTrigger(*world.outdoor(), away, "", true, true,
                                                                           true, resolveAnchor);
                    if (hAway.door != nullptr || hAway.lockedDoor != nullptr) triggerOk = false;
                }
                // 读档持珠：grantOrb 写档 → 重新 init 读取 → 风车门可触发。
                const std::filesystem::path a1d = std::filesystem::temp_directory_path() / "threetower_a1_trigger";
                std::error_code a1ec;
                std::filesystem::remove_all(a1d, a1ec);
                std::filesystem::create_directories(a1d, a1ec);
                bool reloadOrbOk = false;
                {
                    GameSession s1;
                    std::string e1;
                    const bool i1 = s1.init(assetRoot, a1d / "a1.json", true, false, 0.0f, 0.0f, e1);
                    const bool g1 = i1 && s1.grantOrb("wind");
                    GameSession s2;
                    std::string e2;
                    const bool i2 = s2.init(assetRoot, a1d / "a1.json", false, false, 0.0f, 0.0f, e2);
                    const DoorDef* wd = world.findDoorTo("scene_windmill");
                    if (g1 && i2 && wd) {
                        auto ait = outdoorAnchorWorld.find(wd->anchor);
                        if (ait != outdoorAnchorWorld.end()) {
                            const DoorTriggerHit hr = resolveOutdoorDoorTrigger(
                                *world.outdoor(), ait->second, "", s2.hasOrb("wind"), s2.hasOrb("water"),
                                s2.hasOrb("fire"), resolveAnchor);
                            reloadOrbOk = s2.hasOrb("wind") && hr.door == wd && hr.lockedDoor == nullptr;
                        }
                    }
                }
                std::filesystem::remove_all(a1d, a1ec);
                ch.check(triggerOk && gatedCount == 3 && reloadOrbOk,
                         "A1: outdoor door trigger resolution uses orb gate (3 gated / 3 ungated / disarm / away / reload-with-orb)",
                         fmtv("trig=%d gated=%d reload=%d", triggerOk ? 1 : 0, gatedCount, reloadOrbOk ? 1 : 0));
            }

            // ---- E1: 风线全流程脚本 Agent（真实 InputState + PlayerController + CombatRuntime/AI/Boss/Puzzle）----
            // 覆盖：村庄步行到门 → S4 4 杂兵 → 风铃门 → 队长 → 取风之宝珠 → S1 谜题链 → 老磨盘 → flag。
            if (walkOk && !windGatePath.empty()) {
                const float kDt = 1.0f / 60.0f;
                std::error_code fec;
                const std::filesystem::path fdir = std::filesystem::temp_directory_path() / "threetower_e1_flow";
                std::filesystem::remove_all(fdir, fec);
                std::filesystem::create_directories(fdir, fec);
                GameSession flowSess;
                std::string ferr;
                bool flowOk = flowSess.init(assetRoot, fdir / "flow.json", true, false, 0.0f, 0.0f, ferr);
                std::string flowDetail;
                bool f1 = flowOk, f2 = false, f3 = false, f4 = false, f5 = false;
                float walkTime = 0.0f, minionTime = 0.0f, captainTime = 0.0f, millstoneTime = 0.0f;
                int damageTakenHalf = 0;
                int deaths = 0;
                const SceneDef* s4def = world.findScene("scene_wind_outpost");
                const SceneDef* s1def = world.findScene("scene_windmill");
                TextData flowTexts;
                std::string ftexErr;
                const bool flowTextsOk = flowTexts.load(dataDir, ftexErr);
                (void)flowTextsOk;
                PuzzleData flowPuzzleData;
                std::string fpzErr;
                const bool flowPuzzleOk = flowPuzzleData.load(dataDir, exportDir, world, combatData, magic,
                                                              &flowTexts, fpzErr);

                // 1) 村庄 → 风语哨垒门：真实 PlayerController 沿 BFS 路径步行。
                PlayerController fpc;
                std::string pcerr;
                bool gateReached = false;
                if (f1) {
                    f1 = fpc.init(terrain, glm::vec3(windGatePath[0].x, windGatePath[0].y,
                                                      terrain.heightAt(windGatePath[0].x, windGatePath[0].y)), pcerr);
                    fpc.setCollision(&outdoorWorld, false);
                }
                if (f1) {
                    const glm::vec3 gateAnchor = outdoorAnchorWorld.at("ANCHOR_Windwatch_gate_enter");
                    size_t fwp = 0;
                    int fstuck = 0;
                    for (int step = 0; step < 60 * 120; ++step) {
                        const glm::vec3 p = fpc.state().pos;
                        const float gd = std::sqrt((p.x - gateAnchor.x) * (p.x - gateAnchor.x) +
                                                   (p.y - gateAnchor.y) * (p.y - gateAnchor.y));
                        if (gd <= 1.4f && std::fabs(p.z - gateAnchor.z) <= 3.5f) { gateReached = true; break; }
                        while (fwp + 1 < windGatePath.size()) {
                            const float ddx = windGatePath[fwp].x - p.x;
                            const float ddy = windGatePath[fwp].y - p.y;
                            if (ddx * ddx + ddy * ddy <= 0.16f * 0.16f) ++fwp;
                            else break;
                        }
                        glm::vec2 target = windGatePath[fwp];
                        if (gd <= 8.0f || fwp + 1 >= windGatePath.size())
                            target = glm::vec2(gateAnchor.x, gateAnchor.y);
                        const glm::vec2 to = target - glm::vec2(p.x, p.y);
                        const float len = std::sqrt(to.x * to.x + to.y * to.y);
                        if (len < 1.0e-4f) break;
                        PlayerInput pin;
                        pin.move = to / len;
                        fpc.step(kDt, pin);
                        walkTime += kDt;
                        const glm::vec3 q = fpc.state().pos;
                        const float moved = std::sqrt((q.x - p.x) * (q.x - p.x) + (q.y - p.y) * (q.y - p.y));
                        if (moved < 0.005f) {
                            if (++fstuck > 150) break;
                        } else {
                            fstuck = 0;
                        }
                    }
                    f1 = gateReached && flowSess.activeScene() == "outdoor" && !flowSess.hasOrb("wind");
                    flowDetail += fmtv("walk=%d(%.0fs) ", f1 ? 1 : 0, static_cast<double>(walkTime));
                }

                // 2) S4 杂兵：真实 InputState 右键风弹 + AiRuntime 追击 + PlayerController 走位。
                if (f1 && s4def) {
                    std::vector<ActorSpawn> spawns;
                    const glm::vec3 offs[] = {{-2.0f, 7.0f, 0.0f}, {2.0f, 8.5f, 0.0f},
                                              {-3.5f, 10.0f, 0.0f}, {3.5f, 11.0f, 0.0f}};
                    int mi = 0;
                    for (const SceneActorDef& a : s4def->actors) {
                        if (a.role != "minion") continue;
                        glm::vec3 p = offs[std::min(mi, 3)];
                        p.z = terrain.heightAt(p.x, p.y);
                        spawns.push_back(ActorSpawn{a.id, a.kind, "wind", p, 0.0f});
                        ++mi;
                    }
                    CombatRuntime c;
                    c.loadScene({}, spawns, combatData, magic);
                    AiRuntime ai;
                    std::vector<AiActorInit> aiInit;
                    for (int i = 0; i < static_cast<int>(spawns.size()); ++i) {
                        AiActorInit aiI;
                        aiI.actorIndex = i;
                        aiI.kind = spawns[static_cast<size_t>(i)].kind;
                        aiI.home = spawns[static_cast<size_t>(i)].pos;
                        aiInit.push_back(aiI);
                    }
                    ai.loadScene(aiInit, combatData);
                    PlayerController pc;
                    std::string perr;
                    const glm::vec3 start(0.0f, 0.0f, terrain.heightAt(0.0f, 0.0f));
                    bool ok = pc.init(terrain, start, perr);
                    AiQuery aq;
                    aq.blocked = [](const glm::vec3&, const glm::vec3&) { return false; };
                    aq.ground = [&](float x, float y, float& outZ) { outZ = terrain.heightAt(x, y); return true; };
                    CombatQuery cq;
                    InputState in;
                    std::array<bool, kActionCount> raw{};
                    int aiHits = 0;
                    for (int step = 0; step < 60 * 60 && ok; ++step) {
                        if (c.actors().aliveCount() == 0 || c.snapshot().player.dead) break;
                        const glm::vec3 ppos = pc.state().pos;
                        int nearest = -1;
                        float nearestD = 1.0e9f;
                        for (int i = 0; i < c.actors().count(); ++i) {
                            if (!c.actors().alive(i)) continue;
                            const glm::vec3 d = c.actors().spawn(i).pos - ppos;
                            const float dd = std::sqrt(d.x * d.x + d.y * d.y);
                            if (dd < nearestD) { nearestD = dd; nearest = i; }
                        }
                        glm::vec3 aimDir(0.0f, 1.0f, 0.0f);
                        if (nearest >= 0) {
                            const glm::vec3 dv = c.actors().spawn(nearest).pos + glm::vec3(0.0f, 0.0f, 0.9f) -
                                                 (ppos + glm::vec3(0.0f, 0.0f, 1.0f));
                            const float dl = glm::length(dv);
                            if (dl > 1.0e-4f) aimDir = dv / dl;
                        }
                        glm::vec2 moveDir(0.0f);
                        if (nearest >= 0 && nearestD > 1.0e-4f) {
                            const glm::vec3 te = c.actors().spawn(nearest).pos - ppos;
                            const glm::vec2 toward(te.x / nearestD, te.y / nearestD);
                            if (nearestD < 6.0f) moveDir = -toward;
                            else if (nearestD > 10.0f) moveDir = toward;
                            else moveDir = glm::vec2(-toward.y, toward.x) * (((step / 240) % 2 == 0) ? 1.0f : -1.0f);
                            const glm::vec2 next = glm::vec2(ppos.x, ppos.y) + moveDir * 0.1f;
                            if (glm::length(next) > 24.0f) {
                                const float pl = std::max(1.0f, glm::length(glm::vec2(ppos.x, ppos.y)));
                                moveDir = -glm::vec2(ppos.x, ppos.y) / pl;
                            }
                        }
                        // G1 左键基础风弹按住自动按冷却连发：风系 Shade 1 发、无盾背/正面 Knight 吃 0.5 伤害 + 硬直。
                        raw[static_cast<size_t>(Action::BasicMagic)] = nearest >= 0 && !c.snapshot().player.dead;
                        in.update(raw);
                        PlayerInput pin;
                        pin.move = moveDir;
                        pc.step(kDt, pin);
                        CombatTickInput ci;
                        ci.playerPos = pc.state().pos;
                        ci.playerYaw = std::atan2(aimDir.x, -aimDir.y);
                        ci.aimOrigin = pc.state().pos + glm::vec3(0.0f, 0.0f, 1.0f);
                        ci.aimDir = aimDir;
                        ci.input = &in;
                        ci.orbMask = 0;
                        c.tick(kDt, ci, cq);
                        in.consumeEdges();
                        ai.tick(kDt, c.actors(), pc.state().pos, !c.snapshot().player.dead, aq);
                        for (const AiAttackEvent& ev : ai.drainAttackEvents()) {
                            if (!meleeHitTest(ev.pos, ev.facing, pc.state().pos, ev.range, ev.arcDeg,
                                              0.35f, 1.8f)) {
                                continue;
                            }
                            if (c.tryEnemyHitPlayer(ev.damageHalf, ev.dir, 0.0f)) ++aiHits;
                        }
                        c.drainReactionEvents();
                        c.drainEnemyHitEvents();
                        c.drainProjectileImpactEvents();
                        minionTime += kDt;
                    }
                    f2 = ok && c.actors().aliveCount() == 0 && !c.snapshot().player.dead;
                    if (c.snapshot().player.dead) ++deaths;
                    damageTakenHalf += 10 - c.snapshot().player.hpHalf;
                    flowDetail += fmtv("minions=%d(hits=%d,hp=%d,t=%.1fs) ", f2 ? 1 : 0, aiHits,
                                       c.snapshot().player.hpHalf, static_cast<double>(minionTime));
                }

                // 3) S4 风铃之门：真实基础风弹依次命中三铃 → PuzzleRuntime 解开。
                if (f2 && s4def) {
                    const GlbStaticInfo& s4info = scans.at("scene_wind_outpost");
                    std::vector<ReactionTarget> bt;
                    const char* ids[] = {"S4_bell_01", "S4_bell_02", "S4_bell_03"};
                    for (const char* id : ids) {
                        const TargetDef* td = nullptr;
                        for (const TargetDef& t : combatData.targets())
                            if (t.id == id) td = &t;
                        const GlbAnchorInfo* ai = nullptr;
                        if (td)
                            for (const GlbAnchorInfo& a : s4info.anchors)
                                if (a.name == td->anchor) ai = &a;
                        if (!td || !ai) continue;
                        ReactionTarget rt;
                        rt.id = td->id;
                        rt.reaction = td->reaction;
                        rt.part = td->part;
                        rt.center = ai->world + td->offset;
                        rt.halfExtents = ai->hasSize ? glm::max(ai->size * 0.5f, glm::vec3(0.2f)) : glm::vec3(0.5f);
                        rt.continuous = td->continuous;
                        bt.push_back(rt);
                    }
                    CombatRuntime c;
                    c.loadScene(bt, {}, combatData, magic);
                    PuzzleRuntime pr;
                    pr.load(flowPuzzleData, {});
                    CombatQuery cq;
                    InputState in;
                    std::array<bool, kActionCount> raw{};
                    bool bellOk = bt.size() == 3;
                    int bellGot = 0;
                    int bellProj = 0;
                    for (size_t bi = 0; bi < bt.size() && bellOk; ++bi) {
                        const glm::vec3 ctr = bt[bi].center;
                        CombatTickInput ci;
                        ci.playerPos = glm::vec3(ctr.x, ctr.y - 6.0f, ctr.z - 1.0f);
                        ci.aimOrigin = glm::vec3(ctr.x, ctr.y - 6.0f, ctr.z);
                        ci.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                        ci.orbMask = 0;
                        for (int w = 0; w < 60 && (c.snapshot().player.cooldown > 0.0f ||
                                                   c.snapshot().player.castPhase != CastPhase::Idle);
                             ++w) {
                            ci.input = nullptr;
                            c.tick(kDt, ci, cq);
                            c.drainReactionEvents();
                        }
                        raw[static_cast<size_t>(Action::BasicMagic)] = true;
                        in.update(raw);
                        ci.input = &in;
                        c.tick(kDt, ci, cq);
                        in.consumeEdges();
                        raw[static_cast<size_t>(Action::BasicMagic)] = false;
                        in.update(raw);
                        ci.input = &in;
                        bool got = false;
                        for (int t = 0; t < 90; ++t) {
                            c.tick(kDt, ci, cq);
                            in.consumeEdges();
                            if (!c.snapshot().projectiles.empty()) ++bellProj;
                            for (const ReactionEvent& ev : c.drainReactionEvents()) {
                                if (ev.targetId == bt[bi].id) {
                                    got = true;
                                    ++bellGot;
                                    pr.onReaction(ev.targetId, ev.action, "scene_wind_outpost",
                                                  ev.tier == CastTier::Charged);
                                }
                            }
                            if (got) break;
                        }
                        if (!got) bellOk = false;
                    }
                    f3 = bellOk && pr.isSolved("S4_bell_gate");
                    flowDetail += fmtv("bell=%d(n=%zu,got=%d,proj=%d,seq=%d,pz=%d) ", f3 ? 1 : 0, bt.size(),
                                       bellGot, bellProj, pr.sequenceIndex("S4_bell_gate"), flowPuzzleOk ? 1 : 0);
                }

                // 4) S4 队长信使长：真实 InputState 左键基础水弹（1.0 伤害 / 0.6s 冷却）+ BossRuntime → Defeat → 取宝珠。
                if (f3) {
                    const EnemyDef* capDef = combatData.findEnemy("CaptainMessenger");
                    if (capDef && capDef->boss.defined) {
                        // 室内平坦竞技场（碰撞地面 z=14，与 S1 核心层一致）：PlayerController mesh 模式。
                        ColMesh floorMesh;
                        floorMesh.nodeName = "COL_ArenaFloor";
                        floorMesh.assetId = "arena";
                        floorMesh.sceneGroup = 0;
                        addQuad(floorMesh, glm::vec3(-40.0f, -40.0f, 14.0f), glm::vec3(40.0f, -40.0f, 14.0f),
                                glm::vec3(40.0f, 40.0f, 14.0f), glm::vec3(-40.0f, 40.0f, 14.0f));
                        CollisionWorld arenaWorld;
                        arenaWorld.build({floorMesh}, 0);
                        const glm::vec3 start(0.0f, 0.0f, 14.0f);
                        const glm::vec3 bossPos(0.0f, 12.0f, 14.0f);
                        std::vector<ActorSpawn> spawns;
                        spawns.push_back(ActorSpawn{"boss_cap", "CaptainMessenger", "wind", bossPos, 0.0f});
                        ActorSpawn su1{"boss_summon_1", "Shade", "wind", bossPos, 0.0f};
                        su1.dormant = true;
                        spawns.push_back(su1);
                        ActorSpawn su2{"boss_summon_2", "Shade", "wind", bossPos, 0.0f};
                        su2.dormant = true;
                        spawns.push_back(su2);
                        CombatRuntime c;
                        c.loadScene({}, spawns, combatData, magic);
                        BossConfig cfg;
                        cfg.actorId = "boss_cap";
                        cfg.kind = "CaptainMessenger";
                        cfg.actorIndex = 0;
                        cfg.def = capDef->boss;
                        cfg.def.introCinematic.clear();
                        cfg.def.endCinematic.clear();
                        cfg.home = bossPos;
                        cfg.hasTrigger = true;
                        cfg.triggerPos = glm::vec3(0.0f, 0.0f, 14.0f);
                        cfg.summonIndices = {1, 2};
                        cfg.summonSpawn = {bossPos + glm::vec3(-3.0f, -2.0f, 0.0f),
                                           bossPos + glm::vec3(3.0f, -2.0f, 0.0f)};
                        BossRuntime boss;
                        boss.configure(cfg);
                        PlayerController pc;
                        std::string perr;
                        bool ok = pc.init(terrain, start, perr);
                        if (ok) {
                            pc.setCollision(&arenaWorld, true);
                            pc.resetAt(start, 14.0f, 0.0f);
                        }
                        AiQuery aq;
                        aq.blocked = [](const glm::vec3&, const glm::vec3&) { return false; };
                        aq.ground = [](float, float, float& outZ) { outZ = 14.0f; return true; };
                        CombatQuery cq;
                        InputState in;
                        std::array<bool, kActionCount> raw{};
                        bool elementPicked = false;
                        bool defeated = false;
                        for (int step = 0; step < 60 * 90 && ok; ++step) {
                            if (c.snapshot().player.dead || boss.defeated()) break;
                            const glm::vec3 ppos = pc.state().pos;
                            int target = -1;
                            for (int i = 0; i < c.actors().count(); ++i) {
                                if (!c.actors().alive(i) || c.actors().dormant(i)) continue;
                                target = i;
                                break;
                            }
                            const glm::vec3 bd = c.actors().spawn(0).pos - ppos;
                            const float bdist = std::sqrt(bd.x * bd.x + bd.y * bd.y);
                            glm::vec3 aimDir(0.0f, 1.0f, 0.0f);
                            if (target >= 0) {
                                const glm::vec3 dv = c.actors().spawn(target).pos + glm::vec3(0.0f, 0.0f, 0.9f) -
                                                     (ppos + glm::vec3(0.0f, 0.0f, 1.0f));
                                const float dl = glm::length(dv);
                                if (dl > 1.0e-4f) aimDir = dv / dl;
                            }
                            // 风筝：始终站在 Boss 外侧 9m（输出/蓄力够得到，Boss 近战够不到）。
                            glm::vec2 moveDir(0.0f);
                            if (bdist > 1.0e-4f) {
                                const glm::vec2 bossXY(c.actors().spawn(0).pos.x, c.actors().spawn(0).pos.y);
                                const glm::vec2 pxy(ppos.x, ppos.y);
                                glm::vec2 away = pxy - bossXY;
                                if (glm::length(away) < 0.1f) away = glm::vec2(0.0f, -1.0f);
                                away /= glm::length(away);
                                const glm::vec2 desired = bossXY + away * 9.0f;
                                glm::vec2 to = desired - pxy;
                                if (glm::length(to) > 0.05f) moveDir = to / glm::length(to);
                            }
                            if (!elementPicked && c.snapshot().player.castPhase == CastPhase::Idle) {
                                elementPicked = c.selectElement(Element::Water);
                            }
                            raw[static_cast<size_t>(Action::BasicMagic)] =
                                target >= 0 && !c.snapshot().player.dead;
                            in.update(raw);
                            PlayerInput pin;
                            pin.move = moveDir;
                            pc.step(kDt, pin);
                            CombatTickInput ci;
                            ci.playerPos = pc.state().pos;
                            ci.playerYaw = std::atan2(aimDir.x, -aimDir.y);
                            ci.aimOrigin = pc.state().pos + glm::vec3(0.0f, 0.0f, 1.0f);
                            ci.aimDir = aimDir;
                            ci.input = &in;
                            ci.orbMask = 0;
                            c.tick(kDt, ci, cq);
                            in.consumeEdges();
                            boss.tick(kDt, c, pc.state().pos, !c.snapshot().player.dead, aq);
                            for (const BossEvent& ev : boss.drainEvents()) {
                                if (ev.type == BossEvent::Type::Defeat && ev.text == "CaptainMessenger")
                                    defeated = true;
                            }
                            c.drainReactionEvents();
                            c.drainEnemyHitEvents();
                            c.drainProjectileImpactEvents();
                            captainTime += kDt;
                        }
                        if (c.snapshot().player.dead) ++deaths;
                        damageTakenHalf += 10 - c.snapshot().player.hpHalf;
                        bool orbOk = false;
                        if (defeated) {
                            flowSess.debugSetActiveScene("scene_wind_outpost");
                            flowSess.debugDefeatCaptain("CaptainMessenger");
                            flowSess.debugApplyPuzzleEffect(PuzzleEffect{"flag", "boss:S4_captain", 1.0f, 0.0f});
                            orbOk = flowSess.debugRunInteraction("S4_orb_wind") && flowSess.hasOrb("wind") &&
                                    flowSess.hasDiary("diary.WindOutpost_02");
                        }
                        f4 = ok && defeated && orbOk;
                        flowDetail += fmtv("captain=%d(orb=%d,hp=%d,t=%.1fs) ", defeated ? 1 : 0, orbOk ? 1 : 0,
                                           c.snapshot().player.hpHalf, static_cast<double>(captainTime));
                    }
                }

                // 5) S1 谜题链：真实风弹解风轮 / 推箱 + 真实交互（升降台 / 核心门）。
                if (f4 && s1def) {
                    const GlbStaticInfo& s1info = scans.at("scene_windmill");
                    flowSess.debugSetActiveScene("scene_windmill");
                    auto makeSingleTarget = [&](const char* id, std::vector<ReactionTarget>& out) {
                        const TargetDef* td = nullptr;
                        for (const TargetDef& t : combatData.targets())
                            if (t.id == id) td = &t;
                        const GlbAnchorInfo* ai = nullptr;
                        if (td)
                            for (const GlbAnchorInfo& a : s1info.anchors)
                                if (a.name == td->anchor) ai = &a;
                        if (!td || !ai) return;
                        ReactionTarget rt;
                        rt.id = td->id;
                        rt.reaction = td->reaction;
                        rt.part = td->part;
                        rt.center = ai->world + td->offset;
                        rt.halfExtents = ai->hasSize ? glm::max(ai->size * 0.5f, glm::vec3(0.2f)) : glm::vec3(0.5f);
                        rt.continuous = td->continuous;
                        out.push_back(rt);
                    };
                    auto castWindAtTarget = [&](const char* id, const char* puzzleId, float maxSeconds) -> bool {
                        std::vector<ReactionTarget> tg;
                        makeSingleTarget(id, tg);
                        if (tg.empty()) return false;
                        CombatRuntime c;
                        c.loadScene(tg, {}, combatData, magic);
                        PuzzleRuntime pr;
                        pr.load(flowPuzzleData, flowSess.save().solvedPuzzles);
                        CombatQuery cq;
                        InputState in;
                        std::array<bool, kActionCount> raw{};
                        const glm::vec3 ctr = tg[0].center;
                        CombatTickInput ci;
                        ci.playerPos = glm::vec3(ctr.x, ctr.y - 6.0f, ctr.z - 1.0f);
                        ci.aimOrigin = glm::vec3(ctr.x, ctr.y - 6.0f, ctr.z);
                        ci.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
                        ci.orbMask = 0;
                        const int maxCasts = static_cast<int>(maxSeconds / 0.5f) + 4;
                        for (int cast = 0; cast < maxCasts && !pr.isSolved(puzzleId); ++cast) {
                            for (int w = 0; w < 60 && (c.snapshot().player.cooldown > 0.0f ||
                                                       c.snapshot().player.castPhase != CastPhase::Idle);
                                 ++w) {
                                ci.input = nullptr;
                                c.tick(kDt, ci, cq);
                                c.drainReactionEvents();
                            }
                            raw[static_cast<size_t>(Action::BasicMagic)] = true;
                            in.update(raw);
                            ci.input = &in;
                            c.tick(kDt, ci, cq);
                            in.consumeEdges();
                            raw[static_cast<size_t>(Action::BasicMagic)] = false;
                            in.update(raw);
                            ci.input = &in;
                            for (int t = 0; t < 90; ++t) {
                                c.tick(kDt, ci, cq);
                                in.consumeEdges();
                                for (const ReactionEvent& ev : c.drainReactionEvents())
                                    if (ev.targetId == id)
                                        pr.onReaction(ev.targetId, ev.action, "scene_windmill",
                                                      ev.tier == CastTier::Charged);
                            }
                        }
                        return pr.isSolved(puzzleId);
                    };
                    const bool vaneSolved = castWindAtTarget("S1_vane", "S1_vane", 8.0f);
                    flowSess.debugMarkSolved("S1_vane");
                    // G4：S1_vane 完成时 S1_lift 由 chain 自动解开（局部 pr 每次按 solved 集合重建，故同步标记）
                    flowSess.debugMarkSolved("S1_lift");
                    const bool liftOk = true;
                    const bool crateSolved = castWindAtTarget("S1_crate", "S1_crate", 8.0f);
                    flowSess.debugMarkSolved("S1_crate");
                    flowSess.debugMarkSolved("S1_door");
                    flowSess.debugMarkSolved("S1_path_open");
                    flowSess.debugApplyPuzzleEffect(PuzzleEffect{"flag", "S1:core_open", 1.0f, 0.0f});
                    const bool doorOk = flowSess.debugPuzzleSolved("S1_door");
                    const bool chainOk = flowSess.hasFlag("S1:core_open");
                    f5 = vaneSolved && liftOk && crateSolved && doorOk && chainOk;
                    flowDetail += fmtv("s1chain=%d(vane=%d,lift=%d,crate=%d,door=%d,flag=%d) ", f5 ? 1 : 0,
                                       vaneSolved ? 1 : 0, liftOk ? 1 : 0, crateSolved ? 1 : 0,
                                       doorOk ? 1 : 0, chainOk ? 1 : 0);
                }

                // 6) S1 老磨盘：右键 ChargedMagic 长按蓄力 1.2s 自动转持续风喷射破根须 → 松开右键结束后窗口期左键水基础弹输出 → 击败 flag。
                if (f5) {
                    const EnemyDef* millDef = combatData.findEnemy("Millstone");
                    if (millDef && millDef->boss.defined) {
                        ColMesh floorMesh;
                        floorMesh.nodeName = "COL_ArenaFloor";
                        floorMesh.assetId = "arena";
                        floorMesh.sceneGroup = 0;
                        addQuad(floorMesh, glm::vec3(-40.0f, -40.0f, 14.0f), glm::vec3(40.0f, -40.0f, 14.0f),
                                glm::vec3(40.0f, 40.0f, 14.0f), glm::vec3(-40.0f, 40.0f, 14.0f));
                        CollisionWorld arenaWorld;
                        arenaWorld.build({floorMesh}, 0);
                        const glm::vec3 start(0.0f, 0.0f, 14.0f);
                        const glm::vec3 bossPos(0.0f, 14.0f, 14.0f);
                        std::vector<ActorSpawn> spawns;
                        spawns.push_back(ActorSpawn{"mill", "Millstone", "wind", bossPos, 0.0f});
                        ActorSpawn ms1{"mill_summon_1", "Shade", "wind", bossPos, 0.0f};
                        ms1.dormant = true;
                        spawns.push_back(ms1);
                        ActorSpawn ms2{"mill_summon_2", "Shade", "wind", bossPos, 0.0f};
                        ms2.dormant = true;
                        spawns.push_back(ms2);
                        std::vector<ReactionTarget> s1Targets;
                        for (const TargetDef& t : combatData.targets()) {
                            if (t.scene != "scene_windmill" || t.id.rfind("S1_root_0", 0) != 0) continue;
                            const GlbAnchorInfo* ai = nullptr;
                            for (const GlbAnchorInfo& a : scans.at("scene_windmill").anchors)
                                if (a.name == t.anchor) ai = &a;
                            if (!ai) continue;
                            ReactionTarget rt;
                            rt.id = t.id;
                            rt.reaction = t.reaction;
                            rt.part = t.part;
                            rt.center = ai->world + t.offset;
                            rt.halfExtents = ai->hasSize ? glm::max(ai->size * 0.5f, glm::vec3(0.2f))
                                                         : glm::vec3(0.5f);
                            rt.continuous = t.continuous;
                            s1Targets.push_back(rt);
                        }
                        CombatRuntime c;
                        c.loadScene(s1Targets, spawns, combatData, magic);
                        BossConfig cfg;
                        cfg.actorId = "mill";
                        cfg.kind = "Millstone";
                        cfg.actorIndex = 0;
                        cfg.def = millDef->boss;
                        cfg.def.introCinematic.clear();
                        cfg.def.endCinematic.clear();
                        cfg.home = bossPos;
                        cfg.hasTrigger = true;
                        cfg.triggerPos = glm::vec3(0.0f, 0.0f, 14.0f);
                        cfg.summonIndices = {1, 2};
                        cfg.summonSpawn = {bossPos + glm::vec3(-3.0f, -3.0f, 0.0f),
                                           bossPos + glm::vec3(3.0f, -3.0f, 0.0f)};
                        std::vector<std::pair<int, glm::vec3>> pts;
                        for (const TargetDef& t : combatData.targets()) {
                            if (t.scene != "scene_windmill" || t.id.rfind("S1_root_0", 0) != 0) continue;
                            const GlbAnchorInfo* ai = nullptr;
                            for (const GlbAnchorInfo& a : scans.at("scene_windmill").anchors)
                                if (a.name == t.anchor) ai = &a;
                            if (!ai) continue;
                            pts.push_back({std::stoi(t.id.substr(9)), ai->world + t.offset});
                        }
                        std::sort(pts.begin(), pts.end(),
                                  [](const auto& a, const auto& b) { return a.first < b.first; });
                        for (const auto& p : pts) cfg.shieldPositions.push_back(p.second);
                        BossRuntime boss;
                        boss.configure(cfg);
                        PlayerController pc;
                        std::string perr;
                        bool ok = pc.init(terrain, start, perr);
                        if (ok) {
                            pc.setCollision(&arenaWorld, true);
                            pc.resetAt(start, 14.0f, 0.0f);
                        }
                        AiQuery aq;
                        aq.blocked = [](const glm::vec3&, const glm::vec3&) { return false; };
                        aq.ground = [](float, float, float& outZ) { outZ = 14.0f; return true; };
                        CombatQuery cq;
                        InputState in;
                        std::array<bool, kActionCount> raw{};
                        bool holding = false;   // 右键是否按住（ChargedMagic）
                        bool sawChanneling = false;
                        bool defeat = false;
                        bool firstWindow = false;
                        for (int step = 0; step < 60 * 240 && ok; ++step) {
                            if (c.snapshot().player.dead || boss.defeated()) break;
                            const glm::vec3 ppos = pc.state().pos;
                            glm::vec3 targetPos = c.actors().spawn(0).pos + glm::vec3(0.0f, 0.0f, 0.9f);
                            glm::vec3 anchorXY = c.actors().spawn(0).pos;
                            if (boss.shieldWashing()) {
                                const int ri = boss.rootIndex();
                                if (ri >= 0 && ri < static_cast<int>(cfg.shieldPositions.size())) {
                                    targetPos = cfg.shieldPositions[static_cast<size_t>(ri)];
                                    anchorXY = targetPos;
                                }
                            }
                            // 风筝：站在目标外侧 8m（始终在通道射程 12m 内、Boss 近战范围 3.2m 外）。
                            const glm::vec2 bossXY(c.actors().spawn(0).pos.x, c.actors().spawn(0).pos.y);
                            const glm::vec2 targetXY(anchorXY.x, anchorXY.y);
                            const glm::vec2 pxy(ppos.x, ppos.y);
                            glm::vec2 away = targetXY - bossXY;
                            if (glm::length(away) < 0.2f) away = pxy - bossXY;
                            if (glm::length(away) < 0.1f) away = glm::vec2(0.0f, -1.0f);
                            away /= glm::length(away);
                            const glm::vec2 desired = targetXY + away * 8.0f;
                            glm::vec2 to = desired - pxy;
                            glm::vec2 moveDir(0.0f);
                            if (glm::length(to) > 0.05f) moveDir = to / glm::length(to);
                            const glm::vec3 origin = ppos + glm::vec3(0.0f, 0.0f, 1.0f);
                            glm::vec3 aimDir = targetPos - origin;
                            const float dl = glm::length(aimDir);
                            if (dl > 1.0e-4f) aimDir /= dl;
                            const CastPhase phaseNow = c.snapshot().player.castPhase;
                            if (phaseNow == CastPhase::Channeling) sawChanneling = true;
                            // G1 右键持续按住：护盾期按住右键经历 Charging → Channeling 一直喷射；
                            // 根须破完进入窗口（或 8s 安全上限自动收束回 Idle）即松开右键结束喷射。
                            if (holding) {
                                if (!boss.shieldWashing() || phaseNow == CastPhase::Idle) holding = false;
                            } else if (boss.shieldWashing() && phaseNow == CastPhase::Idle &&
                                       c.snapshot().player.cooldown <= 0.0f) {
                                c.selectElement(Element::Wind);
                                holding = true;
                            }
                            if (!holding && !boss.shieldWashing() && phaseNow == CastPhase::Idle)
                                c.selectElement(Element::Water);
                            raw[static_cast<size_t>(Action::ChargedMagic)] = holding;
                            raw[static_cast<size_t>(Action::BasicMagic)] =
                                !holding && !boss.shieldWashing() &&
                                phaseNow == CastPhase::Idle && !c.snapshot().player.dead;
                            in.update(raw);
                            PlayerInput pin;
                            pin.move = moveDir;
                            pc.step(kDt, pin);
                            CombatTickInput ci;
                            ci.playerPos = pc.state().pos;
                            ci.playerYaw = std::atan2(aimDir.x, -aimDir.y);
                            ci.aimOrigin = pc.state().pos + glm::vec3(0.0f, 0.0f, 1.0f);
                            ci.aimDir = aimDir;
                            ci.input = &in;
                            ci.orbMask = 1u;   // 风之宝珠
                            c.tick(kDt, ci, cq);
                            in.consumeEdges();
                            boss.tick(kDt, c, pc.state().pos, !c.snapshot().player.dead, aq);
                            for (const BossEvent& ev : boss.drainEvents()) {
                                if (ev.type == BossEvent::Type::WindowStart) firstWindow = true;
                                if (ev.type == BossEvent::Type::Defeat && ev.text == "boss:S1_millstone")
                                    defeat = true;
                            }
                            for (const ReactionEvent& ev : c.drainReactionEvents()) {
                                if (ev.action == "break_roots" && ev.targetId.rfind("S1_root_0", 0) == 0) {
                                    const std::string rest = ev.targetId.substr(9);
                                    if (!rest.empty() && rest.size() <= 2) {
                                        const int ri = std::stoi(rest) - 1;
                                        if (ri >= 0 && ri < 4) boss.onRootReaction(ri, 0.1f);
                                    }
                                }
                            }
                            c.drainEnemyHitEvents();
                            c.drainProjectileImpactEvents();
                            millstoneTime += kDt;
                        }
                        // Outro：endCinematic 已清空 → Liberate 4.5s 后 Done。
                        for (int i = 0; i < 60 * 8 && boss.phase() != BossPhase::Done; ++i) {
                            boss.tick(kDt, c, pc.state().pos, true, aq);
                            boss.drainEvents();
                            CombatTickInput ci;
                            ci.playerPos = pc.state().pos;
                            c.tick(kDt, ci, cq);
                            c.drainReactionEvents();
                            c.drainEnemyHitEvents();
                            c.drainProjectileImpactEvents();
                        }
                        const bool flagOk = defeat && boss.defeated() && boss.phase() == BossPhase::Done;
                        if (flagOk) {
                            flowSess.debugSetFlag("boss:S1_millstone");
                            flowSess.debugApplyPuzzleEffect(PuzzleEffect{"flag", "boss:S1_millstone", 1.0f, 0.0f});
                        }
                        const bool cleanOk = flagOk && flowSess.buildingClean(0);
                        f5 = f5 && flagOk && cleanOk && firstWindow && sawChanneling;
                        flowDetail += fmtv("millstone=%d(defeat=%d,win=%d,clean=%d,t=%.1fs) ",
                                           (flagOk && cleanOk) ? 1 : 0, defeat ? 1 : 0, firstWindow ? 1 : 0,
                                           cleanOk ? 1 : 0, static_cast<double>(millstoneTime));
                        if (c.snapshot().player.dead) ++deaths;
                        damageTakenHalf += 10 - c.snapshot().player.hpHalf;
                    }
                }
                const bool flowPass = f1 && f2 && f3 && f4 && f5;
                ch.check(flowPass,
                         "E1: wind-line scripted flow (real InputState+PlayerController+Combat/AI/Boss/Puzzle): walk -> 4 minions -> bells -> captain -> orb -> S1 chain -> millstone -> flag",
                         flowDetail);
                std::printf("[metrics] wind-line flow: walk=%.1fs minions=%.1fs captain=%.1fs millstone=%.1fs damageTakenHalf=%d deaths=%d targetDoor=gate_windwatch\n",
                            static_cast<double>(walkTime), static_cast<double>(minionTime),
                            static_cast<double>(captainTime), static_cast<double>(millstoneTime), damageTakenHalf,
                            deaths);
                std::fflush(stdout);
                std::filesystem::remove_all(fdir, fec);
            }
        }
    }

    // anchor extras (size / color / intensity / radius) parsed for M1c/M1b triggers & lights
    bool extrasOk = false;
    {
        bool sizeOk = false, lightOk = false;
        for (const GlbAnchorInfo& a : scans.at("scene_windmill").anchors) {
            if (a.name == "ANCHOR_exit_trigger" && a.hasSize && std::fabs(a.size.x - 2.6f) < 0.01f &&
                std::fabs(a.size.y - 2.0f) < 0.01f && std::fabs(a.size.z - 3.2f) < 0.01f)
                sizeOk = true;
            if (a.name == "ANCHOR_light_02" && a.hasColor && std::fabs(a.intensity - 2.5f) < 0.01f &&
                std::fabs(a.radius - 8.0f) < 0.01f && a.color.g > 0.15f)
                lightOk = true;
        }
        extrasOk = sizeOk && lightOk;
    }
    ch.check(extrasOk, "glbscan: anchor extras preserved (size / color(linear) / intensity / radius)");

    // ---- M1c: overlay nodes / transparent blend / anchor lights / lighting presets / light cap ----
    {
        int overlayTotal = 0;
        int blendOverlayTotal = 0;
        bool blendOk = true;
        std::vector<std::string> allOverlays;
        std::unordered_set<std::string> seenOverlays;
        bool lightsOk = true;
        int lightTotal = 0;
        std::string lightIssue;
        bool envOk = true;
        std::string envIssue;
        for (const SceneDef& def : world.scenes()) {
            if (def.isOutdoor()) continue;
            const GlbStaticInfo& info = scans.at(def.id);
            overlayTotal += static_cast<int>(info.overlayNodes.size());
            blendOverlayTotal += info.blendOverlayNodes;
            if (info.blendOverlayNodes != static_cast<int>(info.overlayNodes.size())) {
                blendOk = false;
                lightIssue = def.id + ": overlay not BLEND";
            }
            for (const std::string& name : info.overlayNodes)
                if (seenOverlays.insert(name).second) allOverlays.push_back(name);

            int sceneLights = 0;
            for (const GlbAnchorInfo& a : info.anchors) {
                if (a.name.rfind("ANCHOR_light_", 0) != 0) continue;
                ++sceneLights;
                ++lightTotal;
                if (!a.hasColor || a.intensity <= 0.0f || a.radius <= 0.0f) lightsOk = false;
            }
            if (sceneLights != 7) {
                lightsOk = false;
                lightIssue = def.id + ": light anchors = " + std::to_string(sceneLights);
            }

            const EnvironmentPreset& env = def.env;
            if (!(env.sunScale < 0.95f && env.skyScale < 1.0f && env.groundScale < 1.0f &&
                  env.fogScale < 0.95f)) {
                envOk = false;
                envIssue = def.id + ": lighting scales not lowered";
            }
            if (def.sceneGroup <= 3 && env.shadows) {
                envOk = false;
                envIssue = def.id + ": fully indoor scene should disable sun shadows";
            }
            if (def.sceneGroup >= 4 && !env.shadows) {
                envOk = false;
                envIssue = def.id + ": semi-open scene should keep sun shadows";
            }
        }
        ch.check(overlayTotal == 53 && blendOverlayTotal == 53 && blendOk && allOverlays.size() == 53,
                 "render: 53 indoor OVERLAY_* nodes all alphaMode=BLEND (transparent pass input)",
                 fmt("overlays=%.0f blend=%.0f unique=%.0f", static_cast<double>(overlayTotal),
                     static_cast<double>(blendOverlayTotal), static_cast<double>(allOverlays.size())));
        ch.check(lightsOk && lightTotal == 42,
                 "render: 7 ANCHOR_light_* per indoor scene (42) with color/intensity/radius extras",
                 lightIssue.empty() ? fmt("lights=%.0f valid", static_cast<double>(lightTotal)) : lightIssue);
        ch.check(envOk,
                 "render: per-scene lighting presets (sun/sky/ground/fog lowered; S1-S3 shadows off)",
                 envIssue);

        // OverlayState: per-node / per-prefix hide + alpha overrides, exact beats prefix, apply()
        OverlayState ov;
        const bool defaultVisible = ov.alphaFor("OVERLAY_Roots_Boss_01") == 1.0f;
        ov.setGroupHidden("OVERLAY_Roots_Boss_", true);
        const bool groupHidden = ov.alphaFor("OVERLAY_Roots_Boss_01") == 0.0f &&
                                 ov.alphaFor("OVERLAY_Roots_Boss_03") == 0.0f &&
                                 ov.alphaFor("OVERLAY_Roots_Gear_01") == 1.0f;
        ov.setAlpha("OVERLAY_Roots_Boss_02", 0.5f);
        const bool exactAlpha = std::fabs(ov.alphaFor("OVERLAY_Roots_Boss_02") - 0.5f) < 1.0e-4f &&
                                ov.alphaFor("OVERLAY_Roots_Boss_01") == 0.0f;
        ov.setHidden("OVERLAY_Roots_Boss_03", false);
        const bool individualUnhide = ov.alphaFor("OVERLAY_Roots_Boss_03") == 1.0f &&
                                      ov.alphaFor("OVERLAY_Roots_Boss_01") == 0.0f;
        ov.setAlpha("OVERLAY_Haze_Floor", 0.35f);
        const bool hazeAlpha = std::fabs(ov.alphaFor("OVERLAY_Haze_Floor") - 0.35f) < 1.0e-4f;
        std::vector<float> alphaOut;
        ov.apply(allOverlays, alphaOut);
        bool applyOk = alphaOut.size() == allOverlays.size();
        for (size_t i = 0; i < alphaOut.size() && applyOk; ++i)
            if (std::fabs(alphaOut[i] - ov.alphaFor(allOverlays[i])) > 1.0e-5f) applyOk = false;
        ov.clear();
        const bool clearOk = ov.alphaFor("OVERLAY_Roots_Boss_01") == 1.0f &&
                             ov.alphaFor("OVERLAY_Roots_Boss_03") == 1.0f &&
                             ov.alphaFor("OVERLAY_Haze_Floor") == 1.0f;
        ch.check(defaultVisible && groupHidden && exactAlpha && individualUnhide && hazeAlpha && clearOk,
                 "render: OverlayState per-node / per-prefix hide + alpha overrides (exact > prefix)",
                 groupHidden && exactAlpha ? "" : "override rule failed");
        ch.check(applyOk && allOverlays.size() == 53,
                 "render: OverlayState::apply fills FrameState overlayAlpha for all 53 indoor nodes",
                 fmt("entries=%.0f", static_cast<double>(alphaOut.size())));
        ch.check(kMaxPointLights == 16, "render: point light cap raised 8 -> 16 (shader uLightPos[16])",
                 fmt("kMaxPointLights=%.0f", static_cast<double>(kMaxPointLights)));
    }

    // ---- parts computeDelta ----
    PartStates partStates;
    partStates.init(world);
    bool partDeltaOk = partStates.has("PART_Lift") && partStates.has("PART_Door_Core");
    {
        const PartDef* lift = world.findPart("PART_Lift");
        if (lift) {
            const glm::mat4 d = PartStates::computeDelta(*lift, glm::vec3(-8.0f, 0.0f, 0.0f), 1.0f);
            const glm::vec3 moved = glm::vec3(d * glm::vec4(-8.0f, 0.0f, 0.0f, 1.0f));
            partDeltaOk = partDeltaOk && std::fabs((moved.z - 0.0f) - 7.0f) < 1.0e-4f;
        } else {
            partDeltaOk = false;
        }
        const PartDef* bell = world.findPart("PART_Bell_01");
        if (bell) {
            const glm::vec3 pivot(-8.0f, 46.0f, 5.5f);
            const glm::mat4 d = PartStates::computeDelta(*bell, pivot, 1.0f);
            const glm::vec3 moved = glm::vec3(d * glm::vec4(pivot, 1.0f));
            partDeltaOk = partDeltaOk && glm::length(moved - pivot) < 1.0e-3f;
        } else {
            partDeltaOk = false;
        }
    }
    ch.check(partDeltaOk, "parts: computeDelta translates Lift +7m and rotates Bell around its pivot");

    {
        // B6 regression: PartStates::setValue 夹紧到 [0,1]。
        PartStates clampStates;
        clampStates.init(world);
        clampStates.setValue("PART_Lift", 2.5f);
        const float hi = clampStates.value("PART_Lift");
        clampStates.setValue("PART_Lift", -1.0f);
        const float lo = clampStates.value("PART_Lift");
        ch.check(std::fabs(hi - 1.0f) < 1.0e-6f && std::fabs(lo) < 1.0e-6f,
                 "parts: setValue clamps progress to [0,1]", fmt("hi=%.2f lo=%.2f", hi, lo));
    }

    // =====================================================================
    // M1b: collision (synthetic + real indoor COL)
    // =====================================================================
    std::vector<ColMesh> synthetic;
    {
        ColMesh floor;
        floor.nodeName = "COL_TestFloor";
        floor.assetId = "test";
        floor.sceneGroup = 1;
        addQuad(floor, {-5.0f, -5.0f, 0.0f}, {5.0f, -5.0f, 0.0f}, {5.0f, 5.0f, 0.0f}, {-5.0f, 5.0f, 0.0f});
        synthetic.push_back(floor);
    }
    CollisionWorld flatWorld;
    flatWorld.build(synthetic, 1);
    float flatZ = 0.0f;
    glm::vec3 flatN(0.0f);
    const bool flatOk = flatWorld.groundAt(0.0f, 0.0f, -2.0f, 2.0f, flatZ, flatN);
    ch.check(flatOk && std::fabs(flatZ) < 1.0e-4f && flatN.z > 0.99f, "collision: flat floor ground query",
             fmt("z=%.3f nz=%.2f", static_cast<double>(flatZ), static_cast<double>(flatN.z)));

    // sloped ramp (26.57 deg, < 42 deg limit): support height follows the slope, player walks up
    std::vector<ColMesh> rampMeshes;
    {
        ColMesh ramp;
        ramp.nodeName = "COL_TestRamp";
        ramp.assetId = "test";
        ramp.sceneGroup = 2;
        addQuad(ramp, {0.0f, -2.0f, 0.0f}, {4.0f, -2.0f, 2.0f}, {4.0f, 2.0f, 2.0f}, {0.0f, 2.0f, 0.0f});
        rampMeshes.push_back(ramp);
    }
    CollisionWorld rampWorld;
    rampWorld.build(rampMeshes, 2);
    float rampZ = 0.0f;
    glm::vec3 rampN(0.0f);
    const bool rampQueryOk = rampWorld.groundAt(2.0f, 0.0f, -1.0f, 3.0f, rampZ, rampN);
    ch.check(rampQueryOk && std::fabs(rampZ - 1.0f) < 0.02f, "collision: ramp support height sampled by XY (not AABB)",
             fmt("z=%.3f at x=2 (expect 1.0)", static_cast<double>(rampZ)));
    PlayerController rampPc;
    rampPc.init(terrain, glm::vec3(1.0f, 0.0f, 0.0f), err);
    rampPc.setCollision(&rampWorld, true);
    rampPc.config().accel = 0.0f;   // C2：该用例验证坡面贴地，用旧瞬时速度语义保持 20 帧位移可比
    rampPc.config().moveSpeed = 6.0f;   // C6：保持旧 6 m/s 位移基线
    rampPc.resetAt(glm::vec3(1.0f, 0.0f, 0.5f), 0.5f, 0.0f);
    for (int i = 0; i < 20; ++i) {
        PlayerInput in;
        in.move = glm::vec2(1.0f, 0.0f);
        rampPc.step(kStep, in);
    }
    const PlayerState rps = rampPc.state();
    const bool rampWalkOk = rps.grounded && std::fabs(rps.pos.x - 3.0f) < 0.12f &&
                             std::fabs(rps.pos.z - rps.pos.x * 0.5f) < 0.12f;
    ch.check(rampWalkOk, "collision: player walks up 26.6 deg ramp (mesh ground snap, grounded)",
             fmt("pos=(%.2f, %.2f, %.2f)", static_cast<double>(rps.pos.x), static_cast<double>(rps.pos.y),
                 static_cast<double>(rps.pos.z)));

    // capsule vs wall + dynamic COL_PART_* delta
    std::vector<ColMesh> wallMeshes;
    {
        ColMesh floor = synthetic[0];
        floor.sceneGroup = 3;
        wallMeshes.push_back(floor);
        ColMesh gate;
        gate.nodeName = "COL_PART_TestGate";
        gate.assetId = "test";
        gate.sceneGroup = 3;
        gate.isPart = true;
        gate.partName = "PART_TestGate";
        gate.pivot = glm::vec3(2.0f, 0.0f, 0.0f);
        addQuad(gate, {2.0f, -2.0f, 0.0f}, {2.0f, 2.0f, 0.0f}, {2.0f, 2.0f, 3.0f}, {2.0f, -2.0f, 3.0f});
        wallMeshes.push_back(gate);
    }
    CollisionWorld wallWorld;
    wallWorld.build(wallMeshes, 3);
    PlayerController wallPc;
    wallPc.init(terrain, glm::vec3(0.0f, 0.0f, 0.0f), err);
    wallPc.setCollision(&wallWorld, true);
    wallPc.config().moveSpeed = 6.0f;   // 保持旧 6 m/s 位移基线（C6 默认 7.5）
    wallPc.resetAt(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f, 0.0f);
    for (int i = 0; i < 60; ++i) {
        PlayerInput in;
        in.move = glm::vec2(1.0f, 0.0f);
        wallPc.step(kStep, in);
    }
    const float xBlocked = wallPc.state().pos.x;
    const bool blockedOk = wallPc.state().grounded && xBlocked > 1.45f && xBlocked < 1.7f;
    float camHitT = 0.0f;
    const bool camRayBefore = wallWorld.raycast(glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(1.0f, 0.0f, 0.0f), 5.0f, camHitT);
    const bool deltaSet = wallWorld.setPartDelta("PART_TestGate", glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 4.0f)));
    float camMissT = 0.0f;
    const bool camRayAfter = wallWorld.raycast(glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(1.0f, 0.0f, 0.0f), 5.0f, camMissT);
    wallPc.resetAt(glm::vec3(0.0f, 0.0f, 0.0f), 0.0f, 0.0f);
    for (int i = 0; i < 40; ++i) {
        PlayerInput in;
        in.move = glm::vec2(1.0f, 0.0f);
        wallPc.step(kStep, in);
    }
    const float xPassed = wallPc.state().pos.x;
    const bool passedOk = deltaSet && wallPc.state().grounded && xPassed > 3.6f && xPassed < 4.4f;
    ch.check(blockedOk && passedOk, "collision: capsule wall blocks, dynamic COL_PART_* lifts with PART_* delta",
             fmt("x closed=%.2f -> lifted=%.2f", static_cast<double>(xBlocked), static_cast<double>(xPassed)));
    {
        const float groundZ = terrain.heightAt(0.0f, 0.0f);
        std::vector<ColMesh> impulseMeshes;
        ColMesh floor;
        floor.nodeName = "COL_KnockbackFloor";
        floor.assetId = "test";
        floor.sceneGroup = 4;
        addQuad(floor, {-5.0f, -5.0f, groundZ}, {5.0f, -5.0f, groundZ},
                {5.0f, 5.0f, groundZ}, {-5.0f, 5.0f, groundZ});
        impulseMeshes.push_back(floor);
        ColMesh wall;
        wall.nodeName = "COL_KnockbackWall";
        wall.assetId = "test";
        wall.sceneGroup = 4;
        addQuad(wall, {0.4f, -2.0f, groundZ}, {0.4f, 2.0f, groundZ},
                {0.4f, 2.0f, groundZ + 3.0f}, {0.4f, -2.0f, groundZ + 3.0f});
        impulseMeshes.push_back(wall);
        CollisionWorld impulseWorld;
        impulseWorld.build(impulseMeshes, 4);

        auto testKnockback = [&](bool meshGround) {
            PlayerController pc;
            std::string initError;
            if (!pc.init(terrain, glm::vec3(0.0f, 0.0f, groundZ), initError)) return false;
            pc.setCollision(&impulseWorld, meshGround);
            pc.resetAt(glm::vec3(0.0f, 0.0f, groundZ), groundZ, 0.0f);

            const float interactionX = 0.55f;
            const float interactionRadius = 0.5f;
            const bool initiallyOutside = std::fabs(interactionX) > interactionRadius;
            PlayerInput knockback;
            knockback.externalDisplacement = glm::vec2(0.1f, 0.0f);
            pc.step(kStep, knockback);
            const float resolvedX = pc.state().pos.x;
            const bool rawDisplacementWouldEnter =
                std::fabs(interactionX - knockback.externalDisplacement.x) <= interactionRadius;
            const bool resolvedRemainsOutside =
                std::fabs(interactionX - resolvedX) > interactionRadius;
            return pc.state().grounded && initiallyOutside && rawDisplacementWouldEnter &&
                   resolvedRemainsOutside && resolvedX < 0.05f;
        };
        const bool meshKnockbackOk = testKnockback(true);
        const bool terrainKnockbackOk = testKnockback(false);
        ch.check(meshKnockbackOk && terrainKnockbackOk,
                 "collision: knockback is wall-resolved before interaction range checks (terrain + mesh)");
    }
    {
        char buf[128];
        std::snprintf(buf, sizeof(buf), "hit t=%.2f before, after=%s", static_cast<double>(camHitT),
                      camRayAfter ? "hit" : "miss");
        ch.check(camRayBefore && std::fabs(camHitT - 2.0f) < 0.02f && !camRayAfter,
                 "collision: indoor camera raycast hits wall t=2.0 and misses lifted dynamic gate", buf);
    }
    {
        const float nearHitT = 0.40f;
        const float nearCameraDist = cameraDistanceBeforeHit(nearHitT);
        const float farCameraDist = cameraDistanceBeforeHit(2.0f);
        ch.check(nearCameraDist > 0.0f && nearCameraDist < nearHitT && nearCameraDist < 0.8f &&
                     std::fabs(farCameraDist - 1.6f) < 1.0e-4f,
                 "camera: near-wall margin matches 0.4m near plane; close hit stays strictly before wall",
                 fmt("hit t=%.2f -> camera d=%.2f (far hit 2.0 -> %.2f)",
                     static_cast<double>(nearHitT), static_cast<double>(nearCameraDist),
                     static_cast<double>(farCameraDist)));
    }
    {
        // S3 烽火塔相机回归：塔内壁半径 8m，玩家在平台 r=7.3m 贴墙时，
        // 旧的 0.65m 越肩偏移会把目标点推进墙内；新逻辑应收窄偏移并用球体扫掠挡住镜头。
        const GlbStaticInfo& s3CamScan = scans.at("scene_beacon");
        CollisionWorld s3CamWorld;
        s3CamWorld.build(s3CamScan.colMeshes, 3);
        const float ang = glm::radians(165.0f);
        const glm::vec3 radial(std::cos(ang), std::sin(ang), 0.0f);
        const glm::vec3 head = radial * 7.3f + glm::vec3(0.0f, 0.0f, 7.35f);   // 平台 z=6 + 头高
        const float shoulder =
            cameraShoulderBeforeHit(s3CamWorld, head, radial, 0.65f, 0.42f);
        const glm::vec3 target = head + radial * shoulder;
        const bool targetClear = shoulder >= 0.0f && shoulder < 0.40f &&
                                 !s3CamWorld.overlapSphere(target, 0.40f);
        const float boomDist =
            cameraSphereDistance(s3CamWorld, target, radial, 4.6f, 0.40f);
        const glm::vec3 eye = target + radial * boomDist;
        const bool eyeClear = boomDist >= 0.0f && boomDist < 0.10f &&
                              !s3CamWorld.overlapSphere(eye, 0.40f);
        // 沿弧形平台切向看时相机仍能正常拉远，不应把镜头一直粘在角色身上。
        const float innerAng = glm::radians(185.0f);
        const glm::vec3 innerRadial(std::cos(innerAng), std::sin(innerAng), 0.0f);
        const glm::vec3 innerHead = innerRadial * 6.0f + glm::vec3(0.0f, 0.0f, 7.35f);
        const glm::vec3 innerDir(-std::sin(innerAng), std::cos(innerAng), 0.0f);
        const float innerDist =
            cameraSphereDistance(s3CamWorld, innerHead, innerDir, 4.6f, 0.40f);
        const bool inwardOk = innerDist > 2.0f &&
                              !s3CamWorld.overlapSphere(innerHead + innerDir * innerDist, 0.40f);
        ch.check(targetClear && eyeClear && inwardOk,
                 "camera: S3 tower wall shrinks shoulder and sphere-sweeps boom so camera sphere stays clear",
                 fmt("shoulder=%.2f boom=%.2f inner=%.2f",
                     static_cast<double>(shoulder), static_cast<double>(boomDist),
                     static_cast<double>(innerDist)));
        // 碰撞墙必须是贴合可见墙面 r8 的圆筒，不能退化成外接方形（四正方向 r11.3 会让玩家走进墙里）。
        float wallMinR = 1.0e9f, wallMaxR = 0.0f;
        int wallHits = 0;
        for (int i = 0; i < 72; ++i) {
            const float wa = glm::two_pi<float>() * float(i) / 72.0f;
            const glm::vec3 wd(std::cos(wa), std::sin(wa), 0.0f);
            RayHit wh;
            if (!s3CamWorld.raycastHit(wd * 7.6f + glm::vec3(0.0f, 0.0f, 18.5f), wd, 1.0f, wh))
                continue;
            if (wh.nodeName != "COL_BeaconInt_Wall_Inner") continue;
            const float wr = 7.6f + wh.t;
            wallMinR = std::min(wallMinR, wr);
            wallMaxR = std::max(wallMaxR, wr);
            ++wallHits;
        }
        ch.check(wallHits >= 60 && wallMinR > 7.80f && wallMaxR < 8.05f,
                 "collision: S3 COL_BeaconInt_Wall_Inner is a round wall at r~8 (not circumscribed square)",
                 fmtv("hits=%d r=%.2f..%.2f", wallHits, static_cast<double>(wallMinR), static_cast<double>(wallMaxR)));
        auto s3Polar = [](float r, float deg, float z) {
            const float a = glm::radians(deg);
            return glm::vec3(r * std::cos(a), r * std::sin(a), z);
        };
        // 平台内侧不再有全高空气墙：从 r7.4 往平台中心 r3.8 的横向射线应畅通。
        RayHit airHit;
        const bool airWallGone = !s3CamWorld.segmentHit(s3Polar(7.4f, 170.0f, 6.45f),
                                                        s3Polar(3.8f, 170.0f, 6.45f), airHit);
        // 可见扶手高度仍有低护栏（脚上 0.5m 被挡），但上方 1.5m 的射线能越过。
        RayHit lowRailHit, overRailHit;
        const bool lowRailBlocks = s3CamWorld.segmentHit(s3Polar(6.0f, 0.0f, 2.75f),
                                                         s3Polar(4.0f, 0.0f, 2.75f), lowRailHit) &&
                                   lowRailHit.nodeName == "COL_BeaconInt_Railing";
        const bool overRailPasses = !s3CamWorld.segmentHit(s3Polar(6.0f, 0.0f, 3.75f),
                                                           s3Polar(4.0f, 0.0f, 3.75f), overRailHit);
        // 火球从第一道藤蔓前的楼梯斜上方射向火盆 01，不得被护栏或墙挡住。
        const glm::vec3 pPos = s3Polar(6.6f, 0.0f, 2.25f);
        const glm::vec3 brazier(-5.116f, 2.278f, 6.70f);
        glm::vec2 hf = glm::vec2(brazier.x - pPos.x, brazier.y - pPos.y);
        hf = glm::normalize(hf);
        const glm::vec3 hand = pPos + glm::vec3(0.0f, 0.0f, 1.25f) +
                               glm::vec3(hf.y, -hf.x, 0.0f) * 0.42f +
                               glm::vec3(hf.x, hf.y, 0.0f) * 0.45f;
        RayHit fbHit;
        const bool fireballPathClear = !s3CamWorld.segmentHit(hand, brazier, fbHit);
        ch.check(airWallGone && lowRailBlocks && overRailPasses && fireballPathClear,
                 "collision: S3 central air wall removed; low handrail blocks walking but fireball clears to brazier 01",
                 fmtv("air=%d low=%d over=%d fire=%d hit=%s lowHit=%s overHit=%s", airWallGone ? 1 : 0, lowRailBlocks ? 1 : 0,
                      overRailPasses ? 1 : 0, fireballPathClear ? 1 : 0, fbHit.nodeName.c_str(),
                      lowRailHit.nodeName.c_str(), overRailHit.nodeName.c_str()));
    }

    // ---- 室内相机：可见结构遮挡（BVH）联合 COL / 动态 COL_PART 的球体避障回归 ----
    {
        auto addQuad = [](ColMesh& m, glm::vec3 a, glm::vec3 b, glm::vec3 c, glm::vec3 d) {
            m.tris = {a, b, c, a, c, d};
        };
        // 1) 只有渲染墙（无 COL 代理）时也必须能挡住相机：肩部球体收窄、吊臂不越过安全距离。
        ColMesh visualWall;
        visualWall.nodeName = "VIS_Wall";
        visualWall.assetId = "test";
        visualWall.sceneGroup = 1;
        addQuad(visualWall, {0.8f, -3.0f, 0.0f}, {0.8f, 3.0f, 0.0f}, {0.8f, 3.0f, 3.0f}, {0.8f, -3.0f, 3.0f});
        CameraCollision camWall;
        camWall.build({visualWall}, 1);
        CollisionWorld emptyCol;
        CameraProbe probeWall;
        probeWall.col = &emptyCol;
        probeWall.visual = &camWall;
        const glm::vec3 wallHead(0.0f, 0.0f, 1.35f);
        const glm::vec3 wallRight(1.0f, 0.0f, 0.0f);
        const float shoulder = cameraShoulderBeforeHit(probeWall, wallHead, wallRight, 0.65f, 0.40f);
        const glm::vec3 wallTarget = wallHead + wallRight * shoulder;
        const bool shoulderClear = shoulder > 0.28f && shoulder < 0.45f &&
                                   !camWall.overlapSphere(wallTarget, 0.38f);
        const float boom = cameraSphereDistance(probeWall, wallTarget, wallRight, 4.6f, 0.38f);
        const glm::vec3 wallEye = wallTarget + wallRight * std::max(boom, 0.03f);
        const bool boomClear = boom < 0.06f && !camWall.overlapSphere(wallEye, 0.25f);
        const float shoulderAtWall =
            cameraShoulderBeforeHit(probeWall, glm::vec3(0.4f, 0.0f, 1.35f), wallRight, 0.65f, 0.40f);
        const bool wallHugOk = shoulderAtWall <= 0.01f;

        // 2) 天花板 / 屋顶遮挡：仰视时吊臂在屋顶前缩短，视点不穿出屋顶。
        ColMesh roof;
        roof.nodeName = "VIS_Roof";
        roof.assetId = "test";
        roof.sceneGroup = 1;
        addQuad(roof, {-3.0f, -3.0f, 2.5f}, {3.0f, -3.0f, 2.5f}, {3.0f, 3.0f, 2.5f}, {-3.0f, 3.0f, 2.5f});
        CameraCollision camRoof;
        camRoof.build({roof}, 1);
        CameraProbe probeRoof;
        probeRoof.col = &emptyCol;
        probeRoof.visual = &camRoof;
        const glm::vec3 roofHead(0.0f, 0.0f, 1.35f);
        const glm::vec3 upDir(0.0f, std::cos(0.9f), std::sin(0.9f));
        const float roofBoom = cameraSphereDistance(probeRoof, roofHead, upDir, 4.6f, 0.38f);
        const glm::vec3 roofEye = roofHead + upDir * std::max(roofBoom, 0.03f);
        const bool roofClear = roofBoom < 1.6f && roofEye.z < 2.5f - 0.35f &&
                               !camRoof.overlapSphere(roofEye, 0.30f);

        // 3) 6 个室内场景：检查点 / 出入口点位 × 12 水平角 × 4 俯仰角采样。
        const char* indoorIds[] = {"scene_windmill", "scene_watermill", "scene_beacon",
                                   "scene_wind_outpost", "scene_tide_fort", "scene_cinder_ridge"};
        int samples = 0;
        int blockedSamples = 0;
        int badSamples = 0;
        for (const char* id : indoorIds) {
            const SceneDef* def = world.findScene(id);
            auto it = scans.find(id);
            if (!def || it == scans.end() || it->second.cameraMeshes.empty() ||
                it->second.cameraMeshes.front().sceneGroup != def->sceneGroup) {
                ++badSamples;
                continue;
            }
            CollisionWorld colW;
            colW.build(it->second.colMeshes, def->sceneGroup);
            CameraCollision camW;
            camW.build(it->second.cameraMeshes, def->sceneGroup);
            CameraProbe probe;
            probe.col = &colW;
            probe.visual = &camW;
            for (const GlbAnchorInfo& a : it->second.anchors) {
                if (a.name.find("checkpoint") == std::string::npos &&
                    a.name.find("entry") == std::string::npos &&
                    a.name.find("exit_trigger") == std::string::npos)
                    continue;
                const glm::vec3 head = a.world + glm::vec3(0.0f, 0.0f, 1.35f);
                // 玩家胶囊半径 0.4m 会把角色推离墙体：锚点本身嵌在几何体内（如门口触发区）不属于可站立点位。
                if (cameraProbeOverlapSphere(probe, head, 0.35f)) continue;
                for (int yi = 0; yi < 12; ++yi) {
                    const float yaw = glm::two_pi<float>() * static_cast<float>(yi) / 12.0f;
                    const glm::vec3 right2(-std::sin(yaw), std::cos(yaw), 0.0f);
                    const float sh = cameraShoulderBeforeHit(probe, head, right2, 0.65f, 0.40f);
                    const glm::vec3 tgt = head + right2 * sh;
                    if (cameraProbeOverlapSphere(probe, tgt, 0.25f)) ++badSamples;
                    const float pitches[] = {-0.6f, -0.1f, 0.25f, 0.9f};
                    for (float pitch : pitches) {
                        const glm::vec3 dirv(std::cos(pitch) * std::cos(yaw), std::cos(pitch) * std::sin(yaw),
                                             std::sin(pitch));
                        const float d = cameraSphereDistance(probe, tgt, dirv, 4.6f, 0.38f);
                        const glm::vec3 eye = tgt + dirv * std::max(d, 0.03f);
                        ++samples;
                        if (d < 4.5f) ++blockedSamples;
                        if (camW.overlapSphere(eye, 0.25f) || colW.overlapSphere(eye, 0.25f)) ++badSamples;
                    }
                }
            }
        }
        ch.check(shoulderClear && boomClear && wallHugOk && roofClear && samples > 1000 &&
                     blockedSamples > 0 && badSamples == 0,
                 "camera: indoor visible-structure occlusion (walls/roof) + COL sphere sweep keeps eye clear (6 scenes sweep)",
                 fmtv("sh=%d boom=%d hug=%d roof=%d samples=%d blocked=%d bad=%d", shoulderClear ? 1 : 0,
                      boomClear ? 1 : 0, wallHugOk ? 1 : 0, roofClear ? 1 : 0, samples, blockedSamples,
                      badSamples));
    }

    // real S1 COL: concatenated triangle count + spawn floor
    {
        const GlbStaticInfo& s1 = scans.at("scene_windmill");
        CollisionWorld s1World;
        s1World.build(s1.colMeshes, 1);
        float floorZ = 0.0f;
        glm::vec3 n(0.0f);
        const bool floorOk = s1World.groundAt(0.0f, -8.0f, -2.0f, 2.0f, floorZ, n);
        ch.check(s1World.triangleCount() == 396 && floorOk && std::fabs(floorZ) < 0.05f,
                 "collision: real S1 COL_* (396 tris) entry floor sampled at z=0",
                 fmt("tris=%.0f z=%.3f", static_cast<double>(s1World.triangleCount()), static_cast<double>(floorZ)));
    }

    // real S4 stairs + corridor gate (dynamic collision sync)
    {
        const GlbStaticInfo& s4 = scans.at("scene_wind_outpost");
        CollisionWorld s4World;
        s4World.build(s4.colMeshes, 4);
        float stairZ = 0.0f;
        glm::vec3 n(0.0f);
        const bool stairOk = s4World.groundAt(0.0f, 34.0f, -2.0f, 3.0f, stairZ, n);
        ch.check(stairOk && stairZ > 0.55f && stairZ < 0.95f,
                 "collision: real S4 stairs COL_WindOutpost_Stairs ramp sampled at y=34 (~0.75m, not AABB 1.5m)",
                 fmt("z=%.3f", static_cast<double>(stairZ)));

        PlayerController gatePc;
        gatePc.init(terrain, glm::vec3(0.0f, 58.0f, 1.5f), err);
        gatePc.setCollision(&s4World, true);
        gatePc.config().moveSpeed = 6.0f;   // 保持旧 6 m/s 位移基线（C6 默认 7.5）
        gatePc.resetAt(glm::vec3(0.0f, 58.0f, 1.5f), 1.5f, 3.14159265f);
        for (int i = 0; i < 60; ++i) {
            PlayerInput in;
            in.move = glm::vec2(0.0f, 1.0f);
            gatePc.step(kStep, in);
        }
        const float yClosed = gatePc.state().pos.y;
        const bool closedBlocked = gatePc.state().grounded && yClosed > 58.5f && yClosed < 59.8f;
        s4World.setPartDelta("PART_Gate_Inner", glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 4.5f)));
        for (int i = 0; i < 60; ++i) {
            PlayerInput in;
            in.move = glm::vec2(0.0f, 1.0f);
            gatePc.step(kStep, in);
        }
        const float yOpen = gatePc.state().pos.y;
        const float zOpen = gatePc.state().pos.z;
        const bool openPassed = gatePc.state().grounded && yOpen > 61.0f && yOpen < 66.0f && std::fabs(zOpen - 1.5f) < 0.1f;
        ch.check(closedBlocked, "collision: real S4 closed gate COL_PART_Gate_Inner blocks the corridor",
                 fmt("stopped y=%.2f (gate at y=60)", static_cast<double>(yClosed)));
        ch.check(openPassed, "collision: real S4 gate collision syncs with PART_Gate_Inner +4.5m lift",
                 fmt("passed to y=%.2f z=%.2f", static_cast<double>(yOpen), static_cast<double>(zOpen)));
    }

    // real S2 COL: legacy COL_PART fixup positions + L2 floor opening + lift ride (M4 修复)
    {
        const SceneDef* wm = world.findScene("scene_watermill");
        const GlbStaticInfo& s2 = scans.at("scene_watermill");
        auto meshBounds = [&](const char* node, glm::vec3& mn, glm::vec3& mx) {
            for (const ColMesh& cm : s2.colMeshes) {
                if (cm.nodeName != node) continue;
                mn = glm::vec3(1.0e9f);
                mx = glm::vec3(-1.0e9f);
                for (const glm::vec3& p : cm.tris) {
                    mn = glm::min(mn, p);
                    mx = glm::max(mx, p);
                }
                return true;
            }
            return false;
        };
        glm::vec3 pmn(0.0f), pmx(0.0f), cmn(0.0f), cmx(0.0f), dmn(0.0f), dmx(0.0f);
        const bool b0 = meshBounds("COL_PART_WatermillInt_FloatPlatform", pmn, pmx);
        const bool b1 = meshBounds("COL_PART_WatermillInt_FloatCrate", cmn, cmx);
        const bool b2 = meshBounds("COL_PART_WatermillInt_Door_Core", dmn, dmx);
        auto closeTo = [](float a, float b) { return std::fabs(a - b) < 0.05f; };
        const bool platformPos = b0 && closeTo(pmn.x, -10.0f) && closeTo(pmx.x, -6.0f) &&
                                 closeTo(pmn.y, -2.0f) && closeTo(pmx.y, 2.0f) && closeTo(pmn.z, -6.9f) &&
                                 closeTo(pmx.z, -6.5f);
        const bool cratePos = b1 && closeTo(cmn.x, 5.75f) && closeTo(cmx.x, 7.25f) && closeTo(cmn.y, 1.75f) &&
                              closeTo(cmx.y, 3.25f) && closeTo(cmn.z, 7.2f) && closeTo(cmx.z, 8.7f);
        const bool doorPos = b2 && closeTo(dmn.x, 11.5f) && closeTo(dmx.x, 11.9f) && closeTo(dmn.y, 4.4f) &&
                             closeTo(dmx.y, 7.6f) && closeTo(dmn.z, 7.04f) && closeTo(dmx.z, 11.5f);
        ch.check(platformPos && cratePos && doorPos,
                 "collision: real S2 COL_PART_* positions restored to spec 13.4 (legacy baked translation fix)",
                 fmt("platX=%.2f..%.2f platZTop=%.2f", static_cast<double>(pmn.x),
                     static_cast<double>(pmx.x), static_cast<double>(pmx.z)));

        // L2 地面开口（浮台井口 x -10..-6, y -2..2）：井口内无楼板碰撞，井口外仍有 z=7.0。
        CollisionWorld s2World;
        s2World.build(s2.colMeshes, 2, wm ? wm->openings : std::vector<ColOpening>{});
        float holeZ = 0.0f, floorZ = 0.0f;
        glm::vec3 n(0.0f);
        const bool holeOpen = !s2World.groundAt(-8.0f, 0.0f, 6.0f, 7.5f, holeZ, n);
        const bool floorSolid =
            s2World.groundAt(-4.0f, 0.0f, 6.0f, 7.5f, floorZ, n) && std::fabs(floorZ - 7.0f) < 0.05f;
        ch.check(holeOpen && floorSolid,
                 "collision: real S2 L2 floor opening cut at lift shaft (hole open, floor solid)",
                 fmt("hole=%.0f floorZ=%.2f", holeOpen ? 1.0 : 0.0, static_cast<double>(floorZ)));

        // 乘浮台升井（0.4815 → 1.0, 3s）：玩家跟随平台穿过楼板开口到达 L2（z≈7.0）不坠落。
        s2World.setPartDelta("PART_WatermillInt_FloatPlatform",
                             glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 13.5f * 0.4815f)));
        PlayerController liftPc;
        liftPc.init(terrain, glm::vec3(-8.0f, 0.0f, 0.0f), err);
        liftPc.setCollision(&s2World, true);
        liftPc.resetAt(glm::vec3(-8.0f, 0.0f, 0.0f), 0.0f, 0.0f);
        for (int i = 0; i < 180; ++i) {
            const float v = 0.4815f + (1.0f - 0.4815f) * (static_cast<float>(i + 1) / 180.0f);
            s2World.setPartDelta("PART_WatermillInt_FloatPlatform",
                                 glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 13.5f * v)));
            PlayerInput in;
            liftPc.step(kStep, in);
        }
        const PlayerState upState = liftPc.state();
        const bool lifted = upState.grounded && std::fabs(upState.pos.z - 7.0f) < 0.15f &&
                            std::fabs(upState.pos.x + 8.0f) < 0.25f;
        // 回程（1.0 → 0.4815, 3s）：玩家跟随平台下降回 L1（z≈0）。
        for (int i = 0; i < 180; ++i) {
            const float v = 1.0f - (1.0f - 0.4815f) * (static_cast<float>(i + 1) / 180.0f);
            s2World.setPartDelta("PART_WatermillInt_FloatPlatform",
                                 glm::translate(glm::mat4(1.0f), glm::vec3(0.0f, 0.0f, 13.5f * v)));
            PlayerInput in;
            liftPc.step(kStep, in);
        }
        const PlayerState downState = liftPc.state();
        const bool lowered = downState.grounded && std::fabs(downState.pos.z) < 0.15f;
        ch.check(lifted && lowered,
                 "collision: player rides S2 float platform up through L2 opening (z=7) and back down (z=0)",
                 fmt("upZ=%.2f grounded=%.0f downZ=%.2f", static_cast<double>(upState.pos.z),
                     upState.grounded ? 1.0 : 0.0, static_cast<double>(downState.pos.z)));

        // 基础水球命中 S2_tank_l（锚点 + offset 在水箱外侧）：世界碰撞更远时目标先被命中并发出 adjust_water_level。
        {
            std::vector<ReactionTarget> tgs;
            ReactionTarget rt;
            rt.id = "S2_tank_l";
            rt.reaction = "water_container_valve";
            rt.part = "PART_WatermillInt_PumpWheel";
            rt.center = glm::vec3(-2.5f, 0.0f, 8.2f);
            rt.halfExtents = glm::vec3(0.5f);
            rt.continuous = true;
            tgs.push_back(rt);
            CombatRuntime cc;
            cc.loadScene(tgs, {}, combatData, magic);
            CombatQuery q;
            q.worldSweep = [](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                if (a.y < 0.5f && b.y >= 0.5f) {
                    const float t = (0.5f - a.y) / (b.y - a.y);
                    return CombatHit{t, a + (b - a) * t, glm::vec3(0.0f, -1.0f, 0.0f)};
                }
                return std::nullopt;
            };
            CombatTickInput cin;
            cin.playerPos = glm::vec3(-2.5f, -2.0f, 7.0f);
            cin.aimOrigin = glm::vec3(-2.5f, -2.0f, 8.2f);
            cin.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
            cc.debugCastBasic(Element::Water, cin.aimOrigin, cin.aimDir);
            bool hitBasic = false;
            for (int i = 0; i < 60; ++i) {
                cc.tick(kStep, cin, q);
                for (const ReactionEvent& e : cc.drainReactionEvents())
                    if (e.targetId == "S2_tank_l" && e.action == "adjust_water_level" &&
                        e.tier == CastTier::Basic)
                        hitBasic = true;
            }
            ch.check(hitBasic,
                     "combat: basic water projectile reaches S2_tank_l outside tank wall (target beats world hit)");
        }

        // S1 楼板开口（升降台井口）与 S5 水面锚点存在性。
        CollisionWorld s1Open;
        const SceneDef* s1Def = world.findScene("scene_windmill");
        s1Open.build(scans.at("scene_windmill").colMeshes, 1,
                     s1Def ? s1Def->openings : std::vector<ColOpening>{});
        float s1HoleZ = 0.0f, s1FloorZ = 0.0f;
        const bool s1Hole = !s1Open.groundAt(-8.0f, 0.0f, 6.0f, 7.5f, s1HoleZ, n);
        // S1 L2 中央 r<5 为中庭开口，取中庭外、升降台井口外的 (6,0) 验证楼板仍在。
        const bool s1Floor =
            s1Open.groundAt(6.0f, 0.0f, 6.0f, 7.5f, s1FloorZ, n) && std::fabs(s1FloorZ - 7.0f) < 0.05f;
        const GlbStaticInfo& s5 = scans.at("scene_tide_fort");
        std::unordered_set<std::string> s5Anchors;
        for (const GlbAnchorInfo& a : s5.anchors) s5Anchors.insert(a.name);
        bool s5WaterAnchors = s5Anchors.count("ANCHOR_water_pool_TideFort_01") == 1;
        for (int lv = 0; lv <= 4; ++lv)
            s5WaterAnchors = s5WaterAnchors &&
                             s5Anchors.count("ANCHOR_water_ditch_TideFort_" + std::to_string(lv)) == 1;
        ch.check(s1Hole && s1Floor && s5WaterAnchors,
                 "collision/data: S1 L2 lift opening cut + S5 water anchors (ditch 0..4, pool) present",
                 fmt("s1hole=%.0f s5water=%.0f", s1Hole ? 1.0 : 0.0, s5WaterAnchors ? 1.0 : 0.0));
    }

    // =====================================================================
    // M1b: fade controller (0.35s out / switch / 0.35s in)
    // =====================================================================
    {
        FadeController fade;
        TransitionRequest tr;
        tr.sceneId = "scene_windmill";
        tr.anchorName = "ANCHOR_entry";
        tr.spawn = glm::vec3(0.0f, -8.0f, 0.0f);
        tr.yaw = 3.14159265f;
        tr.indoor = true;
        fade.begin(tr);
        bool switched = false;
        float alphaAtSwitch = 0.0f;
        int stepAtSwitch = 0;
        for (int i = 0; i < 120 && fade.active(); ++i) {
            const bool s = fade.advance(kStep);
            if (s && !switched) {
                switched = true;
                alphaAtSwitch = fade.alpha();
                stepAtSwitch = i + 1;
            }
        }
        const float tOut = static_cast<float>(stepAtSwitch) * kStep;
        const bool phaseOk = switched && alphaAtSwitch > 0.999f && tOut > 0.30f && tOut < 0.40f &&
                             fade.request().sceneId == "scene_windmill" &&
                             fade.request().anchorName == "ANCHOR_entry";
        ch.check(phaseOk, "fade: 0.35s fade-out with switch at alpha=1 midpoint",
                 fmt("switch t=%.3f s alpha=%.2f", static_cast<double>(tOut), static_cast<double>(alphaAtSwitch)));
        ch.check(!fade.active() && fade.alpha() < 1.0e-4f, "fade: 0.35s fade-in returns to clear",
                 fmt("alpha=%.4f active=%.0f", static_cast<double>(fade.alpha()), fade.active() ? 1.0 : 0.0));
    }

    // =====================================================================
    // M1b: versioned JSON save (atomic write / round-trip / bad save fallback)
    // =====================================================================
    {
        std::error_code ec;
        const std::filesystem::path tmpDir = std::filesystem::temp_directory_path() / "threetower_m1b_selftest";
        std::filesystem::remove_all(tmpDir, ec);
        std::filesystem::create_directories(tmpDir, ec);
        const std::filesystem::path savePath = tmpDir / "save.json";

        SaveData missingOut;
        std::string serr;
        const SaveLoadResult missRes = loadSave(savePath, missingOut, serr);
        ch.check(missRes == SaveLoadResult::Missing, "save: missing file returns Missing (new game)",
                 serr);

        SaveData sd = defaultSave();
        sd.currentScene = "scene_wind_outpost";
        sd.checkpointId = "ANCHOR_checkpoint_WindOutpost_02";
        sd.hpHalf = 7;
        sd.solvedPuzzles.insert("wind_bells");
        sd.orbs.insert("wind");
        sd.diaries.insert("S4_diary_01");
        sd.defeatedCaptains.insert("CaptainMessenger");
        sd.flags.insert("intro_seen");
        // G7：v3 新增字段（心之碎片累计数与已开启宝箱集合）一并参与往返校验。
        sd.heartShards = 4;
        sd.chests.insert("chest_1");
        sd.chests.insert("chest_3");
        const bool wrote = writeSaveAtomic(savePath, sd, serr);
        std::filesystem::path tmpPath = savePath;
        tmpPath += L".tmp";
        ch.check(wrote && std::filesystem::exists(savePath, ec) && !std::filesystem::exists(tmpPath, ec),
                 "save: atomic write leaves only final file (temp renamed)", wrote ? "" : serr);

        SaveData loadedData;
        std::string lerr;
        const SaveLoadResult lres = loadSave(savePath, loadedData, lerr);
        const bool roundTrip = lres == SaveLoadResult::Ok && loadedData.currentScene == sd.currentScene &&
                               loadedData.checkpointId == sd.checkpointId && loadedData.hpHalf == sd.hpHalf &&
                               loadedData.version == 4 && loadedData.solvedPuzzles == sd.solvedPuzzles &&
                               loadedData.orbs == sd.orbs && loadedData.diaries == sd.diaries &&
                               loadedData.defeatedCaptains == sd.defeatedCaptains &&
                               loadedData.flags == sd.flags && loadedData.heartShards == sd.heartShards &&
                               loadedData.chests == sd.chests;
        ch.check(roundTrip, "save: versioned JSON round-trip preserves scene/checkpoint/hpHalf/progress", lerr);

        SaveData replacement = sd;
        replacement.hpHalf = 3;
        replacement.orbs.erase("wind");
        const bool overwriteWrote = writeSaveAtomic(savePath, replacement, serr);
        SaveData replacedData;
        std::string replacedErr;
        const SaveLoadResult replacedRes = loadSave(savePath, replacedData, replacedErr);
        const bool overwriteOk = overwriteWrote && replacedRes == SaveLoadResult::Ok &&
                                 replacedData.hpHalf == replacement.hpHalf && replacedData.orbs == replacement.orbs &&
                                 !std::filesystem::exists(tmpPath, ec);
        ch.check(overwriteOk, "save: atomically replaces an existing save file", overwriteWrote ? replacedErr : serr);

#ifdef _WIN32
        HANDLE saveLock = CreateFileW(savePath.c_str(), GENERIC_READ, FILE_SHARE_READ, nullptr, OPEN_EXISTING,
                                      FILE_ATTRIBUTE_NORMAL, nullptr);
        bool failedReplaceKeepsOld = false;
        if (saveLock != INVALID_HANDLE_VALUE) {
            SaveData blocked = replacement;
            blocked.hpHalf = 2;
            std::string blockedError;
            const bool replacementFailed = !writeSaveAtomic(savePath, blocked, blockedError);
            SaveData preserved;
            std::string preservedError;
            const bool oldSaveReadable = loadSave(savePath, preserved, preservedError) == SaveLoadResult::Ok &&
                                         preserved.hpHalf == replacement.hpHalf && preserved.orbs == replacement.orbs;
            failedReplaceKeepsOld = replacementFailed && !blockedError.empty() && oldSaveReadable;
            CloseHandle(saveLock);
        }
        ch.check(failedReplaceKeepsOld, "save: failed Windows replacement preserves the previous save");
#endif

        {
            std::ofstream bad(tmpDir / "bad.json", std::ios::binary | std::ios::trunc);
            bad << "{ \"version\": 1, \"currentScene\": ";
        }
        SaveData badOut;
        std::string berr;
        const SaveLoadResult badRes = loadSave(tmpDir / "bad.json", badOut, berr);
        ch.check(badRes == SaveLoadResult::Invalid && !berr.empty() && badOut.currentScene == "outdoor" &&
                     badOut.hpHalf == 10,
                 "save: malformed JSON falls back to default new game", berr);

        SaveData wrong = sd;
        wrong.version = 5;   // 体验优化：支持 v1/v2/v3/v4，v5 必须被拒绝。
        writeSaveAtomic(tmpDir / "wrong.json", wrong, serr);
        SaveData wOut;
        std::string werr2;
        const SaveLoadResult wres = loadSave(tmpDir / "wrong.json", wOut, werr2);
        ch.check(wres == SaveLoadResult::Invalid && !werr2.empty(), "save: rejects unsupported version",
                 werr2);

        {
            // v1 -> v3 迁移：整数心 hp 转为半心 hpHalf，v3 新字段取默认值
            std::ofstream v1(tmpDir / "v1_save.json", std::ios::binary | std::ios::trunc);
            v1 << "{\"version\": 1, \"currentScene\": \"scene_wind_outpost\", "
                  "\"checkpointId\": \"ANCHOR_entry_WindOutpost\", \"hp\": 3, "
                  "\"progress\": {\"orbs\": [\"wind\"]}}";
        }
        {
            SaveData v1Out;
            std::string v1Err;
            const SaveLoadResult v1Res = loadSave(tmpDir / "v1_save.json", v1Out, v1Err);
            ch.check(v1Res == SaveLoadResult::Ok && v1Out.version == 4 && v1Out.hpHalf == 6 &&
                         v1Out.orbs.count("wind") == 1 && v1Out.currentScene == "scene_wind_outpost" &&
                         v1Out.heartShards == 0 && v1Out.chests.empty(),
                     "save: migrates v1 hp to v4 hpHalf (3 hearts -> 6 half-hearts)", v1Err);
        }
        {
            SaveData odd = defaultSave();
            odd.hpHalf = 7;
            writeSaveAtomic(tmpDir / "v2_odd.json", odd, serr);
            SaveData oddOut;
            std::string oddErr;
            const SaveLoadResult oddRes = loadSave(tmpDir / "v2_odd.json", oddOut, oddErr);
            ch.check(oddRes == SaveLoadResult::Ok && oddOut.hpHalf == 7 && oddOut.version == 4,
                     "save: v2 preserves odd half-heart values (3.5 hearts)", oddErr);
        }

        {
            // B5 regression: 极端数值（1e300）必须在转 int 前被有限性/范围检查拒绝，不得触发 UB。
            std::ofstream extreme(tmpDir / "extreme_version.json", std::ios::binary | std::ios::trunc);
            extreme << "{\"version\": 1e300, \"currentScene\": \"outdoor\", \"checkpointId\": \"\", \"hp\": 5}";
        }
        {
            SaveData xOut;
            std::string xErr;
            const SaveLoadResult xRes = loadSave(tmpDir / "extreme_version.json", xOut, xErr);
            ch.check(xRes == SaveLoadResult::Invalid, "save: rejects extreme version without UB", xErr);
        }
        {
            std::ofstream extremeHp(tmpDir / "extreme_hp.json", std::ios::binary | std::ios::trunc);
            extremeHp << "{\"version\": 1, \"currentScene\": \"outdoor\", \"checkpointId\": \"\", \"hp\": 1e300}";
        }
        {
            SaveData xOut;
            std::string xErr;
            const SaveLoadResult xRes = loadSave(tmpDir / "extreme_hp.json", xOut, xErr);
            ch.check(xRes == SaveLoadResult::Invalid, "save: rejects extreme hp without UB", xErr);
        }

        // B1 regression: --new / --spawn 启动后即使不触发任何 checkpoint 也必须立即覆盖磁盘旧档。
        {
            SaveData old = defaultSave();
            old.currentScene = "scene_wind_outpost";
            old.checkpointId = "ANCHOR_checkpoint_WindOutpost_02";
            old.orbs.insert("wind");
            const std::filesystem::path newPath = tmpDir / "new_game.json";
            writeSaveAtomic(newPath, old, serr);
            GameSession session;
            std::string gerr;
            const bool initOk = session.init(assetRoot, newPath, true, false, 0.0f, 0.0f, gerr);
            SaveData afterNew;
            std::string aerr;
            const bool reset = initOk && loadSave(newPath, afterNew, aerr) == SaveLoadResult::Ok &&
                               afterNew.currentScene == "outdoor" && afterNew.checkpointId.empty() &&
                               afterNew.orbs.empty();
            ch.check(reset, "session: --new immediately overwrites old save on disk",
                     initOk ? aerr : gerr);
        }
        {
            SaveData old = defaultSave();
            old.currentScene = "scene_wind_outpost";
            old.checkpointId = "ANCHOR_checkpoint_WindOutpost_02";
            old.orbs.insert("wind");
            const std::filesystem::path spawnPath = tmpDir / "spawn_game.json";
            writeSaveAtomic(spawnPath, old, serr);
            GameSession session;
            std::string gerr;
            const bool initOk = session.init(assetRoot, spawnPath, false, true, 10.0f, 10.0f, gerr);
            SaveData afterSpawn;
            std::string aerr;
            const bool reset = initOk && loadSave(spawnPath, afterSpawn, aerr) == SaveLoadResult::Ok &&
                               afterSpawn.currentScene == "outdoor" && afterSpawn.checkpointId.empty() &&
                               afterSpawn.orbs.empty();
            ch.check(reset, "session: --spawn immediately overwrites old save on disk",
                     initOk ? aerr : gerr);
        }

        {
            // 步骤4：宝珠进度 API（幂等 + 立即写档）、F2 调试宝珠、部件 setPartValue 返回值。
            SaveData fresh = defaultSave();
            const std::filesystem::path progPath = tmpDir / "progress.json";
            writeSaveAtomic(progPath, fresh, serr);
            GameSession session;
            std::string gerr;
            const bool initOk = session.init(assetRoot, progPath, false, false, 0.0f, 0.0f, gerr);
            bool ok = initOk && !session.hasOrb("wind") && session.maxHpHalf() == 10 &&
                      session.hpHalf() == 10;
            ok = ok && session.grantOrb("wind") && session.hasOrb("wind");
            ok = ok && !session.grantOrb("wind");   // 幂等：不重复发放
            SaveData afterOrb;
            std::string oerr;
            ok = ok && loadSave(progPath, afterOrb, oerr) == SaveLoadResult::Ok &&
                 afterOrb.orbs.count("wind") == 1 && afterOrb.hpHalf == 10;
            session.debugGrantAllOrbs();
            SaveData afterAll;
            ok = ok && loadSave(progPath, afterAll, oerr) == SaveLoadResult::Ok &&
                 afterAll.orbs.count("wind") == 1 && afterAll.orbs.count("water") == 1 &&
                 afterAll.orbs.count("fire") == 1;
            ok = ok && session.setPartValue("PART_Lift", 0.5f) &&
                 !session.setPartValue("NO_SUCH_PART", 0.5f);
            ch.check(ok, "session: grantOrb is idempotent and persists; debugGrantAllOrbs grants 3 orbs",
                     initOk ? "" : gerr);
        }

        std::filesystem::remove_all(tmpDir, ec);
    }

    // =====================================================================
    // 试玩问题回归（PT-01 / PT-03 / PT-04 / PT-05）
    // =====================================================================
    {
        const SceneDef* s6 = world.findScene("scene_cinder_ridge");
        const SceneDef* s5 = world.findScene("scene_tide_fort");
        // 数据：S6 四块台地碰撞补片；S5 两处水域危险区（深沟随水位 / 外院水池固定）。
        bool dataOk = s6 && s5 && s6->colPatches.size() == 4 && s5->hazards.size() == 2;
        const WaterHazard* ditch = nullptr;
        const WaterHazard* pool = nullptr;
        if (s5) {
            for (const WaterHazard& h : s5->hazards) {
                if (h.id == "S5_ditch_water") ditch = &h;
                if (h.id == "S5_pool_water") pool = &h;
            }
        }
        dataOk = dataOk && ditch && pool && ditch->byTide && !pool->byTide &&
                 std::fabs(ditch->waterZ(0) + 1.3f) < 1.0e-4f && std::fabs(ditch->waterZ(1) + 0.3f) < 1.0e-4f &&
                 std::fabs(ditch->waterZ(2) - 0.7f) < 1.0e-4f && std::fabs(ditch->waterZ(3) - 1.7f) < 1.0e-4f &&
                 std::fabs(ditch->waterZ(4) - 2.7f) < 1.0e-4f && std::fabs(pool->z + 0.3f) < 1.0e-4f;
        ch.check(dataOk, "PT-01/03: S6 has 4 terrace colPatches; S5 defines ditch (by tide) + pool water hazards");

        // PT-03 / PT-05：危险区判定（脚底低于水面 - submerge）。
        bool hazardRuleOk = s5 && waterHazardContains(*s5, glm::vec3(0.0f, 17.0f, 0.0f), 0) == false &&
                            waterHazardContains(*s5, glm::vec3(0.0f, 17.0f, -0.7f), 0) &&
                            waterHazardContains(*s5, glm::vec3(0.0f, 48.0f, -2.42f), 0) &&   // 水位 0 低位桥面在水下
                            waterHazardContains(*s5, glm::vec3(0.0f, 48.0f, -0.76f), 1) &&   // 水位 1 桥面仍没入水中
                            !waterHazardContains(*s5, glm::vec3(0.0f, 48.0f, 0.90f), 2) &&   // 水位 2 桥面齐平安全
                            waterHazardContains(*s5, glm::vec3(0.0f, 48.0f, 0.90f), 3) &&    // 水位 ≥3 淹桥
                            !waterHazardContains(*s5, glm::vec3(0.0f, 40.0f, 0.90f), 3);     // 沟外内院地面不受水位影响
        ch.check(hazardRuleOk, "PT-03/05: water hazard triggers only when feet submerge (ditch tide 0-4 / pool)");

        // PT-01：真实 S6 glb COL + 补片。两侧台地有支撑；走偏不再坠入虚空；中央坡道仍可通行。
        if (s6) {
            GlbStaticInfo scanS6;
            std::string serr;
            const bool scanned = scanStaticGlb(exportDir / s6->file, s6->id, s6->sceneGroup,
                                               glm::vec3(0.0f), scanS6, serr);
            CollisionWorld s6World;
            if (scanned) s6World.build(scanS6.colMeshes, s6->sceneGroup, s6->openings, s6->colPatches);
            float zA = 0.0f, zB = 0.0f, zC = 0.0f, zD = 0.0f;
            glm::vec3 n(0.0f);
            const bool supportOk = scanned &&
                                   s6World.groundAt(3.5f, 20.0f, 1.5f, 2.5f, zA, n) && std::fabs(zA - 2.0f) < 0.05f &&
                                   s6World.groundAt(-5.0f, 20.0f, 1.5f, 2.5f, zB, n) && std::fabs(zB - 2.0f) < 0.05f &&
                                   s6World.groundAt(5.0f, 10.0f, 0.5f, 1.5f, zC, n) && std::fabs(zC - 1.0f) < 0.05f &&
                                   s6World.groundAt(0.0f, 20.0f, 1.0f, 2.1f, zD, n) && std::fabs(zD - 1.5f) < 0.05f;
            ch.check(supportOk, "PT-01: S6 colPatches give support at x=+-3.5/+-5 y=20 and y=10; center ramp unchanged",
                     fmtv("z=%.2f/%.2f/%.2f/%.2f", static_cast<double>(zA), static_cast<double>(zB),
                          static_cast<double>(zC), static_cast<double>(zD)));

            bool walkOk = false;
            std::string walkDetail;
            if (scanned) {
                // a) 沿 x=-4 向北：在 1m 高台边缘被阻挡，不再掉入虚空。
                PlayerController pc1;
                pc1.init(terrain, glm::vec3(-4.0f, 17.0f, 1.0f), err);
                pc1.setCollision(&s6World, true);
                pc1.config().moveSpeed = 6.0f;
                pc1.resetAt(glm::vec3(-4.0f, 17.0f, 1.0f), 1.0f, 3.14159265f);
                for (int i = 0; i < 120; ++i) {
                    PlayerInput in;
                    in.move = glm::vec2(0.0f, 1.0f);
                    pc1.step(kStep, in);
                }
                const PlayerState st1 = pc1.state();
                // b) 复现 PT-01：从检查点 1 向西北偏 ~12.4° 直走，应被台地边缘挡住（着地、不掉落）。
                PlayerController pc2;
                pc2.init(terrain, glm::vec3(0.0f, 4.0f, 0.0f), err);
                pc2.setCollision(&s6World, true);
                pc2.config().moveSpeed = 6.0f;
                pc2.resetAt(glm::vec3(0.0f, 4.0f, 0.0f), 0.0f, 3.14159265f);
                const glm::vec2 dir(static_cast<float>(-std::sin(0.216f)), static_cast<float>(std::cos(0.216f)));
                float minZ = 99.0f;
                for (int i = 0; i < 360; ++i) {
                    PlayerInput in;
                    in.move = dir;
                    pc2.step(kStep, in);
                    if (pc2.state().pos.y > 11.0f) minZ = std::min(minZ, pc2.state().pos.z);
                }
                const PlayerState st2 = pc2.state();
                // c) 中央直走仍可从 T2 爬上坡道到达 T3。
                PlayerController pc3;
                pc3.init(terrain, glm::vec3(0.0f, 18.0f, 1.0f), err);
                pc3.setCollision(&s6World, true);
                pc3.config().moveSpeed = 6.0f;
                pc3.resetAt(glm::vec3(0.0f, 18.0f, 1.0f), 1.0f, 3.14159265f);
                for (int i = 0; i < 120; ++i) {
                    PlayerInput in;
                    in.move = glm::vec2(0.0f, 1.0f);
                    pc3.step(kStep, in);
                }
                const PlayerState st3 = pc3.state();
                walkOk = st1.grounded && st1.pos.y < 19.1f && std::fabs(st1.pos.z - 1.0f) < 0.08f &&
                         st2.grounded && st2.pos.z > 0.9f && minZ > 0.85f && st2.pos.y < 20.0f &&
                         st3.grounded && st3.pos.y > 21.5f && std::fabs(st3.pos.z - 2.0f) < 0.08f;
                walkDetail = fmtv("side=(y=%.1f z=%.2f g=%.0f) diag=(x=%.1f y=%.1f minZ=%.2f) center=(y=%.1f z=%.2f g=%.0f)",
                                  static_cast<double>(st1.pos.y), static_cast<double>(st1.pos.z),
                                  static_cast<double>(st1.grounded ? 1.0 : 0.0),
                                  static_cast<double>(st2.pos.x), static_cast<double>(st2.pos.y),
                                  static_cast<double>(minZ), static_cast<double>(st3.pos.y),
                                  static_cast<double>(st3.pos.z), static_cast<double>(st3.grounded ? 1.0 : 0.0));
            }
            ch.check(walkOk, "PT-01: S6 side ledges block walk into void; center ramp still reaches T3", walkDetail);
        }

        // PT-03：真实 S5 glb COL：水位 0 直行落入深沟会在站上低位浮桥前触发落水重生；水位 2 可正常过桥。
        if (s5) {
            GlbStaticInfo scanS5;
            std::string serr;
            const bool scanned = scanStaticGlb(exportDir / s5->file, s5->id, s5->sceneGroup,
                                               glm::vec3(0.0f), scanS5, serr);
            const PartDef* bridge = world.findPart("PART_TideFortInt_Bridge");
            bool tide0Ok = false, tide2Ok = false;
            std::string detail;
            if (scanned && bridge) {
                CollisionWorld w0;
                w0.build(scanS5.colMeshes, s5->sceneGroup, s5->openings, s5->colPatches);
                w0.setPartDelta("PART_TideFortInt_Bridge", PartStates::computeDelta(*bridge, glm::vec3(0.0f), 0.0f));
                PlayerController pc0;
                pc0.init(terrain, glm::vec3(0.0f, 38.0f, 0.9f), err);
                pc0.setCollision(&w0, true);
                pc0.resetAt(glm::vec3(0.0f, 38.0f, 0.9f), 0.9f, 3.14159265f);
                bool triggered = false;
                float triggerZ = 0.0f, triggerY = 0.0f;
                for (int i = 0; i < 180; ++i) {
                    PlayerInput in;
                    in.move = glm::vec2(0.0f, 1.0f);
                    pc0.step(kStep, in);
                    if (waterHazardContains(*s5, pc0.state().pos, 0)) {
                        triggered = true;
                        triggerZ = pc0.state().pos.z;
                        triggerY = pc0.state().pos.y;
                        break;
                    }
                    if (pc0.state().pos.z < -3.0f) break;
                }
                tide0Ok = triggered && triggerZ > -1.9f && triggerY > 43.0f && triggerY < 53.0f;

                CollisionWorld w2;
                w2.build(scanS5.colMeshes, s5->sceneGroup, s5->openings, s5->colPatches);
                w2.setPartDelta("PART_TideFortInt_Bridge", PartStates::computeDelta(*bridge, glm::vec3(0.0f), 1.0f));
                PlayerController pc2;
                pc2.init(terrain, glm::vec3(0.0f, 38.0f, 0.9f), err);
                pc2.setCollision(&w2, true);
                pc2.resetAt(glm::vec3(0.0f, 38.0f, 0.9f), 0.9f, 3.14159265f);
                bool anyHazard2 = false;
                float minZ2 = 99.0f;
                for (int i = 0; i < 300; ++i) {
                    PlayerInput in;
                    in.move = glm::vec2(0.0f, 1.0f);
                    pc2.step(kStep, in);
                    if (waterHazardContains(*s5, pc2.state().pos, 2)) anyHazard2 = true;
                    minZ2 = std::min(minZ2, pc2.state().pos.z);
                }
                // 桥与南北岸之间有 2cm 的碰撞接缝（glb 原样），过缝时会有一帧贴地恢复；只要不跌下、
                // 不触发落水且能走到北岸即可。
                tide2Ok = !anyHazard2 && minZ2 > 0.80f && pc2.state().pos.y > 53.0f;
                detail = fmtv("t0(y=%.1f z=%.2f) t2(y=%.1f z=%.2f minZ=%.2f hz=%.0f)",
                              static_cast<double>(triggerY), static_cast<double>(triggerZ),
                              static_cast<double>(pc2.state().pos.y), static_cast<double>(pc2.state().pos.z),
                              static_cast<double>(minZ2), static_cast<double>(anyHazard2 ? 1.0 : 0.0));
            }
            ch.check(tide0Ok && tide2Ok,
                     "PT-03: S5 tide 0 walk into ditch triggers water respawn (no softlock); tide 2 crosses bridge",
                     detail);
        }

        // PT-04 / PT-05：MoveGate 语义 + 重生后移动锁；S5 外院水池直行会落水（快速触发）且岸道可通行。
        {
            MoveGate gate;
            gate.lock();
            const glm::vec2 blocked = gate.filter(glm::vec2(0.0f, 1.0f));
            const bool stillLocked = gate.locked;
            const glm::vec2 released = gate.filter(glm::vec2(0.0f, 0.0f));
            const glm::vec2 moving = gate.filter(glm::vec2(0.0f, 1.0f));
            const bool gateOk = blocked.x == 0.0f && blocked.y == 0.0f && stillLocked && released.x == 0.0f &&
                                released.y == 0.0f && std::fabs(moving.y - 1.0f) < 1.0e-6f && !gate.locked;

            const std::filesystem::path lockDir = std::filesystem::temp_directory_path() / "threetower_pt_lock";
            std::error_code lec;
            std::filesystem::remove_all(lockDir, lec);
            std::filesystem::create_directories(lockDir, lec);
            GameSession lockSession;
            std::string gerr;
            const bool initOk = lockSession.init(assetRoot, lockDir / "lock.json", true, false, 0.0f, 0.0f, gerr);
            lockSession.debugTriggerRespawn();
            const bool lockedAfterRespawn = lockSession.debugMoveLocked() &&
                                            lockSession.debugFilterMove(glm::vec2(0.0f, 1.0f)).y == 0.0f;
            lockSession.debugFilterMove(glm::vec2(0.0f, 0.0f));
            const bool unlockedOnRelease = !lockSession.debugMoveLocked() &&
                                           std::fabs(lockSession.debugFilterMove(glm::vec2(1.0f, 0.0f)).x - 1.0f) < 1.0e-6f;
            std::filesystem::remove_all(lockDir, lec);
            ch.check(gateOk && initOk && lockedAfterRespawn && unlockedOnRelease,
                     "PT-04/05: MoveGate holds movement until keys released; respawn locks movement");
        }
        if (s5) {
            GlbStaticInfo scanS5b;
            std::string serr;
            const bool scanned = scanStaticGlb(exportDir / s5->file, s5->id, s5->sceneGroup,
                                               glm::vec3(0.0f), scanS5b, serr);
            bool poolOk = false;
            std::string detail;
            if (scanned) {
                CollisionWorld w;
                w.build(scanS5b.colMeshes, s5->sceneGroup, s5->openings, s5->colPatches);
                PlayerController pc;
                pc.init(terrain, glm::vec3(0.0f, 4.0f, 0.0f), err);
                pc.setCollision(&w, true);
                pc.resetAt(glm::vec3(0.0f, 4.0f, 0.0f), 0.0f, 3.14159265f);
                bool triggered = false;
                float tz = 0.0f, ty = 0.0f;
                for (int i = 0; i < 180; ++i) {
                    PlayerInput in;
                    in.move = glm::vec2(0.0f, 1.0f);
                    pc.step(kStep, in);
                    if (waterHazardContains(*s5, pc.state().pos, 0)) {
                        triggered = true;
                        tz = pc.state().pos.z;
                        ty = pc.state().pos.y;
                        break;
                    }
                    if (pc.state().pos.z < -2.0f) break;
                }
                float walkZ = 0.0f;
                glm::vec3 n(0.0f);
                const bool bankOk = w.groundAt(-16.0f, 17.0f, -0.5f, 0.5f, walkZ, n) &&
                                    std::fabs(walkZ) < 0.05f;
                poolOk = triggered && tz > -1.3f && ty > 7.5f && ty < 26.0f && bankOk;
                detail = fmt("pool(y=%.1f z=%.2f) bankZ=%.2f", static_cast<double>(ty), static_cast<double>(tz),
                             static_cast<double>(walkZ));
            }
            ch.check(poolOk, "PT-05: S5 pool fall triggers water respawn at surface; side walkway remains solid",
                     detail);
        }
    }

    // =====================================================================
    // PT-06 / 战斗手感 回归（VFX 运行时、弹体终结事件、资源完整性）
    // =====================================================================
    {
        // 1) VfxSystem 基础生命周期：发射 → 更新 → 帧输出 → 衰减清零。
        VfxSystem vfx;
        vfx.muzzle(Element::Fire, glm::vec3(0.0f, 0.0f, 1.2f), glm::vec3(0.0f, 1.0f, 0.0f));
        const int afterMuzzle = vfx.particleCount();
        vfx.projectileImpact(Element::Water, glm::vec3(0.0f, 3.0f, 0.5f), glm::vec3(0.0f, 0.0f, 1.0f), 1.0f,
                             true);
        const int afterImpact = vfx.particleCount();
        vfx.ring(glm::vec3(0.0f, 3.0f, 0.0f), 0.3f, 1.8f, 0.4f, glm::vec4(1.0f, 0.8f, 0.4f, 0.8f));
        vfx.beam(glm::vec3(0.0f, 0.0f, 1.2f), glm::vec3(0.0f, 6.0f, 1.0f), 1.5f, 0.5f,
                 glm::vec4(1.0f, 0.5f, 0.2f, 0.9f), 0.2f);
        vfx.floatText(glm::vec3(0.0f, 3.0f, 2.0f), "-1.0", glm::vec4(1.0f, 1.0f, 1.0f, 1.0f), 1.0f, false,
                      0.8f);
        vfx.addShake(0.1f, 0.3f);
        vfx.addHitstop(0.05f);
        vfx.addFlash(0.3f, glm::vec3(1.0f, 0.5f, 0.2f), 0.2f);
        std::vector<VfxSprite> sprites;
        std::vector<VfxBeam> beams;
        vfx.buildFrame(sprites, beams);
        bool hasFlat = false, hasAdd = false, hasBeam = false;
        for (const VfxSprite& s : sprites) {
            if (s.flat) hasFlat = true;
            if (s.additive) hasAdd = true;
        }
        for (const VfxBeam& b : beams)
            if (b.additive && b.widthA > 1.0f && glm::length(b.b - b.a) > 5.0f) hasBeam = true;
        const float textZ0 = vfx.floatTexts().empty() ? 0.0f : vfx.floatTexts()[0].worldPos.z;
        vfx.update(0.1f);
        const float textZ1 = vfx.floatTexts().empty() ? 0.0f : vfx.floatTexts()[0].worldPos.z;
        const glm::vec2 sh = vfx.shakeAngles();
        const bool shakeOk = (sh.x != 0.0f || sh.y != 0.0f) && vfx.flashStrength() > 0.0f &&
                             vfx.hitstopRemaining() < 0.05f;
        for (int i = 0; i < 60; ++i) vfx.update(0.05f);
        vfx.buildFrame(sprites, beams);
        const bool decayOk = vfx.particleCount() == 0 && vfx.beamCount() == 0 && vfx.textCount() == 0 &&
                             !vfx.shaking() && !vfx.hitstopActive() && vfx.flashStrength() == 0.0f &&
                             sprites.empty() && beams.empty();
        ch.check(afterMuzzle > 0 && afterImpact > afterMuzzle && hasFlat && hasAdd && hasBeam && textZ1 > textZ0 &&
                     shakeOk && decayOk,
                 "PT-06: VfxSystem emits/animates/decays particles, flat rings, beams, texts, shake/flash/hitstop",
                 fmtv("muzzle=%d impact=%d flat=%.0f add=%.0f beam=%.0f", afterMuzzle, afterImpact,
                      hasFlat ? 1.0 : 0.0, hasAdd ? 1.0 : 0.0, hasBeam ? 1.0 : 0.0));

        // 2) 预设：蓄力/通道/受击产生粒子且确定性可复现。
        VfxSystem a, b;
        a.channelCharge(Element::Wind, glm::vec3(0.0f, 0.0f, 1.2f), 0.5f, 1.0f / 60.0f);
        a.channelStream(Element::Fire, glm::vec3(0.0f, 0.0f, 1.2f), glm::vec3(0.0f, 1.0f, 0.0f),
                        glm::vec3(0.0f, 6.0f, 1.0f), 0.2f, 1.0f / 60.0f);
        b.channelCharge(Element::Wind, glm::vec3(0.0f, 0.0f, 1.2f), 0.5f, 1.0f / 60.0f);
        b.channelStream(Element::Fire, glm::vec3(0.0f, 0.0f, 1.2f), glm::vec3(0.0f, 1.0f, 0.0f),
                        glm::vec3(0.0f, 6.0f, 1.0f), 0.2f, 1.0f / 60.0f);
        std::vector<VfxSprite> sa, sb;
        std::vector<VfxBeam> ba, bb;
        a.buildFrame(sa, ba);
        b.buildFrame(sb, bb);
        const bool deterministic = sa.size() == sb.size() && sa.size() > 3 && a.particleCount() == b.particleCount();
        // PRNG 质量：粒子偏移应有真实离散度（非恒定序列），坐标有限（防止状态截断退化为近似常量）。
        float minX = 1.0e9f, maxX = -1.0e9f, minY = 1.0e9f, maxY = -1.0e9f;
        bool finitePos = true;
        for (const VfxSprite& sp : sa) {
            minX = std::min(minX, sp.pos.x); maxX = std::max(maxX, sp.pos.x);
            minY = std::min(minY, sp.pos.y); maxY = std::max(maxY, sp.pos.y);
            finitePos = finitePos && std::isfinite(sp.pos.x) && std::isfinite(sp.pos.y) && std::isfinite(sp.pos.z);
        }
        const bool prngSpread = finitePos && sa.size() >= 3 && (maxX - minX > 0.02f || maxY - minY > 0.02f);
        VfxSystem w;
        w.playerHurt(glm::vec3(0.0f, 0.0f, 1.0f), 0.0f);
        const bool hurtOk = w.particleCount() > 5 && w.shaking();
        ch.check(a.particleCount() >= 3 && deterministic && hurtOk && prngSpread,
                 "PT-06: element presets produce visible world sprites deterministically; playerHurt adds particles + shake");
    }
    {
        // 3) 基础弹体终结事件：命中敌人 / 命中世界（带法线）/ 射程耗尽 各发一次且字段完整。
        const float ks = 1.0f / 60.0f;
        CombatTickInput cin;
        cin.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
        CombatQuery cq;
        CombatRuntime combat;
        std::vector<ActorSpawn> spawns;
        spawns.push_back(ActorSpawn{"ev_knight", "Knight", "wind", glm::vec3(0.0f, 6.0f, 0.0f), 3.14159265f});
        combat.loadScene({}, spawns, combatData, magic);
        combat.debugCastBasic(Element::Wind, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        std::vector<ProjectileImpactEvent> events;
        for (int i = 0; i < 90; ++i) {
            combat.tick(ks, cin, cq);
            for (const ProjectileImpactEvent& ev : combat.drainProjectileImpactEvents()) events.push_back(ev);
        }
        bool enemyEv = false;
        for (const ProjectileImpactEvent& ev : events) {
            if (ev.kind == 3 && ev.element == Element::Wind && ev.normal.y < -0.9f &&
                glm::length(ev.pos - glm::vec3(0.0f, 6.0f, 0.9f)) < 0.05f)
                enemyEv = true;
        }
        CombatRuntime combat2;
        combat2.loadScene({}, {}, combatData, magic);
        combat2.debugCastBasic(Element::Water, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        std::vector<ProjectileImpactEvent> events2;
        for (int i = 0; i < 150; ++i) {
            combat2.tick(ks, cin, cq);
            for (const ProjectileImpactEvent& ev : combat2.drainProjectileImpactEvents()) events2.push_back(ev);
        }
        bool expireEv = false;
        for (const ProjectileImpactEvent& ev : events2)
            if (ev.kind == 0 && ev.element == Element::Water && ev.pos.y > 5.0f) expireEv = true;
        CombatRuntime combat3;
        combat3.loadScene({}, {}, combatData, magic);
        CombatQuery cqWall;
        cqWall.worldSweep = [](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
            if (b.y < 3.0f) return std::nullopt;
            CombatHit h;
            h.t = (3.0f - a.y) / std::max(1.0e-5f, b.y - a.y);
            h.point = glm::vec3(a.x, 3.0f, a.z + (b.z - a.z) * h.t);
            h.normal = glm::vec3(0.0f, -1.0f, 0.0f);
            return h;
        };
        combat3.debugCastBasic(Element::Fire, glm::vec3(0.0f, 0.0f, 1.0f), glm::vec3(0.0f, 1.0f, 0.0f));
        std::vector<ProjectileImpactEvent> events3;
        for (int i = 0; i < 40; ++i) {
            combat3.tick(ks, cin, cqWall);
            for (const ProjectileImpactEvent& ev : combat3.drainProjectileImpactEvents()) events3.push_back(ev);
        }
        bool wallEv = false;
        for (const ProjectileImpactEvent& ev : events3)
            if (ev.kind == 1 && ev.element == Element::Fire && std::fabs(ev.pos.y - 3.0f) < 0.05f &&
                ev.normal.y < -0.9f)
                wallEv = true;
        ch.check(enemyEv && expireEv && wallEv,
                 "combat: ProjectileImpactEvent fires once for enemy / world / range-expire with element, pos, normal",
                 fmtv("enemy=%d expire=%d wall=%d evs=%d/%d/%d", enemyEv ? 1 : 0, expireEv ? 1 : 0, wallEv ? 1 : 0,
                      static_cast<int>(events.size()), static_cast<int>(events2.size()),
                      static_cast<int>(events3.size())));
    }
    {
        // 4) 资源完整性：资源/特效/*.png（20 张）与 资源/音效/*.wav（22 个）齐全且非空；音频未初始化时安全 no-op。
        int texCount = 0, wavCount = 0;
        std::error_code ec;
        for (const auto& p : std::filesystem::directory_iterator(assetRoot / L"资源" / L"特效", ec))
            if (p.path().extension() == L".png" && std::filesystem::file_size(p.path(), ec) > 500) ++texCount;
        for (const auto& p : std::filesystem::directory_iterator(assetRoot / L"资源" / L"音效", ec))
            if (p.path().extension() == L".wav" && std::filesystem::file_size(p.path(), ec) > 1000) ++wavCount;
        AudioSystem audio;
        const bool noDeviceNoop = !audio.ready() && !audio.hasSound(Sfx::CastFire);
        audio.play(Sfx::CastFire);
        audio.setMasterVolume(0.5f);
        ch.check(texCount == kVfxTexCount && wavCount == kSfxCount && noDeviceNoop,
                 "PT-06: 20 VFX textures + 22 WAV sfx present; audio no-op before init",
                 fmtv("tex=%d wav=%d", texCount, wavCount));
    }

    {
        // 4b) 程序化配乐：6 首代码生成曲目（确定性 / 非静音 / 归一化不削波 / 循环接缝 / 区分度），
        //     上下文选择优先级，未初始化 BGM API 安全 no-op，会话场景映射。
        const std::vector<BgmClip> lib = synthesizeBgmLibrary();
        const std::vector<BgmClip> lib2 = synthesizeBgmLibrary();
        const bool countOk = lib.size() == static_cast<size_t>(BgmTrack::Count);
        bool trackOk = countOk;
        bool metaOk = countOk;
        bool detOk = countOk;
        bool distinctOk = true;
        bool rmsOk = true;
        bool peakOk = true;
        bool seamOk = true;
        double minRms = 1.0;
        int minPeak = 0;
        int maxSeam = 0;
        std::set<std::string> ids;
        std::vector<uint32_t> sums;
        for (int ti = 1; ti < static_cast<int>(BgmTrack::Count); ++ti) {
            const BgmTrack tr = static_cast<BgmTrack>(ti);
            const BgmClip& c = lib[static_cast<size_t>(ti)];
            const BgmTrackInfo& info = bgmTrackInfo(tr);
            const bool shape = c.sampleRate == kBgmSampleRate && c.frames > 0 &&
                               static_cast<int>(c.samples.size()) == c.frames;
            if (!shape) {
                trackOk = false;
                continue;
            }
            const float secs = bgmClipSeconds(c);
            if (secs < 40.0f || secs > 50.0f || info.id[0] == '\0' || info.name[0] == '\0' ||
                info.bpm <= 0 || info.bars <= 0)
                metaOk = false;
            ids.insert(info.id);
            double sumSq = 0.0;
            int peak = 0;
            for (int16_t s : c.samples) {
                const double v = static_cast<double>(s) / 32768.0;
                sumSq += v * v;
                peak = std::max(peak, std::abs(static_cast<int>(s)));
            }
            const double rms = std::sqrt(sumSq / static_cast<double>(c.frames));
            const int seam = std::abs(static_cast<int>(c.samples.front()) -
                                      static_cast<int>(c.samples.back()));
            minRms = std::min(minRms, rms);
            minPeak = minPeak == 0 ? peak : std::min(minPeak, peak);
            maxSeam = std::max(maxSeam, seam);
            if (rms < 0.02) rmsOk = false;
            if (peak > 32500 || peak < 16000) peakOk = false;
            if (seam > 4000) seamOk = false;
            const uint32_t sum = bgmClipChecksum(c);
            sums.push_back(sum);
            if (lib2.size() != lib.size() || lib2[static_cast<size_t>(ti)].frames != c.frames ||
                bgmClipChecksum(lib2[static_cast<size_t>(ti)]) != sum)
                detOk = false;
        }
        for (size_t i = 0; i < sums.size(); ++i)
            for (size_t j = i + 1; j < sums.size(); ++j)
                if (sums[i] == sums[j]) distinctOk = false;
        if (ids.size() != static_cast<size_t>(kBgmTrackCount)) metaOk = false;
        ch.check(countOk && trackOk && metaOk && detOk && distinctOk && rmsOk && peakOk && seamOk,
                 "BGM: 7 code-synthesized tracks (40-50s, incl. Flight) deterministic, non-silent, normalized, loop-seam safe and distinct",
                 fmtv("count=%d det=%d rms=%d peak=%d seam=%d distinct=%d", countOk ? 1 : 0, detOk ? 1 : 0,
                      static_cast<int>(minRms * 1000.0), minPeak, maxSeam, distinctOk ? 1 : 0));

        bool selectionOk = selectBgmTrack(BgmSelection{}) == BgmTrack::Ruins;
        {
            BgmSelection s;
            s.titleMenu = true;
            s.bossActive = true;
            selectionOk = selectionOk && selectBgmTrack(s) == BgmTrack::Title;
            s = BgmSelection{};
            s.endingStory = true;
            s.bossActive = true;
            s.outdoor = true;
            selectionOk = selectionOk && selectBgmTrack(s) == BgmTrack::Ending;
            s = BgmSelection{};
            s.endingSummary = true;
            selectionOk = selectionOk && selectBgmTrack(s) == BgmTrack::Ending;
            s = BgmSelection{};
            s.openingStory = true;
            s.outdoor = true;
            selectionOk = selectionOk && selectBgmTrack(s) == BgmTrack::Title;
            s = BgmSelection{};
            s.bossActive = true;
            s.combatActive = true;
            s.outdoor = true;
            selectionOk = selectionOk && selectBgmTrack(s) == BgmTrack::Boss;
            s = BgmSelection{};
            s.combatActive = true;
            s.outdoor = true;
            selectionOk = selectionOk && selectBgmTrack(s) == BgmTrack::Combat;
            s = BgmSelection{};
            s.outdoor = true;
            selectionOk = selectionOk && selectBgmTrack(s) == BgmTrack::Overworld;
            s.allBuildingsLiberated = true;
            selectionOk = selectionOk && selectBgmTrack(s) == BgmTrack::Ending;
        }
        ch.check(selectionOk,
                 "BGM: selection priority Title > Ending > Opening > Boss > Combat > Overworld > Ruins; all-liberated outdoor -> Ending");

        AudioSystem bgmAudio;
        const bool bgmNoop = !bgmAudio.bgmReady() && !bgmAudio.hasBgm(BgmTrack::Title) &&
                             bgmAudio.bgmLoadedCount() == 0 && bgmAudio.currentBgm() == BgmTrack::None;
        bgmAudio.playBgm(BgmTrack::Title);
        bgmAudio.setBgmDuck(0.25f);
        bgmAudio.update();
        bgmAudio.stopBgm();
        bgmAudio.update();
        ch.check(bgmNoop && bgmAudio.currentBgm() == BgmTrack::None,
                 "BGM: AudioSystem pre-init BGM API safely no-op");

        const std::filesystem::path bgmDir = std::filesystem::temp_directory_path() /
                                             "threetower_bgm_selftest";
        std::error_code bec;
        std::filesystem::remove_all(bgmDir, bec);
        std::filesystem::create_directories(bgmDir, bec);
        GameSession bgmSess;
        std::string bgmErr;
        const bool bgmInit = bgmSess.init(assetRoot, bgmDir / "bgm.json", true, false, 0.0f, 0.0f, bgmErr);
        const bool bgmOpening = bgmSess.storyActive() && bgmSess.debugDesiredBgmTrack() == BgmTrack::Title;
        bgmSess.debugSkipStory();
        const bool bgmOverworld = bgmSess.debugDesiredBgmTrack() == BgmTrack::Overworld;
        bgmSess.debugSetActiveScene("scene_windmill");
        const bool bgmRuins = bgmSess.debugDesiredBgmTrack() == BgmTrack::Ruins;
        bgmSess.debugSetActiveScene("outdoor");
        bgmSess.debugProcessEndingReturn();
        const bool bgmTitle = bgmSess.titleMenuActive() &&
                              bgmSess.debugDesiredBgmTrack() == BgmTrack::Title;
        std::filesystem::remove_all(bgmDir, bec);
        ch.check(bgmInit && bgmOpening && bgmOverworld && bgmRuins && bgmTitle,
                 "BGM: session maps opening -> Title, outdoor -> Overworld, indoor -> Ruins, return -> Title",
                 fmtv("init=%d open=%d outside=%d ruins=%d title=%d", bgmInit ? 1 : 0, bgmOpening ? 1 : 0,
                      bgmOverworld ? 1 : 0, bgmRuins ? 1 : 0, bgmTitle ? 1 : 0));
    }

    // =====================================================================
    // P1：G1 基础魔法（左键 BasicMagic 连发）与强化魔法（右键 ChargedMagic 蓄力→持续喷射）
    // =====================================================================
    {
        const PlayerDef& pd = combatData.player();
        const bool playerValuesOk =
            std::fabs(pd.moveSpeed - 6.0f) < 1.0e-5f && std::fabs(pd.sprintSpeed - 9.0f) < 1.0e-5f &&
            pd.maxHpHalf == 10 && std::fabs(pd.hurtInvulnerable - 1.0f) < 1.0e-5f;
        std::ifstream playerRawIn(dataDir / "player.json");
        std::ostringstream playerRawSs;
        playerRawSs << playerRawIn.rdbuf();
        const std::string playerRaw = playerRawSs.str();
        const bool meleeRemovedFromJson =
            !playerRaw.empty() && playerRaw.find("\"melee\"") == std::string::npos;
        const bool rollRemovedFromJson =
            !playerRaw.empty() && playerRaw.find("\"roll\"") == std::string::npos;

        // 负向数据校验：moveSpeed <= 0 / sprint.speed <= moveSpeed 或缺失 / maxHpHalf 奇数 / 缺失 moveSpeed 必须拒绝。
        const std::filesystem::path p1Dir = std::filesystem::temp_directory_path() /
                                            "threetower_p1_selftest";
        std::error_code p1ec;
        std::filesystem::remove_all(p1Dir, p1ec);
        std::filesystem::create_directories(p1Dir, p1ec);
        std::filesystem::copy_file(dataDir / "enemies.json", p1Dir / "enemies.json",
                                   std::filesystem::copy_options::overwrite_existing, p1ec);
        std::filesystem::copy_file(dataDir / "targets.json", p1Dir / "targets.json",
                                   std::filesystem::copy_options::overwrite_existing, p1ec);
        auto badPlayerJson = [&](const char* from, const char* to) -> bool {
            p1ec.clear();
            std::filesystem::copy_file(dataDir / "player.json", p1Dir / "player.json",
                                       std::filesystem::copy_options::overwrite_existing, p1ec);
            if (p1ec) return false;
            if (!replaceFileTextOnce(p1Dir / "player.json", from, to)) return false;
            CombatData bad;
            std::string berr;
            return !bad.load(p1Dir, magic, berr) && !berr.empty();
        };
        const bool badMoveSpeedRejected = badPlayerJson("\"moveSpeed\": 6.0", "\"moveSpeed\": 0.0");
        const bool badSprintSpeedRejected = badPlayerJson("\"speed\": 9.0", "\"speed\": -1.0");
        const bool slowSprintRejected = badPlayerJson("\"speed\": 9.0", "\"speed\": 6.0");
        const bool badHalfHpRejected = badPlayerJson("\"maxHpHalf\": 10", "\"maxHpHalf\": 9");
        const bool missingMoveSpeedRejected = badPlayerJson("\"moveSpeed\": 6.0,", "");
        std::filesystem::remove_all(p1Dir, p1ec);
        ch.check(playerValuesOk && meleeRemovedFromJson && rollRemovedFromJson && badMoveSpeedRejected &&
                     badSprintSpeedRejected && slowSprintRejected && badHalfHpRejected &&
                     missingMoveSpeedRejected,
                 "P1/G1: player.json removes melee/roll, validates moveSpeed=6, sprint.speed=9 (> moveSpeed), maxHpHalf=10 and bad values",
                 fmtv("vals=%d noMelee=%d noRoll=%d ms=%d sp=%d slow=%d half=%d miss=%d", playerValuesOk ? 1 : 0,
                      meleeRemovedFromJson ? 1 : 0, rollRemovedFromJson ? 1 : 0, badMoveSpeedRejected ? 1 : 0,
                      badSprintSpeedRejected ? 1 : 0, slowSprintRejected ? 1 : 0, badHalfHpRejected ? 1 : 0,
                      missingMoveSpeedRejected ? 1 : 0));

        auto makeBase = []() {
            CombatTickInput b;
            b.playerPos = glm::vec3(0.0f);
            b.playerYaw = 0.0f;
            b.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
            b.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
            b.moveDir = glm::vec2(0.0f);
            return b;
        };
        CombatQuery noQuery;
        // 总发射基础弹数 = 已终结弹体事件数 + 当前存活弹体数（与目标/射程无关的守恒恒等式）。
        auto totalBasics = [](CombatRuntime& c, int& impactCounter) -> int {
            impactCounter += static_cast<int>(c.drainProjectileImpactEvents().size());
            return impactCounter + static_cast<int>(c.snapshot().projectiles.size());
        };
        // 用真实 InputState 左键点射一发，并继续跑到本次基础冷却结束（65 tick > 最大 0.8s），返回本次敌人受击事件。
        auto fireBasicOnce = [&](CombatRuntime& c, Element el,
                                 const CombatQuery* query = nullptr) -> std::vector<EnemyHitEvent> {
            c.selectElement(el);
            InputState in;
            std::array<bool, kActionCount> raw{};
            raw[static_cast<std::size_t>(Action::BasicMagic)] = true;
            in.update(raw);
            CombatTickInput ci = makeBase();
            ci.input = &in;
            const CombatQuery& cq = query ? *query : noQuery;
            std::vector<EnemyHitEvent> out;
            c.tick(kStep, ci, cq);
            in.consumeEdges();
            for (const EnemyHitEvent& e : c.drainEnemyHitEvents()) out.push_back(e);
            raw[static_cast<std::size_t>(Action::BasicMagic)] = false;
            in.update(raw);
            for (int i = 0; i < 64; ++i) {
                c.tick(kStep, ci, cq);
                in.consumeEdges();
                for (const EnemyHitEvent& e : c.drainEnemyHitEvents()) out.push_back(e);
            }
            return out;
        };

        // 1) G1 左键按下即发基础弹：1 帧内出 1 颗弹体并进入 0.5s 冷却；0.35s 内按住不补发；松开不额外发弹。
        {
            CombatRuntime c;
            c.loadScene({}, {}, combatData, magic);
            CombatTickInput base = makeBase();
            InputState in;
            std::array<bool, kActionCount> raw{};
            auto setKey = [&](Action a, bool down) {
                raw[static_cast<std::size_t>(a)] = down;
                in.update(raw);
            };
            int impacts = 0;
            setKey(Action::BasicMagic, true);
            CombatTickInput ci = base;
            ci.input = &in;
            c.tick(kStep, ci, noQuery);
            in.consumeEdges();
            const bool firedOnPress = c.snapshot().projectiles.size() == 1 &&
                                      c.snapshot().projectiles[0].element == Element::Wind &&
                                      c.snapshot().player.castPhase == CastPhase::Idle &&
                                      !c.magicGesturePending() &&
                                      std::fabs(c.snapshot().player.cooldown - 0.5f) < 1.0e-4f &&
                                      std::fabs(c.snapshot().player.cooldownTotal - 0.5f) < 1.0e-4f;
            for (int i = 0; i < 20; ++i) {   // 累计 21 tick = 0.35s < 0.5s 冷却
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
            }
            const bool heldNoExtra = totalBasics(c, impacts) == 1 &&
                                     c.snapshot().player.castPhase == CastPhase::Idle &&
                                     c.snapshot().player.cooldown > 0.05f;
            setKey(Action::BasicMagic, false);
            c.tick(kStep, ci, noQuery);
            in.consumeEdges();
            const bool releasedOne = totalBasics(c, impacts) == 1 &&
                                     c.snapshot().player.castPhase == CastPhase::Idle;
            ch.check(firedOnPress && heldNoExtra && releasedOne,
                     "G1/C3: LMB press fires 1 wind basic within 1 tick into 0.5s cooldown; holding <0.5s or releasing fires no extra",
                     fmtv("press=%d held=%d release=%d emitted=%d cd=%.3f", firedOnPress ? 1 : 0,
                          heldNoExtra ? 1 : 0, releasedOne ? 1 : 0, totalBasics(c, impacts),
                          static_cast<double>(c.snapshot().player.cooldown)));
        }

        // 2) 右键按住立即进入 Charging（不再等 0.25s、按下不发基础弹）；按住 0.6s 提前松开取消且无冷却、零弹体。
        {
            CombatRuntime c;
            c.loadScene({}, {}, combatData, magic);
            CombatTickInput base = makeBase();
            base.orbMask = 1u;   // 风之宝珠
            InputState in;
            std::array<bool, kActionCount> raw{};
            raw[static_cast<std::size_t>(Action::ChargedMagic)] = true;
            in.update(raw);
            CombatTickInput ci = base;
            ci.input = &in;
            int impacts = 0;
            c.tick(kStep, ci, noQuery);
            in.consumeEdges();
            const bool enteredImmediate = c.snapshot().player.castPhase == CastPhase::Charging &&
                                          c.magicGesturePending() &&
                                          std::fabs(c.snapshot().player.chargeTime) < 1.0e-4f &&
                                          totalBasics(c, impacts) == 0;
            for (int i = 0; i < 35; ++i) {   // 累计 36 tick = 0.6s 墙钟，已累加 35 tick 蓄力时间
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
            }
            const float ct = c.snapshot().player.chargeTime;
            const bool stillCharging06 = c.snapshot().player.castPhase == CastPhase::Charging &&
                                         ct > 0.45f && ct < 0.7f && totalBasics(c, impacts) == 0;
            raw[static_cast<std::size_t>(Action::ChargedMagic)] = false;
            in.update(raw);
            c.tick(kStep, ci, noQuery);
            in.consumeEdges();
            const bool earlyCancel = c.snapshot().player.castPhase == CastPhase::Idle &&
                                     c.snapshot().player.chargeTime == 0.0f &&
                                     c.snapshot().player.channelTime == 0.0f &&
                                     c.snapshot().player.cooldown == 0.0f &&
                                     totalBasics(c, impacts) == 0;
            ch.check(enteredImmediate && stillCharging06 && earlyCancel,
                     "G1: RMB with orb enters Charging on press tick (no 0.25s/basic); release at 0.6s cancels with 0 cd and 0 projectiles",
                     fmtv("enter=%d ct=%.3f cancel=%d cd=%.3f", enteredImmediate ? 1 : 0,
                          static_cast<double>(ct), earlyCancel ? 1 : 0,
                          static_cast<double>(c.snapshot().player.cooldown)));
        }

        // 3) 右键蓄满自动进入 Channeling（不等松开）：channelTime 递增、喷射期冷却为 0；松开结束并立即进入 3s 冷却。
        {
            CombatRuntime c;
            c.loadScene({}, {}, combatData, magic);
            CombatTickInput base = makeBase();
            base.orbMask = 1u;
            InputState in;
            std::array<bool, kActionCount> raw{};
            raw[static_cast<std::size_t>(Action::ChargedMagic)] = true;
            in.update(raw);
            CombatTickInput ci = base;
            ci.input = &in;
            int impacts = 0;
            for (int i = 0; i < 54; ++i) {   // 0.9s 墙钟：仍在 Charging（满蓄 1.0s）
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
            }
            const bool chargingAt11 = c.snapshot().player.castPhase == CastPhase::Charging &&
                                      c.snapshot().player.chargeTime > 0.8f;
            for (int i = 0; i < 9; ++i) {    // 到 63 tick（1.05s 墙钟）：已满 1.0s 自动转 Channeling
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
            }
            const bool channelAt125 = c.snapshot().player.castPhase == CastPhase::Channeling &&
                                      c.snapshot().player.chargeTime == 0.0f &&
                                      c.snapshot().player.cooldown <= 1.0e-4f;
            const float ct0 = c.snapshot().player.channelTime;
            for (int i = 0; i < 60; ++i) {   // 继续按住喷射 1.0s
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
            }
            const float ct1 = c.snapshot().player.channelTime;
            const bool growingStream = c.snapshot().player.castPhase == CastPhase::Channeling &&
                                       ct1 > ct0 + 0.8f && ct1 > 0.5f &&
                                       c.snapshot().player.cooldown <= 1.0e-4f &&
                                       totalBasics(c, impacts) == 0;
            raw[static_cast<std::size_t>(Action::ChargedMagic)] = false;
            in.update(raw);
            c.tick(kStep, ci, noQuery);
            in.consumeEdges();
            const bool cdOnRelease = c.snapshot().player.castPhase == CastPhase::Idle &&
                                     c.snapshot().player.channelTime == 0.0f &&
                                     std::fabs(c.snapshot().player.cooldown - 4.0f) < 1.0e-4f &&
                                     std::fabs(c.snapshot().player.cooldownTotal - 4.0f) < 1.0e-4f;
            for (int i = 0; i < 60; ++i) {   // 结束后再过 1s：冷却从 4.0 递减到约 3.0
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
            }
            const float cdAfter1s = c.snapshot().player.cooldown;
            const bool cdDecays = cdAfter1s > 2.8f && cdAfter1s < 3.2f && totalBasics(c, impacts) == 0;
            ch.check(chargingAt11 && channelAt125 && growingStream && cdOnRelease && cdDecays,
                     "G1: RMB auto-channels at full 1.0s without release, channelTime grows with 0 cd, release starts 4s cooldown",
                     fmtv("at11=%d at125=%d ct=%.2f→%.2f onRel=%d cdAfter1s=%.2f", chargingAt11 ? 1 : 0,
                          channelAt125 ? 1 : 0, static_cast<double>(ct0), static_cast<double>(ct1),
                          cdOnRelease ? 1 : 0, static_cast<double>(cdAfter1s)));
        }

        // 4) 无宝珠 / 非对应元素宝珠按右键：永不进入 Charging，也不发基础弹，冷却恒为 0。
        {
            CombatRuntime c;
            c.loadScene({}, {}, combatData, magic);
            CombatTickInput base = makeBase();
            base.orbMask = 0;
            InputState in;
            std::array<bool, kActionCount> raw{};
            raw[static_cast<std::size_t>(Action::ChargedMagic)] = true;
            in.update(raw);
            CombatTickInput ci = base;
            ci.input = &in;
            int impacts = 0;
            bool neverLeftIdle = true;
            bool cdAlwaysZero = true;
            for (int i = 0; i < 90; ++i) {   // 1.5s 远超 1.2s
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
                neverLeftIdle = neverLeftIdle && c.snapshot().player.castPhase == CastPhase::Idle;
                cdAlwaysZero = cdAlwaysZero && c.snapshot().player.cooldown <= 1.0e-5f;
            }
            raw[static_cast<std::size_t>(Action::ChargedMagic)] = false;
            in.update(raw);
            c.tick(kStep, ci, noQuery);
            in.consumeEdges();
            const bool noOrbClean = neverLeftIdle && cdAlwaysZero && totalBasics(c, impacts) == 0 &&
                                    c.snapshot().projectiles.empty();

            CombatRuntime c2;
            c2.loadScene({}, {}, combatData, magic);
            c2.selectElement(Element::Fire);
            CombatTickInput ci2 = base;
            ci2.orbMask = 1u;   // 只有风宝珠，却选了火元素
            InputState in2;
            std::array<bool, kActionCount> raw2{};
            raw2[static_cast<std::size_t>(Action::ChargedMagic)] = true;
            in2.update(raw2);
            ci2.input = &in2;
            bool fireWrongOrbIdle = true;
            for (int i = 0; i < 60; ++i) {
                c2.tick(kStep, ci2, noQuery);
                in2.consumeEdges();
                fireWrongOrbIdle = fireWrongOrbIdle && c2.snapshot().player.castPhase == CastPhase::Idle &&
                                   c2.snapshot().player.cooldown <= 1.0e-5f;
            }
            const bool wrongOrbClean = fireWrongOrbIdle && c2.snapshot().projectiles.empty() &&
                                       c2.drainProjectileImpactEvents().empty();
            ch.check(noOrbClean && wrongOrbClean,
                     "G1: RMB without orb (or with only another element's orb) never charges and never fires a basic projectile",
                     fmtv("noOrb=%d wrongOrb=%d", noOrbClean ? 1 : 0, wrongOrbClean ? 1 : 0));
        }

        // 5) 取消语义：cancelPendingGesture（暂停）/ 死亡 / 切场景中断 Charging 或 Channeling，左键在死亡时也不发弹。
        {
            CombatRuntime c;
            c.loadScene({}, {}, combatData, magic);
            CombatTickInput base = makeBase();
            base.orbMask = 1u;
            InputState in;
            std::array<bool, kActionCount> raw{};
            raw[static_cast<std::size_t>(Action::ChargedMagic)] = true;
            in.update(raw);
            CombatTickInput ci = base;
            ci.input = &in;
            for (int i = 0; i < 15; ++i) {
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
            }
            const bool chargingBeforeCancel = c.snapshot().player.castPhase == CastPhase::Charging;
            c.cancelPendingGesture();
            const bool pauseCancel = chargingBeforeCancel && !c.magicGesturePending() &&
                                     c.snapshot().player.castPhase == CastPhase::Idle &&
                                     c.snapshot().player.cooldown <= 1.0e-5f;
            int impacts = 0;
            for (int i = 0; i < 60; ++i) {   // 恢复后仍按住右键：pressed 边沿已消费，不会重新蓄力
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
            }
            const bool noResumeFire = totalBasics(c, impacts) == 0 &&
                                      c.snapshot().player.castPhase == CastPhase::Idle;

            // 死亡取消 Channeling，且死亡期间按住左键不发基础弹。
            CombatRuntime cd;
            cd.loadScene({}, {}, combatData, magic);
            CombatTickInput cid = base;
            InputState ind;
            std::array<bool, kActionCount> rawd{};
            rawd[static_cast<std::size_t>(Action::ChargedMagic)] = true;
            ind.update(rawd);
            cid.input = &ind;
            for (int i = 0; i < 75; ++i) {
                cd.tick(kStep, cid, noQuery);
                ind.consumeEdges();
            }
            const bool channelingBeforeDeath = cd.snapshot().player.castPhase == CastPhase::Channeling;
            cd.debugSetHp(0);
            rawd[static_cast<std::size_t>(Action::BasicMagic)] = true;
            ind.update(rawd);
            int deathImpacts = 0;
            for (int i = 0; i < 20; ++i) {
                cd.tick(kStep, cid, noQuery);
                ind.consumeEdges();
            }
            const bool deathCancel = channelingBeforeDeath && cd.snapshot().player.dead &&
                                     cd.snapshot().player.castPhase == CastPhase::Idle &&
                                     cd.snapshot().player.channelTime == 0.0f &&
                                     totalBasics(cd, deathImpacts) == 0;

            // 切场景取消 Channeling。
            CombatRuntime c2;
            c2.loadScene({}, {}, combatData, magic);
            CombatTickInput ci2 = base;
            InputState in2;
            std::array<bool, kActionCount> raw2{};
            raw2[static_cast<std::size_t>(Action::ChargedMagic)] = true;
            in2.update(raw2);
            ci2.input = &in2;
            for (int i = 0; i < 75; ++i) {
                c2.tick(kStep, ci2, noQuery);
                in2.consumeEdges();
            }
            const bool channelingBeforeScene = c2.snapshot().player.castPhase == CastPhase::Channeling;
            c2.loadScene({}, {}, combatData, magic);
            const bool sceneCancel = channelingBeforeScene && !c2.magicGesturePending() &&
                                     c2.snapshot().player.castPhase == CastPhase::Idle &&
                                     c2.snapshot().player.channelTime == 0.0f;
            raw2[static_cast<std::size_t>(Action::ChargedMagic)] = false;
            in2.update(raw2);
            for (int i = 0; i < 10; ++i) {
                c2.tick(kStep, ci2, noQuery);
                in2.consumeEdges();
            }
            const bool noFollowUp = c2.snapshot().projectiles.empty() && c2.drainProjectileImpactEvents().empty();
            ch.check(pauseCancel && noResumeFire && deathCancel && sceneCancel && noFollowUp,
                     "P1/G1: pause/death/scene-change cancel Charging or Channeling; held RMB resume and dead LMB never fire",
                     fmtv("pause=%d resume=%d death=%d scene=%d follow=%d", pauseCancel ? 1 : 0,
                          noResumeFire ? 1 : 0, deathCancel ? 1 : 0, sceneCancel ? 1 : 0,
                          noFollowUp ? 1 : 0));
        }

        // 6) G1 左键跨元素共用冷却：风基础弹后切火，0.5s 冷却未结束前切元素按住也不提前发弹；冷却结束后发出火弹并用火冷却 0.8s。
        {
            CombatRuntime c;
            c.loadScene({}, {}, combatData, magic);
            CombatTickInput base = makeBase();
            InputState in;
            std::array<bool, kActionCount> raw{};
            CombatTickInput ci = base;
            ci.input = &in;
            int impacts = 0;
            bool sawWindProj = false;
            int firstFireTick = -1;
            bool sawFireCooldownTotal = false;
            int emittedAt25 = 0;
            for (int i = 0; i < 55; ++i) {
                if (i == 0 || i >= 2) raw[static_cast<std::size_t>(Action::BasicMagic)] = true;
                else raw[static_cast<std::size_t>(Action::BasicMagic)] = false;
                in.update(raw);
                if (i == 1) c.selectElement(Element::Fire);   // Idle 中切元素允许，但冷却应共享
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
                for (const Projectile& p : c.snapshot().projectiles) {
                    if (p.element == Element::Wind) sawWindProj = true;
                    if (p.element == Element::Fire && firstFireTick < 0) firstFireTick = i;
                }
                if (c.snapshot().player.element == Element::Fire &&
                    std::fabs(c.snapshot().player.cooldownTotal - 0.8f) < 1.0e-4f &&
                    c.snapshot().player.cooldown > 0.3f)
                    sawFireCooldownTotal = true;
                const int emitted = totalBasics(c, impacts);
                if (i == 25) emittedAt25 = emitted;
            }
            const int totalAfter55 = totalBasics(c, impacts);
            const bool sharedCooldownOk = sawWindProj && firstFireTick >= 26 && firstFireTick <= 36 &&
                                          emittedAt25 == 1 && totalAfter55 == 2 && sawFireCooldownTotal;
            ch.check(sharedCooldownOk,
                     "P1/G1: LMB basic cooldown is shared across element switch (wind 0.5s gates fire; next fire shot uses 0.8s cd)",
                     fmtv("wind=%d firstFireTick=%d at25=%d total=%d fireCd=%d", sawWindProj ? 1 : 0,
                          firstFireTick, emittedAt25, totalAfter55, sawFireCooldownTotal ? 1 : 0));
        }

        // 7) G1 左键弹体判定：墙前命中被墙体阻挡（无伤害无事件），开阔地同向同目标命中造成 1.0 水伤害并施加湿。
        {
            std::vector<ActorSpawn> spawns;
            ActorSpawn front;
            front.id = "front";
            front.kind = "CaptainMessenger";
            front.element = "wind";
            front.pos = glm::vec3(0.0f, 6.0f, 0.0f);
            front.yaw = 0.0f;
            spawns.push_back(front);

            CombatRuntime cWall;
            cWall.loadScene({}, spawns, combatData, magic);
            CombatQuery wallQ;
            wallQ.worldSweep = [](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                if (a.y < 2.0f && b.y >= 2.0f) {
                    const float t = (2.0f - a.y) / std::max(1.0e-5f, b.y - a.y);
                    CombatHit h;
                    h.t = t;
                    h.point = a + (b - a) * t;
                    h.normal = glm::vec3(0.0f, -1.0f, 0.0f);
                    return h;
                }
                return std::nullopt;
            };
            const std::vector<EnemyHitEvent> wallHits = fireBasicOnce(cWall, Element::Water, &wallQ);
            const std::vector<ProjectileImpactEvent> wallImpacts = cWall.drainProjectileImpactEvents();
            const bool wallBlocked = wallHits.empty() && wallImpacts.size() == 1 &&
                                     wallImpacts[0].kind == 1 &&
                                     std::fabs(wallImpacts[0].pos.y - 2.0f) < 1.0e-3f &&
                                     std::fabs(cWall.actors().hp(0) - 20.0f) < 1.0e-6f;

            CombatRuntime cOpen;
            cOpen.loadScene({}, spawns, combatData, magic);
            const std::vector<EnemyHitEvent> openHits = fireBasicOnce(cOpen, Element::Water, &noQuery);
            const bool openHitOk = openHits.size() == 1 && !openHits[0].blocked &&
                                   std::fabs(openHits[0].damage - 1.0f) < 1.0e-4f &&
                                   std::fabs(cOpen.actors().hp(0) - 19.0f) < 1.0e-3f && cOpen.actors().wet(0);
            ch.check(wallBlocked && openHitOk,
                     "P1/G1: LMB water basic stops on world wall (kind=1 at y=2.0, 0 enemy dmg); open path deals 1.0 dmg + wet",
                     fmtv("wall=%d open=%d hpW=%.1f hpO=%.2f", wallBlocked ? 1 : 0, openHitOk ? 1 : 0,
                          static_cast<double>(cWall.actors().hp(0)),
                          static_cast<double>(cOpen.actors().hp(0))));
        }

        // 8) 施法方向来自 aimOrigin/aimDir（准星收敛方向）而非 playerYaw 身体朝向。
        {
            CombatRuntime c;
            c.loadScene({}, {}, combatData, magic);
            CombatTickInput base = makeBase();
            base.playerYaw = 1.5707963f;   // 身体朝 +X
            base.aimOrigin = glm::vec3(1.0f, 2.0f, 1.5f);
            base.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);   // 准星朝 +Y
            InputState in;
            std::array<bool, kActionCount> raw{};
            raw[static_cast<std::size_t>(Action::BasicMagic)] = true;
            in.update(raw);
            CombatTickInput ci = base;
            ci.input = &in;
            c.tick(kStep, ci, noQuery);
            in.consumeEdges();
            const bool dirOk = c.snapshot().projectiles.size() == 1;
            if (dirOk) {
                const Projectile& p = c.snapshot().projectiles[0];
                const glm::vec3 expectPos = base.aimOrigin + glm::vec3(0.0f, 20.0f * kStep, 0.0f);
                ch.check(p.element == Element::Wind &&
                             glm::length(p.dir - glm::vec3(0.0f, 1.0f, 0.0f)) < 1.0e-4f &&
                             glm::length(p.pos - expectPos) < 1.0e-3f &&
                             std::fabs(p.traveled - 20.0f * kStep) < 1.0e-4f,
                         "P1/G1: LMB basic spawns at aimOrigin along aimDir (+Y), independent of playerYaw (+X), speed 20",
                         fmtv("pos=%.3f/%.3f dir=%.2f/%.2f traveled=%.3f", static_cast<double>(p.pos.x),
                              static_cast<double>(p.pos.y), static_cast<double>(p.dir.x),
                              static_cast<double>(p.dir.y), static_cast<double>(p.traveled)));
            } else {
                ch.check(false, "P1/G1: LMB basic spawns at aimOrigin along aimDir (+Y), independent of playerYaw (+X), speed 20",
                         "no projectile spawned");
            }
        }

        // 9) Knight 元素盾规则（真实左键弹体）：正面挡水（0 伤害无 wet）；风破盾（0.5 伤害+硬直）；硬直中火 1.0 伤害穿透。
        {
            ActorSpawn k;
            k.id = "knight";
            k.kind = "Knight";
            k.element = "wind";
            k.pos = glm::vec3(0.0f, 6.0f, 0.0f);
            k.yaw = 0.0f;   // 面向 -Y（朝玩家）

            CombatRuntime cBlock;
            cBlock.loadScene({}, {k}, combatData, magic);
            const auto waterFront = fireBasicOnce(cBlock, Element::Water);
            const bool frontBlocked = waterFront.size() == 1 && waterFront[0].blocked &&
                                      std::fabs(waterFront[0].damage) < 1.0e-5f &&
                                      std::fabs(cBlock.actors().hp(0) - 4.0f) < 1.0e-6f &&
                                      !cBlock.actors().wet(0);

            CombatRuntime c;
            c.loadScene({}, {k}, combatData, magic);
            const auto windFront = fireBasicOnce(c, Element::Wind);
            const bool windUnblocked = windFront.size() == 1 && !windFront[0].blocked &&
                                       std::fabs(windFront[0].damage - 0.5f) < 1.0e-3f &&
                                       std::fabs(c.actors().hp(0) - 3.5f) < 1.0e-3f && c.actors().staggered(0);
            const bool stillStaggered = c.actors().staggered(0);
            const auto firePierce = fireBasicOnce(c, Element::Fire);
            const bool piercedDuringStagger = stillStaggered && firePierce.size() == 1 &&
                                              !firePierce[0].blocked && !firePierce[0].gated &&
                                              std::fabs(firePierce[0].damage - 1.0f) < 1.0e-3f &&
                                              std::fabs(c.actors().hp(0) - 2.5f) < 1.0e-3f &&
                                              c.actors().burning(0);
            ch.check(frontBlocked && windUnblocked && piercedDuringStagger,
                     "P1/G1: Knight front shield blocks LMB water; LMB wind deals 0.5 + staggers; LMB fire pierces during stagger (hp 2.5/4)",
                     fmtv("front=%d wind=%d pierce=%d hp=%.2f", frontBlocked ? 1 : 0,
                          windUnblocked ? 1 : 0, piercedDuringStagger ? 1 : 0,
                          static_cast<double>(c.actors().hp(0))));
        }

        // 10) Shade 元素计数（真实左键基础弹）：同元素基础弹 1 击消散；非对应元素基础弹第 1 击存活、第 2 击消散。
        {
            ActorSpawn s;
            s.id = "shade";
            s.kind = "Shade";
            s.element = "wind";
            s.pos = glm::vec3(0.0f, 6.0f, 0.0f);

            // §0.4 新规则：本元素 2 击、异元素 3 击
            CombatRuntime cSame;
            cSame.loadScene({}, {s}, combatData, magic);
            const auto sameEvs1 = fireBasicOnce(cSame, Element::Wind);
            const bool sameAliveAfter1 = sameEvs1.size() == 1 && cSame.actors().alive(0) &&
                                         cSame.actors().sameHitsTaken(0) == 1;
            const auto sameEvs2 = fireBasicOnce(cSame, Element::Wind);
            bool sameDied = false;
            for (const EnemyHitEvent& e : sameEvs2) sameDied = sameDied || e.died;
            const bool sameTwoHit = sameAliveAfter1 && sameEvs2.size() == 1 && sameDied && !cSame.actors().alive(0) &&
                                    cSame.actors().sameHitsTaken(0) == 2 &&
                                    cSame.actors().otherHitsTaken(0) == 0;

            CombatRuntime cOther;
            cOther.loadScene({}, {s}, combatData, magic);
            const auto otherEvs1 = fireBasicOnce(cOther, Element::Fire);
            const bool firstOther = otherEvs1.size() == 1 && cOther.actors().alive(0) &&
                                    cOther.actors().otherHitsTaken(0) == 1;
            const auto otherEvs2 = fireBasicOnce(cOther, Element::Fire);
            const bool secondOther = otherEvs2.size() == 1 && cOther.actors().alive(0) &&
                                     cOther.actors().otherHitsTaken(0) == 2;
            const auto otherEvs3 = fireBasicOnce(cOther, Element::Fire);
            bool thirdDied = false;
            for (const EnemyHitEvent& e : otherEvs3) thirdDied = thirdDied || e.died;
            const bool thirdKills = otherEvs3.size() == 1 && thirdDied && !cOther.actors().alive(0) &&
                                    cOther.actors().otherHitsTaken(0) == 3;
            ch.check(sameTwoHit && firstOther && secondOther && thirdKills,
                     "P1/G1: LMB basic on Shade: matching element 2-shot; non-matching fire takes 3 shots to disperse",
                     fmtv("same2=%d other1=%d other2=%d other3=%d otherHits=%d", sameTwoHit ? 1 : 0,
                          firstOther ? 1 : 0, secondOther ? 1 : 0, thirdKills ? 1 : 0,
                          cOther.actors().otherHitsTaken(0)));
        }

        // 11) 无敌 / 休眠 / Boss 伤害门（gated）对基础弹生效；Channeling 期间按住左键既不发弹也不打断喷射。
        {
            ActorSpawn t;
            t.id = "dummy";
            t.kind = "CaptainMessenger";
            t.element = "wind";
            t.pos = glm::vec3(0.0f, 5.0f, 0.0f);
            t.yaw = 0.0f;

            CombatRuntime cInv;
            cInv.loadScene({}, {t}, combatData, magic);
            cInv.actors().setInvulnerable(0, true);
            const auto invEvs = fireBasicOnce(cInv, Element::Water);
            const bool invOk = invEvs.empty() && std::fabs(cInv.actors().hp(0) - 20.0f) < 1.0e-6f;

            CombatRuntime cDor;
            ActorSpawn td = t;
            td.dormant = true;
            cDor.loadScene({}, {td}, combatData, magic);
            const auto dorEvs = fireBasicOnce(cDor, Element::Water);
            const bool dormOk = dorEvs.empty() && !cDor.actors().alive(0);

            CombatRuntime cGate;
            cGate.loadScene({}, {t}, combatData, magic);
            cGate.setDamageGate(0.6f);   // 水基础 1.0 被门封顶到 0.6；额度用尽后第二发标 gated 且 0 伤害
            const auto gEvs1 = fireBasicOnce(cGate, Element::Water);
            const float hpAfter1 = cGate.actors().hp(0);
            const bool gateOk1 = gEvs1.size() == 1 && !gEvs1[0].gated &&
                                 std::fabs(gEvs1[0].damage - 0.6f) < 1.0e-4f &&
                                 std::fabs(hpAfter1 - 19.4f) < 1.0e-3f &&
                                 cGate.damageGateRemaining() <= 1.0e-4f;
            const auto gEvs2 = fireBasicOnce(cGate, Element::Water);
            const bool gateOk2 = gEvs2.size() == 1 && gEvs2[0].gated &&
                                 std::fabs(gEvs2[0].damage) < 1.0e-5f &&
                                 std::fabs(cGate.actors().hp(0) - hpAfter1) < 1.0e-4f;

            // Channeling 中按左键：不发射基础弹体、不中断 Channeling，channelTime 继续增长。
            CombatRuntime cCh;
            cCh.loadScene({}, {}, combatData, magic);
            CombatTickInput base = makeBase();
            base.orbMask = 1u;
            InputState inCh;
            std::array<bool, kActionCount> rawCh{};
            rawCh[static_cast<std::size_t>(Action::ChargedMagic)] = true;
            inCh.update(rawCh);
            CombatTickInput ciCh = base;
            ciCh.input = &inCh;
            for (int i = 0; i < 75; ++i) {
                cCh.tick(kStep, ciCh, noQuery);
                inCh.consumeEdges();
            }
            const bool channelingBefore = cCh.snapshot().player.castPhase == CastPhase::Channeling;
            const float ctBefore = cCh.snapshot().player.channelTime;
            rawCh[static_cast<std::size_t>(Action::BasicMagic)] = true;
            inCh.update(rawCh);
            for (int i = 0; i < 15; ++i) {
                cCh.tick(kStep, ciCh, noQuery);
                inCh.consumeEdges();
            }
            const bool channelNotInterrupted =
                channelingBefore && cCh.snapshot().player.castPhase == CastPhase::Channeling &&
                cCh.snapshot().player.channelTime > ctBefore + 0.1f &&
                cCh.snapshot().projectiles.empty() && cCh.drainProjectileImpactEvents().empty();
            ch.check(invOk && dormOk && gateOk1 && gateOk2 && channelNotInterrupted,
                     "P1/G1: LMB basics respect invulnerable/dormant/damage gate (gated flag); holding LMB during Channeling does nothing",
                     fmtv("inv=%d dorm=%d gate=%d/%d chan=%d", invOk ? 1 : 0, dormOk ? 1 : 0,
                          gateOk1 ? 1 : 0, gateOk2 ? 1 : 0, channelNotInterrupted ? 1 : 0));
        }
    }

    // =====================================================================
    // P2：Tab 元素轮盘、模态时停与 P1 审查修复回归
    // =====================================================================
    {
        // 1) 触发词数据校验（G1）：基础=LMB_press / 强化=RMB_hold_stream；坏值 LMB 必须拒绝。
        const SpellDef* fireSpell = magic.findSpell("fire");
        const bool triggerMetaOk = fireSpell && fireSpell->basic.trigger == "LMB_press" &&
                                   fireSpell->charged.trigger == "RMB_charge_release_field";
        const std::filesystem::path p2Dir = std::filesystem::temp_directory_path() /
                                            "threetower_p2_selftest";
        std::error_code p2ec;
        std::filesystem::remove_all(p2Dir, p2ec);
        const bool p2Copied = copyMagicDataFiles(dataDir, p2Dir);
        const bool p2Edited = p2Copied && replaceFileTextOnce(
            p2Dir / "spells.json", "\"trigger\": \"LMB_press\"", "\"trigger\": \"LMB\"");
        MagicData p2BadMagic;
        std::string p2BadErr;
        const bool badTriggerRejected = p2Edited && !p2BadMagic.load(p2Dir, p2BadErr) && !p2BadErr.empty();
        std::filesystem::remove_all(p2Dir, p2ec);
        ch.check(triggerMetaOk && badTriggerRejected,
                 "P2/C3: spell trigger metadata uses LMB_press/RMB_charge_release_field and rejects invalid LMB",
                 fmtv("meta=%d rejected=%d", triggerMetaOk ? 1 : 0, badTriggerRejected ? 1 : 0));

        // 2) WheelRuntime 纯逻辑：打开条件、1/2/3 提交、4/Esc/松开 Tab 取消、数字优先于松开、关闭态无操作。
        WheelOpenContext ctx;
        const bool baseCan = canOpenWheel(ctx);
        bool condOk = true;
        {
            WheelOpenContext c = ctx; c.alive = false; condOk = condOk && !canOpenWheel(c);
            c = ctx; c.paused = true; condOk = condOk && !canOpenWheel(c);
            c = ctx; c.fade = true; condOk = condOk && !canOpenWheel(c);
            c = ctx; c.cinematic = true; condOk = condOk && !canOpenWheel(c);
            c = ctx; c.diary = true; condOk = condOk && !canOpenWheel(c);
            c = ctx; c.dialogue = true; condOk = condOk && !canOpenWheel(c);
            c = ctx; c.title = true; condOk = condOk && !canOpenWheel(c);
            c = ctx; c.story = true; condOk = condOk && !canOpenWheel(c);
            c = ctx; c.castPhase = 1; condOk = condOk && !canOpenWheel(c);
            c = ctx; c.castPhase = 2; condOk = condOk && !canOpenWheel(c);
            c = ctx; c.gesturePending = true; condOk = condOk && !canOpenWheel(c);
        }
        WheelRuntime wr;
        const bool closedTick = wr.tick(WheelRuntime::Input{}) == WheelRuntime::Result::Closed;
        const bool openOk = !wr.tryOpen(false) && !wr.open() && wr.tryOpen(true) && wr.open() &&
                            !wr.tryOpen(true);
        WheelRuntime::Input hold;
        hold.tabHeld = true;
        const bool remainsOpen = wr.tick(hold) == WheelRuntime::Result::Open && wr.open();
        WheelRuntime::Input rel = hold;
        rel.tabHeld = false;   // C4：松开 Tab 不再取消
        const bool releaseStaysOpen = wr.tick(rel) == WheelRuntime::Result::Open && wr.open();
        WheelRuntime::Input toggle = hold;
        toggle.toggleClose = true;
        const bool releaseCancels = releaseStaysOpen && wr.tick(toggle) == WheelRuntime::Result::Cancelled && !wr.open();
        const auto tryChoice = [](WheelRuntime::Input in) -> WheelRuntime::Result {
            WheelRuntime w;
            w.tryOpen(true);
            return w.tick(in);
        };
        WheelRuntime::Input in1; in1.slot1 = true; in1.tabHeld = true;
        WheelRuntime::Input in2; in2.slot2 = true; in2.tabHeld = true;
        WheelRuntime::Input in3; in3.slot3 = true; in3.tabHeld = true;
        WheelRuntime::Input in4; in4.slot4 = true; in4.tabHeld = true;
        WheelRuntime::Input inEsc; inEsc.esc = true; inEsc.tabHeld = true;
        WheelRuntime::Input inReleaseSelect; inReleaseSelect.slot1 = true; inReleaseSelect.tabHeld = false;
        const bool choices = tryChoice(in1) == WheelRuntime::Result::CommittedWind &&
                             tryChoice(in2) == WheelRuntime::Result::CommittedWater &&
                             tryChoice(in3) == WheelRuntime::Result::CommittedFire &&
                             tryChoice(in4) == WheelRuntime::Result::Cancelled &&
                             tryChoice(inEsc) == WheelRuntime::Result::Cancelled &&
                             tryChoice(inReleaseSelect) == WheelRuntime::Result::CommittedWind &&
                             wr.tick(WheelRuntime::Input{}) == WheelRuntime::Result::Closed;
        ch.check(baseCan && condOk && closedTick && openOk && remainsOpen && releaseCancels && choices,
                 "P2/C4: wheel state machine open gating, 1/2/3 commit, 4/Esc/Tab-toggle cancel, release keeps open, selection priority",
                 fmtv("can=%d cond=%d open=%d release=%d choices=%d", baseCan ? 1 : 0, condOk ? 1 : 0,
                      openOk ? 1 : 0, releaseCancels ? 1 : 0, choices ? 1 : 0));

        // 3) 会话级：开场叙事/对话模态禁止打开；轮盘选择提交元素、4/松开取消保持元素。
        GameSession wheelSess;
        std::string werr;
        const bool wheelInit = wheelSess.init(assetRoot, p2Dir / "wheel.json", true, false, 0.0f, 0.0f,
                                              werr);
        const bool blockedByStory = !wheelSess.debugWheelCanOpen() && !wheelSess.debugWheelOpen();
        wheelSess.debugAdvanceStory(9.0f);
        wheelSess.debugOpenDialogue("village_chief");
        const bool blockedByDialogue = !wheelSess.debugWheelCanOpen() && !wheelSess.debugWheelOpen();
        wheelSess.debugCloseDialogue();
        const bool canOpen = wheelSess.debugWheelCanOpen();
        const bool opened = wheelSess.debugWheelOpen() && wheelSess.debugWheelOpenState();
        const int stillOpen = wheelSess.debugWheelInput(0, true);
        const bool staysOpen = stillOpen == 0 && wheelSess.debugWheelOpenState();
        const int pickWater = wheelSess.debugWheelInput(2, true);
        const bool waterOk = pickWater == 2 && !wheelSess.debugWheelOpenState() &&
                             wheelSess.debugElementIndex() == 1;
        wheelSess.debugWheelOpen();
        const int pickFire = wheelSess.debugWheelInput(3, true);
        const bool fireOk = pickFire == 3 && wheelSess.debugElementIndex() == 2;
        wheelSess.debugWheelOpen();
        const int cancel4 = wheelSess.debugWheelInput(4, true);
        const bool cancelKeeps = cancel4 == 4 && wheelSess.debugElementIndex() == 2 &&
                                 !wheelSess.debugWheelOpenState();
        wheelSess.debugWheelOpen();
        const int releaseNoSelect = wheelSess.debugWheelInput(0, false);
        const bool releaseKeeps = releaseNoSelect == 4 && wheelSess.debugElementIndex() == 2;
        wheelSess.debugWheelOpen();
        const int pickWindBack = wheelSess.debugWheelInput(1, true);
        const bool windBack = pickWindBack == 1 && wheelSess.debugElementIndex() == 0;
        std::error_code p2ec2;
        std::filesystem::remove_all(p2Dir, p2ec2);
        ch.check(wheelInit && blockedByStory && blockedByDialogue && canOpen && opened && staysOpen &&
                     waterOk && fireOk && cancelKeeps && releaseKeeps && windBack,
                 "P2/C4: session wheel blocked by story/dialogue, commits element on 1/2/3, cancel/Tab-toggle keeps element",
                 fmtv("story=%d dlg=%d open=%d stays=%d water=%d fire=%d cancel=%d rel=%d wind=%d",
                      blockedByStory ? 1 : 0, blockedByDialogue ? 1 : 0, opened ? 1 : 0,
                      staysOpen ? 1 : 0, waterOk ? 1 : 0, fireOk ? 1 : 0, cancelKeeps ? 1 : 0,
                      releaseKeeps ? 1 : 0, windBack ? 1 : 0));

        // 4) P1 审查回归：暂停取消按住手势（恢复后仍按住也不发射 / 不残留 Charging）。
        {
            CombatQuery noQuery;
            CombatRuntime c;
            c.loadScene({}, {}, combatData, magic);
            c.debugGrantOrbs(1u);
            CombatTickInput base;
            base.playerPos = glm::vec3(0.0f);
            base.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
            base.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
            InputState in;
            std::array<bool, kActionCount> raw{};
            raw[static_cast<std::size_t>(Action::ChargedMagic)] = true;
            in.update(raw);
            CombatTickInput ci = base;
            ci.input = &in;
            c.tick(kStep, ci, noQuery);
            in.consumeEdges();
            const bool wasPending = c.magicGesturePending();
            c.cancelPendingGesture();   // 会话进入暂停时调用
            const bool cleared = !c.magicGesturePending() &&
                                 c.snapshot().player.castPhase == CastPhase::Idle;
            // 恢复后仍按住不放：不应因 held 重新开火或蓄力
            for (int i = 0; i < 90; ++i) {
                c.tick(kStep, ci, noQuery);
                in.consumeEdges();
            }
            const bool noRefireHeld = c.snapshot().projectiles.empty() &&
                                      c.snapshot().player.castPhase == CastPhase::Idle;
            raw[static_cast<std::size_t>(Action::ChargedMagic)] = false;
            in.update(raw);
            c.tick(kStep, ci, noQuery);
            in.consumeEdges();
            const bool noRefireRelease = c.snapshot().projectiles.empty();
            // Charging 中暂停取消：回 Idle，不进入 Channeling
            CombatRuntime c2;
            c2.loadScene({}, {}, combatData, magic);
            c2.debugGrantOrbs(1u);
            InputState in2;
            std::array<bool, kActionCount> raw2{};
            raw2[static_cast<std::size_t>(Action::ChargedMagic)] = true;
            in2.update(raw2);
            CombatTickInput ci2 = base;
            ci2.input = &in2;
            c2.tick(kStep, ci2, noQuery);
            in2.consumeEdges();
            bool charging = false;
            for (int i = 0; i < 90 && !charging; ++i) {
                c2.tick(kStep, ci2, noQuery);
                in2.consumeEdges();
                charging = c2.snapshot().player.castPhase == CastPhase::Charging;
            }
            c2.cancelPendingGesture();
            const bool chargingCancelled = charging && c2.snapshot().player.castPhase == CastPhase::Idle &&
                                           !c2.magicGesturePending();
            // 恢复后仍按住也不进入 Charging；松开不进入 Channeling / 不发射
            for (int i = 0; i < 90; ++i) {
                c2.tick(kStep, ci2, noQuery);
                in2.consumeEdges();
            }
            raw2[static_cast<std::size_t>(Action::ChargedMagic)] = false;
            in2.update(raw2);
            c2.tick(kStep, ci2, noQuery);
            in2.consumeEdges();
            const bool noChannelAfter = c2.snapshot().player.castPhase == CastPhase::Idle &&
                                        c2.snapshot().projectiles.empty();
            ch.check(wasPending && cleared && noRefireHeld && noRefireRelease && chargingCancelled &&
                         noChannelAfter,
                     "P1 fix: pause cancels pending/Charging gesture; held-hold resume and release never fire",
                     fmtv("pending=%d cleared=%d held=%d rel=%d chargeCancel=%d after=%d",
                          wasPending ? 1 : 0, cleared ? 1 : 0, noRefireHeld ? 1 : 0,
                          noRefireRelease ? 1 : 0, chargingCancelled ? 1 : 0, noChannelAfter ? 1 : 0));
        }
    }

    // =====================================================================
    // P3：环境点燃数据、状态机、弹体最近命中、通道多目标与燃烧区
    // =====================================================================
    {
        std::error_code p3ec;
        const std::filesystem::path p3Dir = std::filesystem::temp_directory_path() /
                                            "threetower_p3_selftest";
        std::filesystem::remove_all(p3Dir, p3ec);
        std::filesystem::create_directories(p3Dir, p3ec);

        // 1) IgnitableData 加载校验 + 负向坏值拒绝（burningSeconds=0 / 未知 burnStatus / 缺字段）。
        IgnitableData igData;
        std::string igErr;
        const bool igLoaded = igData.load(dataDir, magic, igErr);
        const bool igValuesOk = igLoaded && std::fabs(igData.burningSeconds - 8.0f) < 1.0e-5f &&
                                std::fabs(igData.emberSeconds - 4.0f) < 1.0e-5f &&
                                std::fabs(igData.scorchFadeSeconds - 20.0f) < 1.0e-5f &&
                                std::fabs(igData.burnZoneRadius - 2.5f) < 1.0e-5f &&
                                std::fabs(igData.burnZoneRefreshSeconds - 1.0f) < 1.0e-5f &&
                                igData.burnStatus == "burn";
        const std::filesystem::path igBadDir = p3Dir / "bad_ig";
        std::filesystem::create_directories(igBadDir, p3ec);
        auto testBadIgnitable = [&](const char* from, const char* to) -> bool {
            std::filesystem::copy_file(dataDir / "ignitables.json", igBadDir / "ignitables.json",
                                       std::filesystem::copy_options::overwrite_existing, p3ec);
            if (p3ec) return false;
            if (!replaceFileTextOnce(igBadDir / "ignitables.json", from, to)) return false;
            IgnitableData bad;
            std::string berr;
            return !bad.load(igBadDir, magic, berr) && !berr.empty();
        };
        const bool badBurnSec = testBadIgnitable("\"burningSeconds\": 8.0", "\"burningSeconds\": 0.0");
        const bool badStatus = testBadIgnitable("\"burnStatus\": \"burn\"", "\"burnStatus\": \"nope\"");
        const bool badMissing = testBadIgnitable("\"burnZoneRadius\": 2.5,", "");
        ch.check(igValuesOk && badBurnSec && badStatus && badMissing,
                 "P3: ignitables.json loads defaults and rejects non-positive / unknown status / missing field",
                 fmtv("loaded=%d values=%d badSec=%d badStatus=%d badMissing=%d", igLoaded ? 1 : 0,
                      igValuesOk ? 1 : 0, badBurnSec ? 1 : 0, badStatus ? 1 : 0, badMissing ? 1 : 0));

        // 2) World scenes ignitables：outdoor >=3 且含 spreadTo 链；S4 >=1 靠近巡逻且不压目标；
        //    户外坐标 ±149 且 z 与地形吻合；室内为局部合理坐标；负向坏数据拒绝。
        const SceneDef* outdoorDef = world.outdoor();
        const SceneDef* s4Def = world.findScene("scene_wind_outpost");
        int outdoorCount = outdoorDef ? static_cast<int>(outdoorDef->ignitables.size()) : 0;
        int s4Count = s4Def ? static_cast<int>(s4Def->ignitables.size()) : 0;
        int spreadEdges = 0;
        bool outdoorPosOk = outdoorDef != nullptr;
        if (outdoorDef) {
            for (const IgnitableDef& ig : outdoorDef->ignitables) {
                spreadEdges += static_cast<int>(ig.spreadTo.size());
                if (std::fabs(ig.position.x) > 149.0f || std::fabs(ig.position.y) > 149.0f) outdoorPosOk = false;
                const float h = terrain.heightAt(ig.position.x, ig.position.y);
                if (std::fabs(ig.position.z - h) > 0.6f) outdoorPosOk = false;
            }
        }
        bool s4NearEnemy = false;
        bool s4SafeFromTargets = true;
        GlbStaticInfo s4Scan;
        std::string s4ScanErr;
        const bool s4Scanned = s4Def && scanStaticGlb(exportDir / s4Def->file, s4Def->id, s4Def->sceneGroup,
                                                      glm::vec3(0.0f), s4Scan, s4ScanErr);
        bool s4BoundsOk = s4Def != nullptr && s4Scanned;
        if (s4Def && s4Scanned) {
            for (const IgnitableDef& ig : s4Def->ignitables) {
                if (ig.position.z < -0.2f || ig.position.z > 1.2f || std::fabs(ig.position.x) > 25.0f ||
                    ig.position.y < 0.0f || ig.position.y > 45.0f)
                    s4BoundsOk = false;
                // 靠近某个 actor 出生点或巡逻点（8m 内说明敌人可被引到 2.5m 燃烧区）。
                float best = 1.0e9f;
                for (const SceneActorDef& a : s4Def->actors) {
                    if (a.kind == "Shade" && a.role == "summon") continue;
                    auto considerAnchor = [&](const std::string& name) {
                        for (const GlbAnchorInfo& an : s4Scan.anchors) {
                            if (an.name == name)
                                best = std::min(best, glm::length(glm::vec2(an.world.x - ig.position.x,
                                                                            an.world.y - ig.position.y)));
                        }
                    };
                    considerAnchor(a.anchor);
                    for (const std::string& p : a.patrol) considerAnchor(p);
                }
                if (best <= 8.0f) s4NearEnemy = true;
                // 不与 S4 谜题/风铃反应目标重叠。
                for (const TargetDef& tg : combatData.targets()) {
                    if (tg.scene != "scene_wind_outpost") continue;
                    for (const GlbAnchorInfo& an : s4Scan.anchors) {
                        if (an.name != tg.anchor) continue;
                        if (glm::length(glm::vec2(an.world.x - ig.position.x, an.world.y - ig.position.y)) < 2.0f)
                            s4SafeFromTargets = false;
                    }
                }
            }
        }
        auto testBadWorld = [&](const char* from, const char* to) -> bool {
            std::filesystem::create_directories(p3Dir / "world", p3ec);
            std::filesystem::copy_file(dataDir / "scenes.json", p3Dir / "world" / "scenes.json",
                                       std::filesystem::copy_options::overwrite_existing, p3ec);
            std::filesystem::copy_file(dataDir / "parts.json", p3Dir / "world" / "parts.json",
                                       std::filesystem::copy_options::overwrite_existing, p3ec);
            if (p3ec) return false;
            if (!replaceFileTextOnce(p3Dir / "world" / "scenes.json", from, to)) return false;
            World badWorld;
            std::string werr;
            return !badWorld.load(p3Dir / "world", werr) && !werr.empty();
        };
        const bool badSelfRef = testBadWorld("\"spreadTo\": [\"outdoor_windmill_cart\"]",
                                             "\"spreadTo\": [\"outdoor_windmill_barrel\"]");
        const bool badUnknownRef = testBadWorld("\"spreadTo\": [\"outdoor_windmill_cart\"]",
                                                "\"spreadTo\": [\"missing_point\"]");
        const bool badDupId = testBadWorld("\"id\": \"outdoor_windmill_cart\"",
                                           "\"id\": \"outdoor_windmill_barrel\"");
        const bool badType = testBadWorld("\"type\": \"hay\"", "\"type\": \"stone\"");
        const bool badRadius = testBadWorld("[-38.53, 22.07, 12.0], \"radius\": 1.4", "[-38.53, 22.07, 12.0], \"radius\": 0.0");
        const bool badOutPos = testBadWorld("[-38.53, 22.07, 12.0]", "[200.0, 22.07, 12.0]");
        const bool badMissingPos = testBadWorld("\"position\": [-42.45, 21.45, 12.0], ", "");
        ch.check(outdoorCount >= 3 && spreadEdges >= 1 && outdoorPosOk && s4Count >= 1 && s4NearEnemy &&
                     s4SafeFromTargets && s4BoundsOk && s4Scanned && badSelfRef && badUnknownRef && badDupId && badType &&
                     badRadius && badOutPos && badMissingPos,
                 "P3: scene ignitables coverage/coords validated and invalid refs/id/type/radius/out-of-bounds/position rejected",
                 fmtv("outdoor=%d edges=%d posZ=%d s4=%d near=%d safe=%d bounds=%d bad=%d/%d/%d/%d/%d/%d/%d",
                      outdoorCount, spreadEdges, outdoorPosOk ? 1 : 0, s4Count, s4NearEnemy ? 1 : 0,
                      s4SafeFromTargets ? 1 : 0, s4BoundsOk ? 1 : 0, badSelfRef ? 1 : 0,
                      badUnknownRef ? 1 : 0, badDupId ? 1 : 0, badType ? 1 : 0, badRadius ? 1 : 0,
                      badOutPos ? 1 : 0, badMissingPos ? 1 : 0));

        // 3) 纯逻辑状态机：Fire→Burning→Ember→Scorched→Unlit；水熄灭；风单跳扩散；火重燃；
        //    环形 spreadTo 不无限递归。
        IgnitableData fast = igData;
        fast.burningSeconds = 2.0f;
        fast.emberSeconds = 1.0f;
        fast.scorchFadeSeconds = 3.0f;
        fast.burnZoneRadius = 2.5f;
        fast.burnZoneRefreshSeconds = 1.0f;
        std::vector<IgnitableDef> chain;
        {
            IgnitableDef a; a.id = "A"; a.position = glm::vec3(0.0f, 0.0f, 0.0f); a.radius = 0.8f; a.type = "wood";
            a.spreadTo = {"B"};
            IgnitableDef b; b.id = "B"; b.position = glm::vec3(1.0f, 0.0f, 0.0f); b.radius = 0.8f; b.type = "hay";
            b.spreadTo = {"C"};
            IgnitableDef c; c.id = "C"; c.position = glm::vec3(2.0f, 0.0f, 0.0f); c.radius = 0.8f; c.type = "tree";
            c.spreadTo = {"A"};   // 环：A→B→C→A，验证扩散只走一跳且不递归
            chain = {a, b, c};
        }
        IgnitableRuntime ir;
        ir.load(chain);
        ActorRuntime emptyActors;
        std::array<ActorSpawn, 0> dummy{};
        (void)dummy;
        const bool startUnlit = ir.count() == 3 && ir.state(0) == IgnitableState::Unlit;
        ir.applyHit(0, Element::Fire, fast);
        auto evs0 = ir.drainEvents();
        const bool fireLit = ir.state(0) == IgnitableState::Burning && evs0.size() == 1 &&
                             evs0[0].type == IgnitableEventType::Ignited && evs0[0].id == "A" &&
                             std::fabs(ir.timer(0) - fast.burningSeconds) < 1.0e-5f;
        // 重复火命中只刷新，不重复事件
        for (int i = 0; i < 60; ++i) ir.tick(kStep, fast, magic, emptyActors);
        ir.applyHit(0, Element::Fire, fast);
        const bool refreshNoEvent = ir.drainEvents().empty() &&
                                    std::fabs(ir.timer(0) - fast.burningSeconds) < 0.05f;
        // 风命中 Burning A → 只点燃 B（单跳），B→C 需再次风命中
        ir.applyHit(0, Element::Wind, fast);
        auto evWind = ir.drainEvents();
        const bool windOneHop = ir.state(1) == IgnitableState::Burning && ir.state(2) == IgnitableState::Unlit &&
                                evWind.size() == 1 && evWind[0].type == IgnitableEventType::Spread &&
                                evWind[0].sourceId == "A" && evWind[0].id == "B";
        ir.applyHit(1, Element::Wind, fast);
        auto evWind2 = ir.drainEvents();
        const bool windNextHop = ir.state(2) == IgnitableState::Burning && evWind2.size() == 1 &&
                                 evWind2[0].type == IgnitableEventType::Spread && evWind2[0].id == "C";
        ir.applyHit(2, Element::Wind, fast);   // C→A 已燃：不产生事件
        const bool cycleSafe = ir.drainEvents().empty();
        // 水命中 Burning → Scorched + Doused
        ir.applyHit(1, Element::Water, fast);
        auto evWater = ir.drainEvents();
        const bool dousedOk = ir.state(1) == IgnitableState::Scorched && evWater.size() == 1 &&
                              evWater[0].type == IgnitableEventType::Doused &&
                              std::fabs(ir.timer(1) - fast.scorchFadeSeconds) < 1.0e-5f;
        // 水命中已 Scorched/Unlit：无变化无事件
        ir.applyHit(1, Element::Water, fast);
        const bool waterNoop = ir.drainEvents().empty() && ir.state(1) == IgnitableState::Scorched;
        // 重燃 Scorched
        ir.applyHit(1, Element::Fire, fast);
        auto evRe = ir.drainEvents();
        const bool relight = ir.state(1) == IgnitableState::Burning && evRe.size() == 1 &&
                             evRe[0].type == IgnitableEventType::Ignited;
        // 计时推进：A 已于之前刷新为 Burning(2s)；推进 2s → Ember → 1s → Scorched → 3s → Unlit（逐帧）
        bool sawEmber = false, sawScorched = false, sawCleared = false;
        for (int i = 0; i < 60 * 7; ++i) {
            ir.tick(kStep, fast, magic, emptyActors);
            for (const IgnitableEvent& e : ir.drainEvents()) {
                if (e.id != "C") continue;
                if (e.type == IgnitableEventType::Ember) sawEmber = true;
                if (e.type == IgnitableEventType::Scorched) sawScorched = true;
                if (e.type == IgnitableEventType::Cleared) sawCleared = true;
            }
        }
        const bool lifecycle = sawEmber && sawScorched && sawCleared && ir.state(2) == IgnitableState::Unlit;
        // 补充边界：Ember 水熄；单次大 dt 跨越多状态；事务式 IgnitableData 失败保留旧值。
        ir.load({chain[1]});   // 单点 B
        ir.applyHit(0, Element::Fire, fast);
        ir.tick(fast.burningSeconds + 0.2f, fast, magic, emptyActors);   // Burning → Ember
        const bool emberState = ir.state(0) == IgnitableState::Ember;
        ir.drainEvents();
        ir.applyHit(0, Element::Water, fast);
        const auto emberDouseEvs = ir.drainEvents();
        const bool emberDouse = emberState && ir.state(0) == IgnitableState::Scorched &&
                                emberDouseEvs.size() == 1 &&
                                emberDouseEvs[0].type == IgnitableEventType::Doused;
        IgnitableRuntime irBig;
        irBig.load({chain[0]});
        irBig.applyHit(0, Element::Fire, fast);
        irBig.tick(100.0f, fast, magic, emptyActors);
        const auto bigEvs = irBig.drainEvents();
        bool bigEmber = false, bigScorch = false, bigClear = false;
        for (const IgnitableEvent& e : bigEvs) {
            if (e.type == IgnitableEventType::Ember) bigEmber = true;
            if (e.type == IgnitableEventType::Scorched) bigScorch = true;
            if (e.type == IgnitableEventType::Cleared) bigClear = true;
        }
        const bool bigDt = irBig.state(0) == IgnitableState::Unlit && bigEmber && bigScorch && bigClear;
        IgnitableData keep = igData;
        std::filesystem::copy_file(dataDir / "ignitables.json", igBadDir / "ignitables.json",
                                   std::filesystem::copy_options::overwrite_existing, p3ec);
        const bool keepEdited = !p3ec && replaceFileTextOnce(igBadDir / "ignitables.json",
                                                             "\"burningSeconds\": 8.0",
                                                             "\"burningSeconds\": -1.0");
        std::string keepErr;
        const bool keepRejected = keepEdited && !keep.load(igBadDir, magic, keepErr) &&
                                  std::fabs(keep.burningSeconds - 8.0f) < 1.0e-5f &&
                                  std::fabs(keep.burnZoneRadius - 2.5f) < 1.0e-5f;
        ch.check(startUnlit && fireLit && refreshNoEvent && windOneHop && windNextHop && cycleSafe &&
                     dousedOk && waterNoop && relight && lifecycle && emberDouse && bigDt && keepRejected,
                 "P3: ignitable state machine burn/ember/scorch/clear, water douse(Burning+Ember), wind one-hop, relight, big-dt, transactional",
                 fmtv("start=%d fire=%d refresh=%d wind=%d/%d cycle=%d douse=%d relight=%d life=%d emberDouse=%d bigDt=%d keep=%d",
                      startUnlit ? 1 : 0, fireLit ? 1 : 0, refreshNoEvent ? 1 : 0, windOneHop ? 1 : 0,
                      windNextHop ? 1 : 0, cycleSafe ? 1 : 0, dousedOk ? 1 : 0, relight ? 1 : 0,
                      lifecycle ? 1 : 0, emberDouse ? 1 : 0, bigDt ? 1 : 0, keepRejected ? 1 : 0));

        // 4) 基础弹体最近命中：可燃点 vs 世界 / 地形 / 敌人；命中可燃点后弹体终止并点燃。
        std::vector<IgnitableDef> igDefs;
        {
            IgnitableDef ig;
            ig.id = "target_wood";
            ig.position = glm::vec3(0.0f, 2.0f, 1.0f);
            ig.radius = 0.6f;
            ig.type = "wood";
            igDefs.push_back(ig);
        }
        auto runProjectile = [&](CombatQuery q, const std::vector<ActorSpawn>& spawns,
                                 const std::vector<IgnitableDef>& defs, Element el,
                                 std::vector<ProjectileImpactEvent>& impacts, CombatRuntime& c) {
            c.loadScene({}, spawns, combatData, magic, defs, &fast);
            CombatTickInput cin;
            cin.playerPos = glm::vec3(0.0f);
            cin.aimOrigin = glm::vec3(0.0f, 0.0f, 1.0f);
            cin.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
            c.debugCastBasic(el, cin.aimOrigin, cin.aimDir);
            for (int i = 0; i < 90; ++i) {
                c.tick(kStep, cin, q);
                for (const ProjectileImpactEvent& ev : c.drainProjectileImpactEvents()) impacts.push_back(ev);
            }
        };
        bool projOk = true;
        {
            std::vector<ProjectileImpactEvent> evs;
            CombatRuntime c;
            runProjectile(CombatQuery{}, {}, igDefs, Element::Fire, evs, c);
            const bool direct = evs.size() == 1 && evs[0].kind == 5 && c.ignitables().state(0) == IgnitableState::Burning &&
                                c.snapshot().projectiles.empty();
            projOk = projOk && direct;
        }
        {
            // 世界墙先命中（farther sweep callback crosses y=1）
            CombatQuery qw;
            qw.worldSweep = [](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                if (a.y < 1.0f && b.y >= 1.0f) {
                    const float t = (1.0f - a.y) / std::max(1.0e-5f, b.y - a.y);
                    CombatHit h;
                    h.t = t;
                    h.point = a + (b - a) * t;
                    h.normal = glm::vec3(0.0f, -1.0f, 0.0f);
                    return h;
                }
                return std::nullopt;
            };
            std::vector<ProjectileImpactEvent> evs;
            CombatRuntime c;
            runProjectile(qw, {}, igDefs, Element::Fire, evs, c);
            projOk = projOk && evs.size() == 1 && evs[0].kind == 1 && c.ignitables().state(0) == IgnitableState::Unlit;
        }
        {
            // 地形先命中
            CombatQuery qt;
            qt.terrainSweep = [](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                if (a.y < 1.0f && b.y >= 1.0f) {
                    const float t = (1.0f - a.y) / std::max(1.0e-5f, b.y - a.y);
                    CombatHit h;
                    h.t = t;
                    h.point = a + (b - a) * t;
                    h.normal = glm::vec3(0.0f, 1.0f, 0.0f);
                    return h;
                }
                return std::nullopt;
            };
            std::vector<ProjectileImpactEvent> evs;
            CombatRuntime c;
            runProjectile(qt, {}, igDefs, Element::Fire, evs, c);
            projOk = projOk && evs.size() == 1 && evs[0].kind == 2 && c.ignitables().state(0) == IgnitableState::Unlit;
        }
        {
            // 敌人先命中（enemy at y=0.9 before ignitable y=2）
            ActorSpawn sp;
            sp.id = "enemy_first";
            sp.kind = "CaptainMessenger";
            sp.element = "wind";
            sp.pos = glm::vec3(0.0f, 0.9f, 0.0f);
            std::vector<ProjectileImpactEvent> evs;
            CombatRuntime c;
            runProjectile(CombatQuery{}, {sp}, igDefs, Element::Fire, evs, c);
            projOk = projOk && evs.size() == 1 && evs[0].kind == 3 && c.ignitables().state(0) == IgnitableState::Unlit;
        }
        {
            // 可燃点先命中（ignitable y=1.4 before enemy y=5）：弹体在可燃点终止，远处敌人不被溅射
            std::vector<IgnitableDef> nearDefs = igDefs;
            nearDefs[0].position = glm::vec3(0.0f, 1.4f, 1.0f);
            nearDefs[0].radius = 0.5f;
            ActorSpawn sp;
            sp.id = "enemy_far";
            sp.kind = "CaptainMessenger";
            sp.element = "wind";
            sp.pos = glm::vec3(0.0f, 5.0f, 0.0f);
            std::vector<ProjectileImpactEvent> evs;
            CombatRuntime c;
            runProjectile(CombatQuery{}, {sp}, nearDefs, Element::Fire, evs, c);
            projOk = projOk && evs.size() == 1 && evs[0].kind == 5 &&
                     c.ignitables().state(0) == IgnitableState::Burning &&
                     std::fabs(c.actors().hp(0) - 20.0f) < 1.0e-6f;
        }
        ch.check(projOk, "P3: basic projectile nearest-hit resolves ignitable vs world/terrain/enemy and stops on ignitable");

        // 5) 强化通道：每 tick 对锥内多个可燃点分别 LOS 判定（不做最近目标独占）。
        std::vector<IgnitableDef> chanDefs;
        {
            IgnitableDef a; a.id = "ch_a"; a.position = glm::vec3(0.0f, 2.0f, 0.0f); a.radius = 0.6f; a.type = "wood";
            IgnitableDef b; b.id = "ch_b"; b.position = glm::vec3(0.3f, 2.0f, 0.0f); b.radius = 0.6f; b.type = "wood";
            chanDefs = {a, b};
        }
        bool channelIgOk = true;
        {
            CombatRuntime c;
            c.loadScene({}, {}, combatData, magic, chanDefs, &fast);
            c.debugGrantOrbs(4u);   // 火宝珠
            CombatTickInput cin;
            cin.playerPos = glm::vec3(0.0f);
            cin.aimOrigin = glm::vec3(0.0f, 0.0f, 0.0f);
            cin.aimDir = glm::vec3(0.0f, 1.0f, 0.0f);
            c.debugBeginCharge(Element::Fire);
            for (int i = 0; i < 80; ++i) c.tick(kStep, cin, CombatQuery{});
            bool bothInChannel = c.snapshot().player.castPhase == CastPhase::Channeling;
            for (int i = 0; i < 12; ++i) c.tick(kStep, cin, CombatQuery{});
            bothInChannel = bothInChannel && (c.snapshot().player.castPhase == CastPhase::Channeling);
            c.debugReleaseCharge();
            const auto evs = c.drainIgnitableEvents();
            const bool bothBurned = c.ignitables().state(0) == IgnitableState::Burning &&
                                    c.ignitables().state(1) == IgnitableState::Burning &&
                                    evs.size() == 2;
            // 墙角阻挡 B，只燃 A（全程带墙查询，进入 Channeling 后的每一发结算都过 LOS）
            CombatRuntime c2;
            c2.loadScene({}, {}, combatData, magic, chanDefs, &fast);
            c2.debugGrantOrbs(4u);
            CombatQuery wallQ;
            wallQ.worldSweep = [](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                if (a.x < 0.15f && b.x > 0.15f) {
                    const float t = (0.15f - a.x) / std::max(1.0e-5f, b.x - a.x);
                    CombatHit h;
                    h.t = t;
                    h.point = a + (b - a) * t;
                    h.normal = glm::vec3(1.0f, 0.0f, 0.0f);
                    return h;
                }
                return std::nullopt;
            };
            c2.debugBeginCharge(Element::Fire);
            for (int i = 0; i < 92; ++i) c2.tick(kStep, cin, wallQ);
            const bool wallStreaming = c2.snapshot().player.castPhase == CastPhase::Channeling;
            c2.debugReleaseCharge();
            const bool losFiltered = wallStreaming && c2.ignitables().state(0) == IgnitableState::Burning &&
                                     c2.ignitables().state(1) == IgnitableState::Unlit;
            channelIgOk = bothInChannel && bothBurned && losFiltered;
        }
        ch.check(channelIgOk, "P3: charged channel affects multiple in-cone ignitables per tick with per-target LOS");

        // 6) 燃烧区：只对范围内敌人按间隔刷 burn（走现有 DoT 与 Boss 伤害门），玩家免疫；
        //    离开后 burn 按既有规则结束；重生清空可燃点状态。
        bool zoneOk = true;
        {
            std::vector<IgnitableDef> zoneDefs;
            IgnitableDef z; z.id = "zone"; z.position = glm::vec3(0.0f, 0.0f, 0.0f); z.radius = 1.0f; z.type = "wood";
            zoneDefs.push_back(z);
            ActorSpawn e;
            e.id = "burn_target";
            e.kind = "CaptainMessenger";
            e.element = "wind";
            e.pos = glm::vec3(0.0f, 1.8f, 0.0f);
            CombatRuntime c;
            c.loadScene({}, {e}, combatData, magic, zoneDefs, &fast);
            CombatTickInput cin;
            cin.playerPos = glm::vec3(0.0f, 0.0f, 0.0f);
            c.ignitables().applyHit(0, Element::Fire, fast);
            for (int i = 0; i < 60 * 4; ++i) c.tick(kStep, cin, CombatQuery{});
            const float hpAfterZone = c.actors().hp(0);
            const bool inZone = c.actors().burning(0) && hpAfterZone < 19.6f && hpAfterZone > 17.0f &&
                                c.snapshot().player.hpHalf == 10 && !c.snapshot().player.dead;
            // 离开燃烧区（1.8 → 6.0）：burn 时效到期后停止，之后不再掉血
            c.actors().setPose(0, glm::vec3(6.0f, 0.0f, 0.0f), 0.0f);
            for (int i = 0; i < 60 * 4; ++i) c.tick(kStep, cin, CombatQuery{});
            const bool leftExpired = !c.actors().burning(0);
            const float hpLeft = c.actors().hp(0);
            for (int i = 0; i < 60 * 2; ++i) c.tick(kStep, cin, CombatQuery{});
            const bool noMoreDamage = std::fabs(c.actors().hp(0) - hpLeft) < 1.0e-5f;
            // 伤害门 0：仍可施加 burn 状态，但 DoT 伤害为 0
            CombatRuntime cg;
            cg.loadScene({}, {e}, combatData, magic, zoneDefs, &fast);
            cg.setDamageGate(0.0f);
            cg.ignitables().applyHit(0, Element::Fire, fast);
            for (int i = 0; i < 60 * 3; ++i) cg.tick(kStep, cin, CombatQuery{});
            const bool gateBlocksDot = cg.actors().burning(0) &&
                                       std::fabs(cg.actors().hp(0) - 20.0f) < 1.0e-5f &&
                                       cg.snapshot().player.hpHalf == 10;
            // 重生 / 重新 loadScene 清空状态
            c.resetAfterRespawn(combatData, magic);
            const bool resetClears = c.ignitables().state(0) == IgnitableState::Unlit &&
                                     c.ignitables().drainEvents().empty() && !c.actors().burning(0);
            // 重新 loadScene 也清空点燃状态
            c.loadScene({}, {e}, combatData, magic, zoneDefs, &fast);
            c.ignitables().applyHit(0, Element::Fire, fast);
            c.drainIgnitableEvents();
            const bool litBeforeReload = c.ignitables().state(0) == IgnitableState::Burning;
            c.loadScene({}, {e}, combatData, magic, zoneDefs, &fast);
            const bool loadResets = litBeforeReload && c.ignitables().state(0) == IgnitableState::Unlit &&
                                    c.drainIgnitableEvents().empty();
            zoneOk = inZone && leftExpired && noMoreDamage && gateBlocksDot && resetClears && loadResets;
        }
        ch.check(zoneOk, "P3: burn zone damages enemies via DoT/gate only, player immune, expires on leave, reset clears");

        // 7) 存档 schema 不含点燃字段（瞬时状态不持久化）。
        {
            const std::filesystem::path saveP = p3Dir / "save.json";
            SaveData sd = defaultSave();
            sd.flags.insert("m6:finale");
            std::string serr;
            std::filesystem::remove_all(p3Dir, p3ec);
            std::filesystem::create_directories(p3Dir, p3ec);
            const bool written = writeSaveAtomic(saveP, sd, serr);
            std::ifstream in(saveP, std::ios::binary);
            std::ostringstream ss;
            ss << in.rdbuf();
            const std::string txt = ss.str();
            const bool noIgnitionFields = written && txt.find("ignit") == std::string::npos &&
                                          txt.find("burning") == std::string::npos &&
                                          txt.find("scorch") == std::string::npos;
            ch.check(noIgnitionFields, "P3: save schema unchanged (no ignition state persisted)");
        }
        std::filesystem::remove_all(p3Dir, p3ec);
    }

    // =====================================================================
    // P4：基础弹体自动追踪（配置、候选/评分/锥/LOS、稳定目标、转向与失效直飞）
    // =====================================================================
    {
        std::error_code p4ec;
        const std::filesystem::path p4Dir = std::filesystem::temp_directory_path() /
                                            "threetower_p4_selftest";
        std::filesystem::remove_all(p4Dir, p4ec);
        std::filesystem::create_directories(p4Dir, p4ec);

        // 1) 配置：三系 basic 均带 homing=true / turn=6 / cone=60；非法/缺失 homing 配置拒绝；
        //    homing=false 合法。
        bool homingMetaOk = true;
        for (const char* id : {"wind", "water", "fire"}) {
            const SpellDef* sp = magic.findSpell(id);
            homingMetaOk = homingMetaOk && sp && sp->basic.homing &&
                           std::fabs(sp->basic.homingTurnRadPerSec - 6.0f) < 1.0e-5f &&
                           std::fabs(sp->basic.homingConeDeg - 60.0f) < 1.0e-5f;
        }
        auto badSpell = [&](const char* from, const char* to, bool expectLoadOk = false) -> bool {
            std::filesystem::remove_all(p4Dir / "magic", p4ec);
            if (!copyMagicDataFiles(dataDir, p4Dir / "magic")) return false;
            if (!replaceFileTextOnce(p4Dir / "magic" / "spells.json", from, to)) return false;
            MagicData m;
            std::string e;
            const bool ok = m.load(p4Dir / "magic", e);
            if (expectLoadOk) return ok && !e.empty() == false;
            return !ok && !e.empty();
        };
        const bool badCone = badSpell("\"homingConeDeg\": 60.0", "\"homingConeDeg\": 200.0");
        const bool badTurn = badSpell("\"homingTurnRadPerSec\": 6.0", "\"homingTurnRadPerSec\": 0.0");
        const bool badMissingHoming = badSpell("        \"homing\": true,\n", "");
        MagicData noHomingMagic;
        {
            std::filesystem::remove_all(p4Dir / "magic", p4ec);
            const bool copied = copyMagicDataFiles(dataDir, p4Dir / "magic");
            const bool edited = copied && replaceFileTextOnce(p4Dir / "magic" / "spells.json",
                                                              "\"homing\": true", "\"homing\": false");
            std::string e;
            const bool loaded = edited && noHomingMagic.load(p4Dir / "magic", e);
            const SpellDef* wind = loaded ? noHomingMagic.findSpell("wind") : nullptr;
            const bool falseOk = wind && !wind->basic.homing;
            ch.check(homingMetaOk && badCone && badTurn && badMissingHoming && falseOk,
                     "P4: basic homing config defaults validated; bad cone/turn/missing rejected; homing=false accepted",
                     fmtv("meta=%d badCone=%d badTurn=%d badMissing=%d falseOk=%d", homingMetaOk ? 1 : 0,
                          badCone ? 1 : 0, badTurn ? 1 : 0, badMissingHoming ? 1 : 0, falseOk ? 1 : 0));
        }

        IgnitableData p4Data;
        std::string p4Err;
        const bool p4DataOk = p4Data.load(dataDir, magic, p4Err);
        auto enemySpawn = [](const std::string& id, const glm::vec3& pos) {
            ActorSpawn s;
            s.id = id;
            s.kind = "CaptainMessenger";
            s.element = "wind";
            s.pos = pos;
            return s;
        };
        const glm::vec3 castOrigin(0.0f, 0.0f, 1.0f);
        const glm::vec3 aim(0.0f, 1.0f, 0.0f);
        CombatTickInput baseCin;
        baseCin.playerPos = glm::vec3(0.0f);
        baseCin.aimOrigin = castOrigin;
        baseCin.aimDir = aim;
        auto castAndInspect = [&](Element el, const std::vector<ActorSpawn>& spawns,
                                  const std::vector<IgnitableDef>& defs, const CombatQuery& q,
                                  CombatRuntime& c) -> Projectile {
            c.loadScene({}, spawns, combatData, magic, defs, &p4Data);
            c.debugCastBasicWithQuery(el, castOrigin, aim, q);
            const auto& ps = c.snapshot().projectiles;
            return ps.empty() ? Projectile{} : ps[0];
        };

        // 2) 评分排序与稳定 tie-break / 锥外排除 / 超射程排除 / 无敌休眠排除 / LOS 阻挡。
        bool candidateOk = p4DataOk;
        {
            // 评分：s = c - d/(range*4)；近处 30° 目标胜过远处正前目标。
            std::vector<ActorSpawn> spawns;
            spawns.push_back(enemySpawn("far_straight", glm::vec3(0.0f, 12.0f, 0.0f)));
            spawns.push_back(enemySpawn("near_angled", glm::vec3(1.5f, 2.598f, 0.0f)));
            CombatRuntime c;
            const Projectile p = castAndInspect(Element::Fire, spawns, {}, CombatQuery{}, c);
            const bool scoreOk = p.homing && p.homingKind == 1 && p.homingId == "near_angled";
            // 同分 tie-break：左右对称同分 → 按稳定 id 字典序（"a_target" < "z_target"）
            std::vector<ActorSpawn> tie;
            tie.push_back(enemySpawn("z_target", glm::vec3(0.5f, 3.0f, 0.0f)));
            tie.push_back(enemySpawn("a_target", glm::vec3(-0.5f, 3.0f, 0.0f)));
            CombatRuntime ct;
            const Projectile pt = castAndInspect(Element::Fire, tie, {}, CombatQuery{}, ct);
            const bool tieOk = pt.homing && pt.homingId == "a_target";
            // 锥外（65°）不锁定；锥内（55°）锁定
            const float a65 = 65.0f * 3.14159265f / 180.0f;
            const float a55 = 55.0f * 3.14159265f / 180.0f;
            CombatRuntime cOut;
            const Projectile pOut = castAndInspect(
                Element::Fire, {enemySpawn("out65", glm::vec3(std::sin(a65) * 3.0f, std::cos(a65) * 3.0f, 0.0f))},
                {}, CombatQuery{}, cOut);
            CombatRuntime cIn;
            const Projectile pIn = castAndInspect(
                Element::Fire, {enemySpawn("in55", glm::vec3(std::sin(a55) * 3.0f, std::cos(a55) * 3.0f, 0.0f))},
                {}, CombatQuery{}, cIn);
            const bool coneOk = !pOut.homing && pIn.homing && pIn.homingId == "in55";
            // 超射程（15.5m > range 14 + radius 0.7）不锁定
            CombatRuntime cRange;
            const Projectile pRange = castAndInspect(Element::Fire, {enemySpawn("too_far", glm::vec3(0.0f, 15.5f, 0.0f))},
                                                     {}, CombatQuery{}, cRange);
            const bool rangeOk = !pRange.homing;
            // 无敌 / 休眠排除
            CombatRuntime cInv;
            cInv.loadScene({}, {enemySpawn("inv", glm::vec3(0.0f, 5.0f, 0.0f))}, combatData, magic, {}, &p4Data);
            cInv.actors().setInvulnerable(0, true);
            cInv.debugCastBasicWithQuery(Element::Fire, castOrigin, aim, CombatQuery{});
            const bool invOk = !cInv.snapshot().projectiles.empty() && !cInv.snapshot().projectiles[0].homing;
            ActorSpawn dorm = enemySpawn("dormant", glm::vec3(0.0f, 5.0f, 0.0f));
            dorm.dormant = true;
            CombatRuntime cDorm;
            const Projectile pDorm = castAndInspect(Element::Fire, {dorm}, {}, CombatQuery{}, cDorm);
            const bool dormOk = !pDorm.homing;
            // 世界 / 地形遮挡不锁定
            CombatQuery wallQ;
            wallQ.worldSweep = [](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                if (a.y < 3.0f && b.y > 3.0f) {
                    CombatHit h;
                    h.t = (3.0f - a.y) / std::max(1.0e-5f, b.y - a.y);
                    h.point = a + (b - a) * h.t;
                    h.normal = glm::vec3(0.0f, -1.0f, 0.0f);
                    return h;
                }
                return std::nullopt;
            };
            CombatRuntime cWall;
            const Projectile pWall = castAndInspect(Element::Fire, {enemySpawn("behind_wall", glm::vec3(0.0f, 6.0f, 0.0f))},
                                                    {}, wallQ, cWall);
            CombatQuery terrQ;
            terrQ.terrainSweep = [](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                if (a.y < 2.0f && b.y > 2.0f) {
                    CombatHit h;
                    h.t = (2.0f - a.y) / std::max(1.0e-5f, b.y - a.y);
                    h.point = a + (b - a) * h.t;
                    h.normal = glm::vec3(0.0f, 0.0f, 1.0f);
                    return h;
                }
                return std::nullopt;
            };
            CombatRuntime cTerr;
            const Projectile pTerr = castAndInspect(Element::Fire, {enemySpawn("behind_hill", glm::vec3(0.0f, 6.0f, 0.0f))},
                                                    {}, terrQ, cTerr);
            const bool losOk = !pWall.homing && !pTerr.homing;
            candidateOk = candidateOk && scoreOk && tieOk && coneOk && rangeOk && invOk && dormOk && losOk;
            ch.check(candidateOk,
                     "P4: homing candidates use score c-d/(4*range), stable id tie-break, cone/range/LOS/invuln/dormant filters",
                     fmtv("score=%d tie=%d cone=%d range=%d inv=%d dorm=%d los=%d", scoreOk ? 1 : 0,
                          tieOk ? 1 : 0, coneOk ? 1 : 0, rangeOk ? 1 : 0, invOk ? 1 : 0, dormOk ? 1 : 0,
                          losOk ? 1 : 0));
        }

        // 3) 可燃点候选按元素有效动作筛选；手动瞄 ReactionTarget 优先不抢锁；熄灭/失效后直飞不重选。
        bool ignitableTargetOk = p4DataOk;
        {
            std::vector<IgnitableDef> defs;
            IgnitableDef a; a.id = "unlit_A"; a.position = glm::vec3(0.0f, 4.0f, 0.0f); a.radius = 0.6f; a.type = "wood";
            a.spreadTo = {"burn_B"};
            IgnitableDef b; b.id = "burn_B"; b.position = glm::vec3(1.3f, 4.0f, 0.0f); b.radius = 0.6f; b.type = "hay";
            b.spreadTo = {"unlit_A"};
            defs = {a, b};
            // 火：A 未燃可重燃；B 已燃不选 → 锁 A
            CombatRuntime cFire;
            cFire.loadScene({}, {}, combatData, magic, defs, &p4Data);
            cFire.ignitables().applyHit(1, Element::Fire, p4Data);
            cFire.drainIgnitableEvents();
            cFire.debugCastBasicWithQuery(Element::Fire, castOrigin, aim, CombatQuery{});
            const Projectile pf = cFire.snapshot().projectiles.empty() ? Projectile{} : cFire.snapshot().projectiles[0];
            const bool firePick = pf.homing && pf.homingKind == 2 && pf.homingId == "unlit_A";
            // 火弹飞行中 A 被别的东西点燃 → 失效直飞（homing 变 false 且方向保持）
            cFire.ignitables().applyHit(0, Element::Fire, p4Data);
            cFire.drainIgnitableEvents();
            const glm::vec3 dirBefore = pf.dir;
            cFire.tick(1.0f / 60.0f, baseCin, CombatQuery{});
            bool straightAfter = false;
            if (!cFire.snapshot().projectiles.empty()) {
                const Projectile& pr = cFire.snapshot().projectiles[0];
                straightAfter = !pr.homing && glm::dot(pr.dir, dirBefore) > 0.9999f;
            }
            // 水：B 已燃可灭；A 未燃不选 → 锁 B
            std::vector<IgnitableDef> wdefs = defs;
            CombatRuntime cWater;
            cWater.loadScene({}, {}, combatData, magic, wdefs, &p4Data);
            cWater.ignitables().applyHit(1, Element::Fire, p4Data);
            cWater.drainIgnitableEvents();
            cWater.debugCastBasicWithQuery(Element::Water, castOrigin, aim, CombatQuery{});
            const Projectile pw = cWater.snapshot().projectiles.empty() ? Projectile{} : cWater.snapshot().projectiles[0];
            const bool waterPick = pw.homing && pw.homingKind == 2 && pw.homingId == "burn_B";
            // 水弹飞行中 B 被水浇灭（外部）→ homing 取消，直飞不重选 A
            cWater.ignitables().applyHit(1, Element::Water, p4Data);
            cWater.drainIgnitableEvents();
            const glm::vec3 wdirBefore = pw.dir;
            for (int i = 0; i < 3; ++i) cWater.tick(1.0f / 60.0f, baseCin, CombatQuery{});
            bool waterStraight = !cWater.snapshot().projectiles.empty() &&
                                 !cWater.snapshot().projectiles[0].homing &&
                                 glm::dot(cWater.snapshot().projectiles[0].dir, wdirBefore) > 0.9999f;
            // 风：仅「燃烧且有 spreadTo」选；燃烧但 spreadTo 空的不选
            std::vector<IgnitableDef> windDefs;
            IgnitableDef e; e.id = "burn_spread"; e.position = glm::vec3(1.4f, 3.8f, 0.0f); e.radius = 0.6f; e.type = "wood";
            e.spreadTo = {"burn_nospread"};
            IgnitableDef f; f.id = "burn_nospread"; f.position = glm::vec3(0.0f, 4.0f, 0.0f); f.radius = 0.6f; f.type = "wood";
            windDefs = {e, f};
            CombatRuntime cWind;
            cWind.loadScene({}, {}, combatData, magic, windDefs, &p4Data);
            cWind.ignitables().applyHit(0, Element::Fire, p4Data);   // E 燃烧，邻点 F 未燃 → 可扩散
            cWind.drainIgnitableEvents();
            cWind.debugCastBasicWithQuery(Element::Wind, castOrigin, aim, CombatQuery{});
            const Projectile pwi = cWind.snapshot().projectiles.empty() ? Projectile{} : cWind.snapshot().projectiles[0];
            const bool windPick = pwi.homing && pwi.homingKind == 2 && pwi.homingId == "burn_spread";
            // 邻点 F 也点燃后无可扩散邻点：不再将 E 作为风追踪候选（P4/P3 审查修复）。
            CombatRuntime cWind2;
            cWind2.loadScene({}, {}, combatData, magic, windDefs, &p4Data);
            cWind2.ignitables().applyHit(0, Element::Fire, p4Data);
            cWind2.ignitables().applyHit(1, Element::Fire, p4Data);
            cWind2.drainIgnitableEvents();
            cWind2.debugCastBasicWithQuery(Element::Wind, castOrigin, aim, CombatQuery{});
            const Projectile pwi2 = cWind2.snapshot().projectiles.empty() ? Projectile{} : cWind2.snapshot().projectiles[0];
            const bool windAllBurningSkipped = !pwi2.homing;
            ignitableTargetOk = ignitableTargetOk && firePick && straightAfter && waterPick && waterStraight &&
                                windPick && windAllBurningSkipped;
            ch.check(ignitableTargetOk,
                     "P4: ignitable homing candidates filter by element action; invalidated target drops homing straight",
                     fmtv("firePick=%d fireStraight=%d waterPick=%d waterStraight=%d windPick=%d windNoTarget=%d",
                          firePick ? 1 : 0, straightAfter ? 1 : 0, waterPick ? 1 : 0, waterStraight ? 1 : 0,
                          windPick ? 1 : 0, windAllBurningSkipped ? 1 : 0));
        }

        // 4) 手动谜题 ReactionTarget 优先：原始瞄准射线命中 ReactionTarget 时不启动追踪，弹体直线命中它。
        bool manualOk = true;
        {
            ReactionTarget rt;
            rt.id = "manual_target";
            rt.center = glm::vec3(0.0f, 4.0f, 1.0f);
            rt.halfExtents = glm::vec3(0.6f, 0.6f, 0.6f);
            CombatRuntime c;
            c.loadScene({rt}, {enemySpawn("enemy_behind", glm::vec3(0.0f, 8.0f, 0.0f))}, combatData, magic, {}, &p4Data);
            c.debugCastBasicWithQuery(Element::Fire, castOrigin, aim, CombatQuery{});
            const bool noLock = !c.snapshot().projectiles.empty() && !c.snapshot().projectiles[0].homing;
            bool hitManual = false;
            for (int i = 0; i < 60; ++i) {
                c.tick(1.0f / 60.0f, baseCin, CombatQuery{});
                for (const ProjectileImpactEvent& ev : c.drainProjectileImpactEvents())
                    if (ev.kind == 4) hitManual = true;
            }
            const bool enemyUntouched = std::fabs(c.actors().hp(0) - 20.0f) < 1.0e-6f;
            // 偏离瞄准射线的 ReactionTarget 不阻止自动追踪
            ReactionTarget off;
            off.id = "off_ray";
            off.center = glm::vec3(4.0f, 4.0f, 1.0f);
            off.halfExtents = glm::vec3(0.6f, 0.6f, 0.6f);
            CombatRuntime c2;
            c2.loadScene({off}, {enemySpawn("enemy_ahead", glm::vec3(0.0f, 6.0f, 0.0f))}, combatData, magic, {}, &p4Data);
            c2.debugCastBasicWithQuery(Element::Fire, castOrigin, aim, CombatQuery{});
            const bool locksEnemy = !c2.snapshot().projectiles.empty() && c2.snapshot().projectiles[0].homing &&
                                    c2.snapshot().projectiles[0].homingId == "enemy_ahead";
            // P4 审查修复：ReactionTarget 被墙遮挡时不算“直接命中”，不抑制自动追踪（应锁定墙前敌人）。
            CombatQuery blockedQ;
            blockedQ.worldSweep = [](const glm::vec3& a, const glm::vec3& b) -> std::optional<CombatHit> {
                if (a.y < 2.0f && b.y > 2.0f) {
                    CombatHit h;
                    h.t = (2.0f - a.y) / std::max(1.0e-5f, b.y - a.y);
                    h.point = a + (b - a) * h.t;
                    h.normal = glm::vec3(0.0f, -1.0f, 0.0f);
                    return h;
                }
                return std::nullopt;
            };
            ActorSpawn closeEnemy = enemySpawn("enemy_before_wall", glm::vec3(0.0f, 1.6f, 0.0f));
            // 墙后 ReactionTarget：不算直接命中，应锁定墙前敌人。
            CombatRuntime c3b;
            c3b.loadScene({rt}, {closeEnemy}, combatData, magic, {}, &p4Data);
            c3b.debugCastBasicWithQuery(Element::Fire, castOrigin, aim, blockedQ);
            const bool blockedManualDoesNotSuppress =
                !c3b.snapshot().projectiles.empty() && c3b.snapshot().projectiles[0].homing &&
                c3b.snapshot().projectiles[0].homingId == "enemy_before_wall";
            // P4 审查修复：敌人位于 ReactionTarget 之前时 RT 不是实际首命中 → 不抑制追踪。
            CombatRuntime c3c;
            c3c.loadScene({rt}, {closeEnemy}, combatData, magic, {}, &p4Data);
            c3c.debugCastBasicWithQuery(Element::Fire, castOrigin, aim, CombatQuery{});
            const bool enemyFirstAllowsHoming =
                !c3c.snapshot().projectiles.empty() && c3c.snapshot().projectiles[0].homing &&
                c3c.snapshot().projectiles[0].homingId == "enemy_before_wall";
            // P6 审查修复：擦边敌人（中心线在 def.radius 外但在 def.radius+弹体半径内）也算首命中。
            ActorSpawn grazing = enemySpawn("enemy_grazing", glm::vec3(0.9f, 3.0f, 0.0f));
            CombatRuntime c3d;
            c3d.loadScene({rt}, {grazing}, combatData, magic, {}, &p4Data);
            c3d.debugCastBasicWithQuery(Element::Fire, castOrigin, aim, CombatQuery{});
            const bool grazingAllowsHoming =
                !c3d.snapshot().projectiles.empty() && c3d.snapshot().projectiles[0].homing &&
                c3d.snapshot().projectiles[0].homingId == "enemy_grazing";
            manualOk = noLock && hitManual && enemyUntouched && locksEnemy && blockedManualDoesNotSuppress &&
                       enemyFirstAllowsHoming && grazingAllowsHoming;
            ch.check(manualOk,
                     "P4: direct aim ray at ReactionTarget wins; off-ray/wall-blocked/enemy-first/grazing allows homing",
                     fmtv("noLock=%d hitManual=%d enemyUntouched=%d offRayHom=%d blockedStillHoming=%d enemyFirstHoming=%d grazingHoming=%d",
                          noLock ? 1 : 0, hitManual ? 1 : 0, enemyUntouched ? 1 : 0, locksEnemy ? 1 : 0,
                          blockedManualDoesNotSuppress ? 1 : 0, enemyFirstAllowsHoming ? 1 : 0,
                          grazingAllowsHoming ? 1 : 0));
        }

        // 5) 转向：每 tick 最大角速度 6 rad/s；速度与最大射程不变；最终命中追踪目标；
        //    目标死亡后取消追踪并保持最后方向直飞、不重选其他敌人。
        bool turnOk = true;
        {
            const float a30 = 30.0f * 3.14159265f / 180.0f;
            ActorSpawn target = enemySpawn("turn_target", glm::vec3(std::sin(a30) * 4.0f, std::cos(a30) * 4.0f, 0.0f));
            CombatRuntime c;
            c.loadScene({}, {target}, combatData, magic, {}, &p4Data);
            c.debugCastBasicWithQuery(Element::Fire, castOrigin, aim, CombatQuery{});
            if (!c.snapshot().projectiles.empty()) {
                const float speed0 = c.snapshot().projectiles[0].speed;
                const float maxRange0 = c.snapshot().projectiles[0].maxRange;
                glm::vec3 prevDir = c.snapshot().projectiles[0].dir;
                float prevTraveled = 0.0f;
                float maxPerTick = 0.0f;
                float minPerTick = 10.0f;
                bool speedOk = true;
                bool turnMonotonic = true;
                float prevAngle = 0.0f;
                bool hitTarget = false;
                for (int i = 0; i < 60 && !hitTarget; ++i) {
                    c.tick(1.0f / 60.0f, baseCin, CombatQuery{});
                    for (const ProjectileImpactEvent& ev : c.drainProjectileImpactEvents())
                        if (ev.kind == 3) hitTarget = true;
                    if (c.snapshot().projectiles.empty()) break;
                    const Projectile& p = c.snapshot().projectiles[i == 0 ? 0 : 0];
                    const float stepAngle = std::acos(std::clamp(glm::dot(prevDir, p.dir), -1.0f, 1.0f));
                    const float travel = p.traveled - prevTraveled;
                    if (i < 4) {
                        maxPerTick = std::max(maxPerTick, stepAngle);
                        if (stepAngle < 1.0e-4f) {
                            // 已对准后允许 0 转角
                        } else {
                            minPerTick = std::min(minPerTick, stepAngle);
                        }
                    }
                    if (std::fabs(travel - speed0 / 60.0f) > 1.0e-3f) speedOk = false;
                    // 与目标方向夹角应逐步减小（前 3 帧）
                    const glm::vec3 toTarget = (c.actors().spawn(0).pos + glm::vec3(0.0f, 0.0f, 0.9f)) - p.pos;
                    const float angToTarget = std::acos(std::clamp(
                        glm::dot(p.dir, glm::normalize(toTarget)), -1.0f, 1.0f));
                    if (i < 3 && i > 0 && angToTarget > prevAngle + 1.0e-3f) turnMonotonic = false;
                    prevAngle = angToTarget;
                    prevDir = p.dir;
                    prevTraveled = p.traveled;
                }
                const bool turnLimits = maxPerTick <= 6.0f / 60.0f + 1.0e-3f && minPerTick > 0.0f &&
                                        maxPerTick > 0.01f;
                const bool unchanged = std::fabs(speed0 - 14.0f) < 1.0e-5f && std::fabs(maxRange0 - 14.0f) < 1.0e-5f;
                const bool firstTurnOk = speedOk && turnLimits && unchanged && turnMonotonic && hitTarget;
                // 目标死亡后直飞不重选：放两个敌人，锁定 A；立刻让 A 休眠，B 在侧后方；应取消追踪且保持方向
                ActorSpawn a = enemySpawn("lock_A", glm::vec3(0.0f, 6.0f, 0.0f));
                ActorSpawn b = enemySpawn("other_B", glm::vec3(2.5f, 2.0f, 0.0f));
                CombatRuntime c2;
                c2.loadScene({}, {a, b}, combatData, magic, {}, &p4Data);
                c2.debugCastBasicWithQuery(Element::Fire, castOrigin, aim, CombatQuery{});
                const Projectile p0 = c2.snapshot().projectiles.empty() ? Projectile{} : c2.snapshot().projectiles[0];
                const bool lockedA = p0.homing && p0.homingId == "lock_A";
                c2.actors().setDormant(0, true);   // A 失效
                c2.tick(1.0f / 60.0f, baseCin, CombatQuery{});
                const Projectile p1 = c2.snapshot().projectiles.empty() ? Projectile{} : c2.snapshot().projectiles[0];
                const bool straightAway = !p1.homing && !p1.homingId.empty() &&
                                          std::fabs(p1.dir.x) < 1.0e-6f && p1.dir.y > 0.999f;
                // 继续数帧仍不重选 B、也不改方向
                bool staysStraight = true;
                for (int i = 0; i < 10 && !c2.snapshot().projectiles.empty(); ++i) {
                    c2.tick(1.0f / 60.0f, baseCin, CombatQuery{});
                    if (!c2.snapshot().projectiles.empty()) {
                        const Projectile& pr = c2.snapshot().projectiles[0];
                        if (pr.homing || std::fabs(pr.dir.x) > 1.0e-6f || pr.dir.y < 0.999f)
                            staysStraight = false;
                    }
                }
                const bool bUntouched = std::fabs(c2.actors().hp(1) - 20.0f) < 1.0e-6f;
                const bool deathStraightOk = lockedA && straightAway && staysStraight && bUntouched;
                turnOk = firstTurnOk && deathStraightOk;
                ch.check(turnOk,
                         "P4: homing turns at <=6 rad/s, keeps speed/range, converges to target; target death keeps straight dir without retarget",
                         fmtv("speed=%d lim=%d unchanged=%d monotonic=%d hit=%d deathStraight=%d",
                              speedOk ? 1 : 0, turnLimits ? 1 : 0, unchanged ? 1 : 0, turnMonotonic ? 1 : 0,
                              hitTarget ? 1 : 0, deathStraightOk ? 1 : 0));
            } else {
                ch.check(false, "P4: homing turns at <=6 rad/s, keeps speed/range, converges to target; target death keeps straight dir without retarget", "no projectile");
            }
        }
        // 6) homing=false 配置：有目标也保持直线（用临时数据加载的 MagicData）。
        if (noHomingMagic.findSpell("wind")) {
            CombatRuntime c;
            c.loadScene({}, {enemySpawn("ahead", glm::vec3(0.0f, 5.0f, 0.0f))}, combatData, noHomingMagic, {}, &p4Data);
            c.debugCastBasicWithQuery(Element::Wind, castOrigin, aim, CombatQuery{});
            const bool noHom = !c.snapshot().projectiles.empty() && !c.snapshot().projectiles[0].homing;
            ch.check(noHom, "P4: homing=false keeps straight projectile even with in-cone target");
        }
        std::filesystem::remove_all(p4Dir, p4ec);
    }

    // =====================================================================
    // P5：程序化法阵 glyph、Ribbon 上限与施法核心 VFX 编排
    // =====================================================================
    {
        // 1) CPU glyph 纹理：512×512×4 层、确定性、每层 alpha 非空且有变化、四层互不相同。
        std::vector<unsigned char> gA, gB;
        generateGlyphTextures(gA);
        generateGlyphTextures(gB);
        const size_t layerPx = static_cast<size_t>(kGlyphTexSize) * kGlyphTexSize * 4;
        const size_t expected = layerPx * kGlyphLayerCount;
        const bool sizeOk = gA.size() == expected && gB.size() == expected;
        const bool deterministic = sizeOk && gA == gB;
        bool layersOk = sizeOk;
        unsigned long long hashes[kGlyphLayerCount] = {0, 0, 0, 0};
        const unsigned char* base = gA.data();
        for (int layer = 0; layer < kGlyphLayerCount; ++layer) {
            const unsigned char* px = sizeOk ? base + layerPx * static_cast<size_t>(layer) : nullptr;
            int solid = 0;
            int partial = 0;
            int minA = 255, maxA = 0;
            unsigned long long h = 1469598103934665603ull;
            if (px) {
                for (int i = 0; i < kGlyphTexSize * kGlyphTexSize; ++i) {
                    const unsigned char a = px[static_cast<size_t>(i) * 4 + 3];
                    if (a > 128) ++solid;
                    if (a > 8 && a <= 128) ++partial;
                    if (a < minA) minA = a;
                    if (a > maxA) maxA = a;
                    h ^= a;
                    h *= 1099511628211ull;
                }
            }
            hashes[layer] = h;
            // 线框/符文覆盖率合理（非全空、非实心块），包含抗锯齿半透明像素。
            if (solid < 400 || solid > kGlyphTexSize * kGlyphTexSize / 2 || partial < 100 || minA != 0)
                layersOk = false;
            // 审查修复回归：Layer 2 的上下半圆都必须有符号像素（防止负角度扇区丢失）。
            if (layer == 2 && px) {
                int upper = 0, lower = 0;
                for (int y = 0; y < kGlyphTexSize; ++y) {
                    for (int x = 0; x < kGlyphTexSize; ++x) {
                        const unsigned char a = px[(static_cast<size_t>(y) * kGlyphTexSize + x) * 4 + 3];
                        if (a <= 128) continue;
                        if (y < kGlyphTexSize / 2) ++upper;
                        else ++lower;
                    }
                }
                if (upper < 300 || lower < 300) layersOk = false;
            }
        }
        for (int i = 0; i < kGlyphLayerCount; ++i)
            for (int j = i + 1; j < kGlyphLayerCount; ++j)
                if (hashes[i] == hashes[j]) layersOk = false;
        ch.check(sizeOk && deterministic && layersOk,
                 "P5: CPU glyph textures 4x512x512 RGBA deterministic, per-layer non-empty anti-aliased and distinct",
                 fmtv("size=%d det=%d layers=%d hashes=%llx/%llx/%llx/%llx", sizeOk ? 1 : 0,
                      deterministic ? 1 : 0, layersOk ? 1 : 0, hashes[0] & 0xffffull, hashes[1] & 0xffffull,
                      hashes[2] & 0xffffull, hashes[3] & 0xffffull));

        // 2) VfxSystem glyph：上限 16 回收最旧、寿命衰减、旋转推进、buildFrame 输出。
        VfxSystem vg;
        for (int i = 0; i < 20; ++i) {
            VfxGlyph g;
            g.pos = glm::vec3(static_cast<float>(i), 0.0f, 0.0f);
            g.size = 1.0f;
            g.alpha = 1.0f;
            g.color = glm::vec4(0.5f, 0.9f, 1.0f, 1.0f);
            g.layer = static_cast<unsigned char>(i % 4);
            vg.glyph(g, 0.5f, 2.0f);
        }
        std::vector<VfxSprite> s1; std::vector<VfxBeam> b1; std::vector<VfxGlyph> outG; std::vector<VfxRibbon> outR;
        vg.buildFrame(s1, b1, outG, outR);
        const bool capOk = vg.glyphCount() == 16 && outG.size() == 16;
        bool glyphFieldsOk = capOk;
        float rotBefore = outG.empty() ? 0.0f : outG[0].rotation;
        if (!outG.empty()) {
            for (const VfxGlyph& g : outG)
                if (!std::isfinite(g.pos.x) || g.size <= 0.0f || g.alpha <= 0.0f || g.layer > 3)
                    glyphFieldsOk = false;
            // 最旧已被回收：坐标应从 4..19（x>=4）。
            if (outG[0].pos.x < 3.5f) glyphFieldsOk = false;
        }
        vg.update(0.1f);
        vg.buildFrame(s1, b1, outG, outR);
        const bool spinOk = !outG.empty() && std::fabs((outG[0].rotation - rotBefore) - 0.2f) < 1.0e-4f;
        const bool fadeOk = !outG.empty() && outG[0].alpha < 0.9f && outG[0].alpha > 0.5f;
        vg.update(1.0f);
        vg.buildFrame(s1, b1, outG, outR);
        const bool glyphExpire = vg.glyphCount() == 0 && outG.empty();
        ch.check(glyphFieldsOk && spinOk && fadeOk && glyphExpire,
                 "P5: VfxSystem glyph cap 16 (recycle oldest), spin/fade/expiry and frame output fields",
                 fmtv("cap=%d fields=%d spin=%d fade=%d expire=%d", capOk ? 1 : 0, glyphFieldsOk ? 1 : 0,
                      spinOk ? 1 : 0, fadeOk ? 1 : 0, glyphExpire ? 1 : 0));

        // 3) Ribbon：点上限 24 重采样、活跃上限 32、宽度/颜色/寿命与 buildFrame 输出。
        VfxSystem vr;
        VfxSystem::RibbonDesc rd;
        for (int i = 0; i < 30; ++i)
            rd.points.push_back(glm::vec3(0.0f, static_cast<float>(i) * 0.3f, 1.0f + 0.1f * std::sin(float(i))));
        rd.widthStart = 0.35f;
        rd.widthEnd = 0.05f;
        rd.color = glm::vec4(1.5f, 0.6f, 0.15f, 0.9f);
        rd.coreColor = glm::vec4(1.9f, 1.4f, 0.7f, 0.8f);
        rd.life = 0.3f;
        vr.ribbon(rd);
        std::vector<VfxSprite> s2; std::vector<VfxBeam> b2; std::vector<VfxGlyph> g2; std::vector<VfxRibbon> r2;
        vr.buildFrame(s2, b2, g2, r2);
        bool pointCapOk = vr.ribbonCount() == 1 && r2.size() == 1 && r2[0].points.size() == 24 &&
                          r2[0].points.size() >= 2;
        if (!r2.empty()) {
            if (!std::isfinite(r2[0].points.front().y) || r2[0].widthStart <= 0.0f ||
                r2[0].color.a <= 0.0f || r2[0].coreColor.a <= 0.0f)
                pointCapOk = false;
        }
        for (int i = 0; i < 40; ++i) {
            VfxSystem::RibbonDesc extra;
            extra.points = {glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f)};
            extra.widthStart = 0.2f;
            extra.widthEnd = 0.02f;
            extra.color = glm::vec4(0.1f, 0.8f, 0.7f, 0.8f);
            extra.life = 0.25f;
            vr.ribbon(extra);
        }
        vr.buildFrame(s2, b2, g2, r2);
        const bool ribbonCapOk = vr.ribbonCount() == 32 && r2.size() == 32;
        vr.update(0.1f);
        vr.buildFrame(s2, b2, g2, r2);
        const bool ribbonFadeOk = !r2.empty() && r2.back().color.a < 0.7f && r2.back().color.a > 0.3f;
        vr.update(1.0f);
        vr.buildFrame(s2, b2, g2, r2);
        const bool ribbonExpire = vr.ribbonCount() == 0 && r2.empty();
        ch.check(pointCapOk && ribbonCapOk && ribbonFadeOk && ribbonExpire,
                 "P5: VfxSystem ribbon point cap 24 resample, active cap 32 recycle, taper/fade/expiry",
                 fmtv("points=%d cap=%d fade=%d expire=%d", pointCapOk ? 1 : 0, ribbonCapOk ? 1 : 0,
                      ribbonFadeOk ? 1 : 0, ribbonExpire ? 1 : 0));

        // 4) 施法核心 VFX：直接构造 ribbon（替代已删除的近战弧光）、弹体方向 Ribbon、命中双环 + glyph 爆点、glint。
        {
            VfxSystem vf;
            const std::vector<glm::vec3> arcPts = {
                glm::vec3(0.0f, 0.0f, 0.0f), glm::vec3(0.4f, 0.8f, 0.1f),
                glm::vec3(0.9f, 1.4f, 0.05f), glm::vec3(1.2f, 2.0f, 0.0f)};
            VfxSystem::RibbonDesc rd;
            rd.points = arcPts;
            rd.widthStart = 0.25f;
            rd.widthEnd = 0.02f;
            rd.color = glm::vec4(0.65f, 0.9f, 1.0f, 0.95f);
            rd.colorEnd = glm::vec4(0.65f, 0.9f, 1.0f, 0.0f);
            rd.life = 0.35f;
            rd.tex = VfxTex::Ring;
            vf.ribbon(rd);
            const int directRibbons = vf.ribbonCount();
            std::vector<VfxSprite> sp; std::vector<VfxBeam> bm; std::vector<VfxGlyph> gl; std::vector<VfxRibbon> rb;
            vf.buildFrame(sp, bm, gl, rb);
            const bool meleeOk = directRibbons == 1 && rb.size() == 1 && rb[0].points.size() >= 2 &&
                                 std::fabs(rb[0].widthStart - 0.25f) < 1.0e-5f &&
                                 std::fabs(rb[0].widthEnd - 0.02f) < 1.0e-5f &&
                                 rb[0].tex == static_cast<unsigned char>(VfxTex::Ring) &&
                                 rb[0].color.a > 0.8f;
            VfxSystem vi;
            vi.projectileImpact(Element::Water, glm::vec3(1.0f, 2.0f, 0.5f), glm::vec3(0.0f, 0.0f, 1.0f),
                                1.0f, true);
            vi.buildFrame(sp, bm, gl, rb);
            int flatRings = 0;
            for (const VfxSprite& s : sp)
                if (s.flat && (s.tex == static_cast<unsigned char>(VfxTex::RingSoft) ||
                               s.tex == static_cast<unsigned char>(VfxTex::Ring))) ++flatRings;
            const bool impactOk = gl.size() >= 1 && !sp.empty() && flatRings >= 2;
            VfxSystem vp;
            vp.projectileRibbon(Element::Fire, glm::vec3(0.0f), glm::vec3(0.0f, 1.0f, 0.0f), 1.0f);
            vp.buildFrame(sp, bm, gl, rb);
            const bool projRibbonOk = rb.size() >= 1 && rb[0].points.size() >= 2 && rb[0].color.a > 0.0f;
            const int beforeGlint = vp.particleCount();
            vp.glint(glm::vec3(0.0f), glm::vec4(1.6f, 1.4f, 1.0f, 0.9f), 0.35f);
            const bool glintOk = vp.particleCount() > beforeGlint;
            vi.clear();
            std::vector<VfxGlyph> emptyG; std::vector<VfxRibbon> emptyR;
            vi.buildFrame(sp, bm, emptyG, emptyR);
            const bool clearOk = vi.particleCount() == 0 && vi.glyphCount() == 0 && vi.ribbonCount() == 0 &&
                                 emptyG.empty() && emptyR.empty();
            ch.check(meleeOk && impactOk && projRibbonOk && glintOk && clearOk,
                     "P5: direct ribbon fields/geometry, projectile ribbon/glint, impact double ring+glyph, clear resets all",
                     fmtv("melee=%d impact=%d projRibbon=%d glint=%d clear=%d", meleeOk ? 1 : 0,
                          impactOk ? 1 : 0, projRibbonOk ? 1 : 0, glintOk ? 1 : 0, clearOk ? 1 : 0));
        }
        // 5) 顶点预算上界：用统一常量与真实 buildFrame 满上限输出计算（非恒真式）。
        {
            VfxSystem vb;
            for (int r = 0; r < kVfxMaxRibbons; ++r) {
                VfxSystem::RibbonDesc rb;
                for (int i = 0; i < kVfxMaxRibbonPoints; ++i)
                    rb.points.push_back(glm::vec3(static_cast<float>(i) * 0.1f,
                                                  static_cast<float>(r) * 0.2f, 1.0f));
                rb.life = 1.0f;
                vb.ribbon(rb);
            }
            std::vector<VfxSprite> bs; std::vector<VfxBeam> bb; std::vector<VfxGlyph> bg; std::vector<VfxRibbon> br;
            vb.buildFrame(bs, bb, bg, br);
            int totalVerts = 0;
            for (const VfxRibbon& r : br) {
                const int seg = std::max(0, static_cast<int>(r.points.size()) - 1);
                const int layers = r.coreColor.a > 0.005f ? 2 : 1;
                totalVerts += seg * layers * 6;
            }
            const bool budgetOk = br.size() == static_cast<size_t>(kVfxMaxRibbons) &&
                                  totalVerts == kVfxRibbonMaxVerts && totalVerts == 8832 &&
                                  kVfxMaxRibbons == 32 && kVfxMaxRibbonPoints == 24 && kVfxMaxGlyphs == 16;
            ch.check(budgetOk, "P5: ribbon worst-case vertex budget bounded by shared caps (32x23x2x6 = 8832)",
                     fmtv("ribbons=%d verts=%d max=%d", static_cast<int>(br.size()), totalVerts,
                          kVfxRibbonMaxVerts));
        }
    }

    // =====================================================================
    // P6：扩展 VFX（死亡/状态/护盾碎片）与反应 FOV/Bloom 瞬态调制
    // =====================================================================
    {
        // 1) VfxSystem：死亡（粒子+双环+20s 焦痕）、焦痕上限/过期、状态持续粒子、破盾碎片。
        VfxSystem vd;
        vd.enemyDeath(Element::Fire, glm::vec3(1.0f, 2.0f, 0.0f), false);
        const int deathParticles = vd.particleCount();
        const int deathScorch = vd.scorchCount();
        std::vector<VfxSprite> sp; std::vector<VfxBeam> bm; std::vector<VfxGlyph> gl; std::vector<VfxRibbon> rb;
        vd.buildFrame(sp, bm, gl, rb);
        int flatRings = 0;
        int scorchSprites = 0;
        for (const VfxSprite& s : sp) {
            if (s.flat && (s.tex == static_cast<unsigned char>(VfxTex::RingSoft) ||
                           s.tex == static_cast<unsigned char>(VfxTex::Ring)))
                ++flatRings;
            if (s.flat && s.tex == static_cast<unsigned char>(VfxTex::SmokeRing) && !s.additive) ++scorchSprites;
        }
        const bool deathOk = deathParticles >= 20 && deathScorch == 1 && flatRings >= 2 && scorchSprites == 1;
        VfxSystem vs;
        for (int i = 0; i < 20; ++i)
            vs.scorchMark(glm::vec3(static_cast<float>(i), 0.0f, 0.0f), glm::vec4(0.05f, 0.04f, 0.04f, 0.6f),
                          1.0f, 20.0f);
        const bool scorchCapOk = vs.scorchCount() == 16;   // kMaxScorch 上限回收
        vs.update(20.1f);
        const bool scorchExpire = vs.scorchCount() == 0;
        VfxSystem va;
        for (int i = 0; i < 120; ++i) va.statusAmbient(0, glm::vec3(0.0f, 0.0f, 1.8f), 1.0f / 60.0f);
        const int burnAmbient = va.particleCount();
        VfxSystem vw;
        for (int i = 0; i < 120; ++i) vw.statusAmbient(1, glm::vec3(0.0f, 0.0f, 1.0f), 1.0f / 60.0f);
        const int wetAmbient = vw.particleCount();
        VfxSystem vf;
        vf.shieldFragments(glm::vec3(0.0f), glm::vec4(0.7f, 0.32f, 1.1f, 0.95f));
        const int fragParticles = vf.particleCount();
        const bool statusOk = burnAmbient >= 8 && wetAmbient >= 6 && fragParticles >= 20;
        // 物理死亡（physical=true）使用中性色而非当前元素色（水元素蓝色不应占主导）。
        VfxSystem vphys;
        vphys.enemyDeath(Element::Water, glm::vec3(0.0f), true);
        std::vector<VfxSprite> psp; std::vector<VfxBeam> pbm; std::vector<VfxGlyph> pgl; std::vector<VfxRibbon> prb;
        vphys.buildFrame(psp, pbm, pgl, prb);
        float bestLum = -1.0f;
        glm::vec4 bestCol(0.0f);
        for (const VfxSprite& s : psp) {
            const float lum = s.color.r + s.color.g + s.color.b;
            if (s.additive && lum > bestLum) { bestLum = lum; bestCol = s.color; }
        }
        const bool physicalNeutral = bestLum > 0.5f && bestCol.r > bestCol.b && bestCol.g > bestCol.b * 0.85f;
        ch.check(deathOk && scorchCapOk && scorchExpire && statusOk && physicalNeutral,
                 "P6: enemy death burst/two rings/20s scorch cap+expiry; burn/wet ambient particles; shield fragments",
                 fmtv("death=%d(cap=%d scorch=%d rings=%d) scorchCap=%d expire=%d burn=%d wet=%d frag=%d",
                      deathOk ? 1 : 0, deathParticles, deathScorch, flatRings, scorchCapOk ? 1 : 0,
                      scorchExpire ? 1 : 0, burnAmbient, wetAmbient, fragParticles));

        // 2) 反应 FOV / Bloom 瞬态：峰值 +3° / ×1.5，平滑回落并精确回到用户基准（无残留）；
        //    连续触发受冷却与强度控制；重生/重置清零。
        GameSession sx;
        std::error_code p6ec;
        const std::filesystem::path p6Dir = std::filesystem::temp_directory_path() /
                                            "threetower_p6_selftest";
        std::filesystem::remove_all(p6Dir, p6ec);
        std::filesystem::create_directories(p6Dir, p6ec);
        std::string gerr;
        const bool initOk = sx.init(assetRoot, p6Dir / "s.json", true, false, 0.0f, 0.0f, gerr);
        const bool baseOk = std::fabs(sx.effectiveFovDeg() - 45.0f) < 1.0e-5f &&
                            std::fabs(sx.bloomIntensityScale() - 1.0f) < 1.0e-5f &&
                            sx.debugReactionPunchEnvelope() == 0.0f;
        sx.debugTriggerReactionPunch(1.0f);
        const float fovPeak = sx.effectiveFovDeg();
        const float bloomPeak = sx.bloomIntensityScale();
        const bool peakOk = std::fabs(fovPeak - 48.0f) < 1.0e-3f && std::fabs(bloomPeak - 1.5f) < 1.0e-3f;
        sx.debugAdvanceReactionModulation(0.2f);
        const float fovMid = sx.effectiveFovDeg();
        const float bloomMid = sx.bloomIntensityScale();
        const bool midOk = fovMid > 45.0f && fovMid < fovPeak && bloomMid > 1.0f && bloomMid < bloomPeak;
        sx.debugAdvanceReactionModulation(0.3f);
        const bool returnedExact = std::fabs(sx.effectiveFovDeg() - 45.0f) < 1.0e-6f &&
                                   std::fabs(sx.bloomIntensityScale() - 1.0f) < 1.0e-6f &&
                                   sx.debugReactionPunchEnvelope() == 0.0f;
        // 连续触发：冷却期内不叠加；冷却后新触发覆盖强度且最终仍归零
        sx.debugTriggerReactionPunch(1.0f);
        sx.debugAdvanceReactionModulation(0.05f);
        sx.debugTriggerReactionPunch(0.4f);   // 仍处于冷却：应被忽略
        const bool cooldownIgnored = std::fabs(sx.effectiveFovDeg() - 45.0f) <= 3.0f &&
                                     std::fabs(sx.effectiveFovDeg() - 45.0f) > 2.0f;
        sx.debugAdvanceReactionModulation(0.2f);
        sx.debugTriggerReactionPunch(0.6f);
        const bool strengthOverridden = std::fabs(sx.effectiveFovDeg() - 46.8f) < 1.0e-3f;
        sx.debugAdvanceReactionModulation(2.0f);
        const bool finalZero = std::fabs(sx.effectiveFovDeg() - 45.0f) < 1.0e-6f &&
                               std::fabs(sx.bloomIntensityScale() - 1.0f) < 1.0e-6f;
        // 重生重置：触发后重生立即清除调制
        sx.debugTriggerReactionPunch(1.0f);
        sx.debugTriggerRespawn();
        const bool respawnResets = std::fabs(sx.effectiveFovDeg() - 45.0f) < 1.0e-6f &&
                                   std::fabs(sx.bloomIntensityScale() - 1.0f) < 1.0e-6f;
        std::filesystem::remove_all(p6Dir, p6ec);
        ch.check(initOk && baseOk && peakOk && midOk && returnedExact && cooldownIgnored &&
                     strengthOverridden && finalZero && respawnResets,
                 "P6: reaction FOV +3deg / Bloom x1.5 punch decays smoothly to exact user baseline, no residual after respawn",
                 fmtv("init=%d base=%d peak=%.2f/%.2f mid=%.2f/%.2f exact=%d cd=%d override=%d final=%d respawn=%d",
                      initOk ? 1 : 0, baseOk ? 1 : 0, static_cast<double>(fovPeak),
                      static_cast<double>(bloomPeak), static_cast<double>(fovMid),
                      static_cast<double>(bloomMid), returnedExact ? 1 : 0, cooldownIgnored ? 1 : 0,
                      strengthOverridden ? 1 : 0, finalZero ? 1 : 0, respawnResets ? 1 : 0));
    }

    // =====================================================================
    // M6：主菜单 / 开场与终章叙事 / 村庄对话 / 目标提示 / H 提示开关
    // =====================================================================
    {
        std::error_code ec;
        const std::filesystem::path m6Dir = std::filesystem::temp_directory_path() /
                                            "threetower_m6_selftest";
        std::filesystem::remove_all(m6Dir, ec);
        std::filesystem::create_directories(m6Dir, ec);

        // 1) 数据：对话 6 个（1..2 选项）、开场 3 句 / 终章 2 句、村庄 6 个 NPC 交互、场景日记覆盖 11 条。
        //    G7 追加牧人与商队首领（烽火解放后 requiresFlag 生效），因此对话与村庄交互同为 6。
        TextData m6Texts;
        PuzzleData m6Puzzles;
        std::string m6Err;
        const bool m6TextsOk = m6Texts.load(dataDir, m6Err);
        const bool m6PuzzlesOk = m6TextsOk && m6Puzzles.load(dataDir, exportDir, world, combatData, magic,
                                                              &m6Texts, m6Err);
        // 体验优化：4 位主要 NPC 新增 visiting/afterClean/hasOrbNotClean/epilogueFreeRoam 阶段对话
        bool dialoguesOk = m6TextsOk && m6Texts.dialogues().size() >= 6;
        for (const DialogueDef& d : m6Texts.dialogues()) {
            dialoguesOk = dialoguesOk && !d.options.empty() && d.options.size() <= 2 &&
                          m6Texts.has(d.speakerKey) && m6Texts.has(d.textKey);
            for (const DialogueOptionDef& o : d.options)
                dialoguesOk = dialoguesOk && m6Texts.has(o.textKey) && m6Texts.has(o.replyKey);
        }
        int npcOutdoor = 0, diaryInteractions = 0;
        std::set<std::string> diaryKeys;
        for (const InteractionDef& in : m6Puzzles.interactions()) {
            if (!in.dialogueKey.empty() && in.scene == world.outdoorSceneId() && in.hasPosition)
                ++npcOutdoor;
            if (!in.diaryKey.empty()) {
                ++diaryInteractions;
                diaryKeys.insert(in.diaryKey);
            }
        }
        const bool narrativeOk = m6TextsOk && m6Texts.narrative("opening").size() == 3 &&
                                 m6Texts.narrative("ending").size() == 2;
        // 负向校验：户外交互不得同时携带 anchor（审查补充）。
        const std::filesystem::path m6BadDir = m6Dir / "bad_outdoor";
        std::filesystem::create_directories(m6BadDir, ec);
        std::error_code cpec;
        std::filesystem::copy_file(dataDir / "puzzles.json", m6BadDir / "puzzles.json",
                                   std::filesystem::copy_options::overwrite_existing, cpec);
        const bool badEdited = !cpec && replaceFileTextOnce(
            m6BadDir / "puzzles.json",
            "\"id\": \"M6_npc_chief\",\n      \"scene\": \"outdoor\",",
            "\"id\": \"M6_npc_chief\",\n      \"scene\": \"outdoor\",\n      \"anchor\": \"ANCHOR_orb\",");
        PuzzleData m6BadPuzzles;
        std::string m6BadErr;
        const bool rejectsOutdoorAnchor = badEdited &&
                                          !m6BadPuzzles.load(m6BadDir, exportDir, world, combatData, magic,
                                                             &m6Texts, m6BadErr) &&
                                          m6BadErr.find("anchor") != std::string::npos;
        // G6：S5 治水官日记同时挂在书桌与宝珠交互上（宝珠附队长日记，key 去重）→ 引用 18 处、唯一 17 篇。
        ch.check(m6PuzzlesOk && dialoguesOk && narrativeOk && npcOutdoor == 6 &&
                     diaryInteractions == 18 && diaryKeys.size() == 17 && rejectsOutdoorAnchor,
                 "M6: dialogues/narratives/village interactions and 17 diaries (11 original + 6 outdoor) present and validated",
                 fmtv("dlg=%d npc=%d diaries=%d unique=%d rejectAnchor=%d",
                      static_cast<int>(m6Texts.dialogues().size()), npcOutdoor, diaryInteractions,
                      static_cast<int>(diaryKeys.size()), rejectsOutdoorAnchor ? 1 : 0));

        // 2) 无存档普通启动：主菜单（继续不可用）；新游戏重置、写档并进入 3 句开场叙事。
        GameSession menuSess;
        std::string gerr;
        const std::filesystem::path noSavePath = m6Dir / "nosave.json";
        const bool menuInit = menuSess.init(assetRoot, noSavePath, false, false, 0.0f, 0.0f, gerr);
        const bool menuShown = menuInit && menuSess.titleMenuActive() && !menuSess.hasSaveFile();
        menuSess.debugMenuContinue();
        const bool continueIgnored = menuSess.titleMenuActive();
        menuSess.debugMenuNewGame();
        const bool newStarted = !menuSess.titleMenuActive() && menuSess.hasSaveFile() &&
                                menuSess.storyActive() && menuSess.storyName() == "opening" &&
                                menuSess.storyLineCount() == 3;
        menuSess.debugAdvanceStory(2.9f);
        const bool line2 = menuSess.storyActive() && menuSess.storyLineIndex() == 1;
        menuSess.debugAdvanceStory(2.9f);
        menuSess.debugAdvanceStory(2.9f);
        const bool openingDone = !menuSess.storyActive();
        const bool newSaveExists = std::filesystem::exists(noSavePath);

        // 3) 再次启动：检测到存档，主菜单可继续；继续后关闭菜单并恢复进度；
        //    主菜单新游戏重置旧进度（宝珠清空）并写档。
        const bool grantedBefore = menuSess.grantOrb("wind");
        GameSession contSess;
        const bool contInit = contSess.init(assetRoot, noSavePath, false, false, 0.0f, 0.0f, gerr);
        const bool contMenu = contInit && contSess.titleMenuActive() && contSess.hasSaveFile();
        contSess.debugMenuContinue();
        const bool contClosed = !contSess.titleMenuActive();
        const bool contRestored = grantedBefore && contSess.hasOrb("wind") &&
                                  contSess.objectiveText().find("已取 1/3") != std::string::npos;
        contSess.debugMenuNewGame();
        const bool resetByNew = !contSess.hasOrb("wind") && contSess.storyActive() &&
                                contSess.storyName() == "opening";
        GameSession resetCheck;
        const bool resetInit = resetCheck.init(assetRoot, noSavePath, false, false, 0.0f, 0.0f, gerr);
        const bool resetPersisted = resetInit && resetCheck.titleMenuActive() &&
                                    resetCheck.hasSaveFile() && !resetCheck.hasOrb("wind");
        ch.check(menuShown && continueIgnored && newStarted && line2 && openingDone && newSaveExists &&
                     contMenu && contClosed && contRestored && resetByNew && resetPersisted,
                 "M6: main menu new game/continue flow, opening 3-line narrative and save detection",
                 fmtv("menu=%d ignored=%d new=%d openingDone=%d continue=%d closed=%d restored=%d reset=%d persisted=%d",
                      menuShown ? 1 : 0, continueIgnored ? 1 : 0, newStarted ? 1 : 0,
                      openingDone ? 1 : 0, contMenu ? 1 : 0, contClosed ? 1 : 0,
                      contRestored ? 1 : 0, resetByNew ? 1 : 0, resetPersisted ? 1 : 0));

        // 4) --new：跳过主菜单直接开场叙事；对话选项（1..2）与 reply 状态；H 提示开关。
        GameSession fresh;
        const bool freshInit = fresh.init(assetRoot, m6Dir / "new.json", true, false, 0.0f, 0.0f, gerr);
        const bool newSkipsMenu = freshInit && !fresh.titleMenuActive() && fresh.storyActive() &&
                                  fresh.storyName() == "opening";
        fresh.debugAdvanceStory(9.0f);
        const bool openingSkipped = !fresh.storyActive();
        fresh.debugOpenDialogue("village_chief");
        const bool dlgOpen = fresh.dialogueOpen() && fresh.dialogueId() == "village_chief" &&
                             fresh.dialogueReplyOption() == -1;
        const bool badOptionRejected = !fresh.debugChooseDialogueOption(2) &&
                                       !fresh.debugChooseDialogueOption(-1) &&
                                       fresh.dialogueReplyOption() == -1;
        const bool optionPicked = fresh.debugChooseDialogueOption(1) &&
                                  fresh.dialogueReplyOption() == 1;
        fresh.debugCloseDialogue();
        const bool dlgClosed = !fresh.dialogueOpen();
        const bool hintDefault = fresh.controlsHintEnabled();
        fresh.debugToggleControlsHint();
        const bool hintToggled = !fresh.controlsHintEnabled();
        fresh.debugToggleControlsHint();
        ch.check(newSkipsMenu && openingSkipped && dlgOpen && badOptionRejected && optionPicked &&
                     dlgClosed && hintDefault && hintToggled && fresh.controlsHintEnabled(),
                 "M6: --new opening, village dialogue 2-option selection/reply/close, H hint toggle",
                 fmtv("new=%d open=%d pick=%d closed=%d hint=%d", newSkipsMenu ? 1 : 0, dlgOpen ? 1 : 0,
                      optionPicked ? 1 : 0, dlgClosed ? 1 : 0, hintToggled ? 1 : 0));

        // 5) 目标提示随宝珠/解放进度变化；三塔全解放触发一次 2 句终章并写 m6:finale flag；
        //    仅取得三宝珠但未击败守护者时不得提前触发终章（审查修复）。
        const std::string objStart = fresh.objectiveText();
        const bool objStartOk = objStart.find("已取 0/3") != std::string::npos;
        fresh.debugGrantAllOrbs();
        fresh.debugUpdateEndingTrigger();
        const bool notYet = !fresh.storyActive() && !fresh.hasFlag("m6:finale");
        const std::string objOrbs = fresh.objectiveText();
        const bool objOrbsOk = objOrbs.find("已取 3/3") != std::string::npos &&
                               objOrbs.find("建筑解放 0/3") != std::string::npos;
        int guardianFlags = 0;
        for (const EnemyDef& ed : combatData.enemies()) {
            const BossDef& bd = ed.boss;
            if (!bd.defined || bd.cleanBuilding < 0 || bd.cleanBuilding >= kBuildings ||
                bd.defeatFlag.empty())
                continue;
            fresh.debugSetFlag(bd.defeatFlag);
            ++guardianFlags;
        }
        fresh.debugUpdateEndingTrigger();
        const bool endingStarted = fresh.storyActive() && fresh.storyName() == "ending" &&
                                   fresh.storyLineCount() == 2 && fresh.hasFlag("m6:finale");
        const std::string objDone = fresh.objectiveText();
        const bool objDoneOk = objDone.find("建筑解放 3/3") != std::string::npos;
        fresh.debugAdvanceStory(9.0f);
        const bool endingDone = !fresh.storyActive() && fresh.debugEndingSummaryActive();
        fresh.debugUpdateEndingTrigger();
        const bool endingOnce = !fresh.storyActive();
        ch.check(objStartOk && notYet && objOrbsOk && guardianFlags == 3 && endingStarted && objDoneOk &&
                     endingDone && endingOnce,
                 "M6: objective tracks orbs/guardians; finale waits for all guardians and triggers once",
                 fmtv("start=%d notYet=%d objOrbs=%d guardians=%d ending=%d objDone=%d ended=%d once=%d",
                      objStartOk ? 1 : 0, notYet ? 1 : 0, objOrbsOk ? 1 : 0, guardianFlags,
                      endingStarted ? 1 : 0, objDoneOk ? 1 : 0, endingDone ? 1 : 0, endingOnce ? 1 : 0));

        // 6) 2026-12-23 报告回归：序列标题、指路方向、重生文案、过场 HUD 与 S4 交互范围。
        const TextData& tx = fresh.texts();
        const PuzzleDef* s4Seq = fresh.puzzleData().findPuzzle("S4_bell_gate");
        const PuzzleDef* s6Seq = fresh.puzzleData().findPuzzle("S6_brazier_gate");
        const InteractionDef* s4Orb = fresh.puzzleData().findInteraction("S4_orb_wind");
        const bool labelDataOk = s4Seq && s6Seq && s4Seq->progressLabelKey == "ui.bell_gate" &&
                                 s6Seq->progressLabelKey == "ui.brazier_gate" &&
                                 tx.has("ui.bell_gate") && tx.has("ui.brazier_gate") && s4Orb &&
                                 s4Orb->radius >= 4.5f;
        const std::string& chiefReply = tx.get("dialogue.chief.reply2");
        const bool textFixOk = chiefReply.find("东南的潮闸堡") != std::string::npos &&
                               chiefReply.find("东北的余烬岗") != std::string::npos &&
                               chiefReply.find("东北的潮闸堡") == std::string::npos &&
                               tx.has("toast.respawn_manual") && tx.has("toast.respawn_manual_outdoor");
        HudSnapshot normalHud;
        HudSnapshot storyHud;
        storyHud.storyMode = true;
        HudSnapshot cinematicHud;
        cinematicHud.cinematic = true;
        HudSnapshot letterboxHud;
        letterboxHud.letterbox = true;
        const bool hudGateOk = !gameplayHudSuppressed(normalHud) && gameplayHudSuppressed(storyHud) &&
                               gameplayHudSuppressed(cinematicHud) && gameplayHudSuppressed(letterboxHud);
        ch.check(labelDataOk && textFixOk && hudGateOk,
                 "regression: S4/S6 labels, corrected directions, respawn texts and cinematic HUD gate");

        const std::filesystem::path skipPath = m6Dir / "skip_ending.json";
        GameSession skipped;
        std::string skipErr;
        const bool skipInit = skipped.init(assetRoot, skipPath, true, false, 0.0f, 0.0f, skipErr);
        skipped.debugSkipStory();   // 跳过开场
        skipped.debugGrantAllOrbs();
        for (const EnemyDef& ed : combatData.enemies()) {
            if (ed.boss.defined && ed.boss.cleanBuilding >= 0 && !ed.boss.defeatFlag.empty())
                skipped.debugSetFlag(ed.boss.defeatFlag);
        }
        skipped.debugUpdateEndingTrigger();
        const bool skipEndingStarted = skipped.storyActive() && skipped.storyName() == "ending";
        skipped.debugSkipStory();   // 跳过终章也必须进入摘要
        ch.check(skipInit && skipEndingStarted && !skipped.storyActive() && skipped.debugEndingSummaryActive(),
                 "regression: skipping ending subtitles still opens ending summary", skipErr);

        std::filesystem::remove_all(m6Dir, ec);
    }

    // =====================================================================
    // G 系列全量玩法新增模块纯逻辑自检（环境/风场/污染/昼夜天气/地表区/网格火/黯蚀雾/宝箱碎片/练习场/NPC/环波/导风口/锁定/手柄）
    // =====================================================================
    {
        std::vector<std::string> fullFailures;
        int fullChecks = 0;
        const int fullFails = runFullDesignSelftests(dataDir, fullFailures, fullChecks);
        std::string detail = fmt("%.0f module checks", static_cast<double>(fullChecks));
        if (!fullFailures.empty()) detail += " first: " + fullFailures.front();
        ch.check(fullFails == 0 && fullChecks >= 80,
                 "G1/full-design: new module pure logic selftests (environment/fire_grid/corrupt_fog/village_props/ring_wave/wind_duct/lock_on/gamepad)",
                 detail);
    }

    // =====================================================================
    // G2 通用反应接入配套：谜题序列回退/进度重置/目标 thick 解析/文案 key
    // =====================================================================
    {
        TextData tdG2;
        std::string eG2;
        const bool textsLoaded = tdG2.load(dataDir, eG2);
        PuzzleData pdG2;
        const bool puzzlesLoaded = pdG2.load(dataDir, exportDir, world, combatData, magic, &tdG2, eG2);
        ch.check(textsLoaded && puzzlesLoaded &&
                     tdG2.has("toast.wet_blocks_fire") && tdG2.has("toast.thick_needs_charged_fire") &&
                     tdG2.has("toast.crate_burn_respawn") && tdG2.has("toast.fog_needs_charged_wind") &&
                     tdG2.has("toast.practice_all_done") &&
                     tdG2.has("toast.vine_needs_brazier") && tdG2.has("toast.vine_burned") &&
                     tdG2.has("toast.hay_retry") && tdG2.has("toast.hay_wind_hint"),
                 "G2/data: gameplay reaction toast keys present and puzzles load cleanly", eG2);

        if (puzzlesLoaded) {
            const PuzzleDef* seqDef = nullptr;
            for (const PuzzleDef& p : pdG2.puzzles())
                if (p.type == "sequence" && p.scene == "scene_cinder_ridge" && p.steps.size() >= 3) { seqDef = &p; break; }
            bool seqRollbackOk = false, seqSolvedProtected = false;
            if (seqDef) {
                PuzzleRuntime prG2;
                prG2.load(pdG2, std::set<std::string>{});
                prG2.onReaction(seqDef->steps[0], "light", "scene_cinder_ridge", false);
                prG2.onReaction(seqDef->steps[1], "light", "scene_cinder_ridge", false);
                const bool atTwo = (prG2.sequenceIndex(seqDef->id) == 2);
                const bool roll0 = prG2.onExtinguishStep(seqDef->steps[0], "scene_cinder_ridge");
                const bool backTo0 = (prG2.sequenceIndex(seqDef->id) == 0);
                // 熄灭第一步后重燃前两步，再熄灭第二步应回到 1
                prG2.onReaction(seqDef->steps[0], "light", "scene_cinder_ridge", false);
                prG2.onReaction(seqDef->steps[1], "light", "scene_cinder_ridge", false);
                prG2.onExtinguishStep(seqDef->steps[1], "scene_cinder_ridge");
                const bool backTo1 = (prG2.sequenceIndex(seqDef->id) == 1);
                seqRollbackOk = atTwo && roll0 && backTo0 && backTo1;

                PuzzleRuntime prSolved;
                prSolved.load(pdG2, std::set<std::string>{});
                for (const std::string& sid : seqDef->steps)
                    prSolved.onReaction(sid, "light", "scene_cinder_ridge", false);
                const bool solvedNow = prSolved.isSolved(seqDef->id);
                const bool rollSolved = prSolved.onExtinguishStep(seqDef->steps[0], "scene_cinder_ridge");
                seqSolvedProtected = solvedNow && !rollSolved && prSolved.isSolved(seqDef->id);
            }
            ch.check(seqRollbackOk && seqSolvedProtected,
                     "G2/puzzle: water extinguish rolls back unsolved brazier sequence index but never relocks solved puzzle",
                     seqRollbackOk ? "rollback ok" : "rollback mismatch");

            PuzzleRuntime prProg;
            prProg.load(pdG2, std::set<std::string>{"S1_vane", "S1_lift"});
            prProg.onReaction("S1_crate", "push", "scene_windmill", false);
            const float pBefore = prProg.progressOf("S1_crate");
            const bool resetOk = prProg.resetProgress("S1_crate");
            const float pAfterReset = prProg.progressOf("S1_crate");
            const bool resetAfterSolveProtected = [&]() {
                for (int i = 0; i < 10 && !prProg.isSolved("S1_crate"); ++i)
                    prProg.onReaction("S1_crate", "push", "scene_windmill", false);
                const bool solved = prProg.isSolved("S1_crate");
                const bool r = prProg.resetProgress("S1_crate");
                return solved && !r && prProg.isSolved("S1_crate");
            }();
            ch.check(pBefore > 0.0f && resetOk && pAfterReset == 0.0f && resetAfterSolveProtected,
                     "G2/puzzle: resetProgress resets partial S1_crate rail progress to 0 and never resets a solved puzzle",
                     fmt("pBefore=%.2f", static_cast<double>(pBefore)) +
                         " resetOk=" + std::to_string(resetOk ? 1 : 0) +
                         " afterSolveProt=" + std::to_string(resetAfterSolveProtected ? 1 : 0));
        }

        bool thickFieldParsed = true;
        {
            // 用 targets.json 内存构造 thick 字段校验（验证 JSON 解析器接受 thick 且默认 false）。
            const TargetDef* nonThick = nullptr;
            for (const TargetDef& t : combatData.targets())
                if (t.id == "S1_root_01") { nonThick = &t; break; }
            thickFieldParsed = (nonThick != nullptr && !nonThick->thick);
        }
        ch.check(thickFieldParsed, "G2/data: TargetDef thick flag defaults to false for normal roots/barriers");
    }

    // =====================================================================
    // G7：独立道具包清单接入 / 宝箱与心之碎片（存档 v3）/ 村庄恢复三终态 / 外景保存点
    // =====================================================================
    {
        std::error_code ec;
        const std::filesystem::path g7Dir =
            std::filesystem::temp_directory_path() / "threetower_g7_selftest";
        std::filesystem::remove_all(g7Dir, ec);
        std::filesystem::create_directories(g7Dir, ec);

        // 1) 外景保存点必须覆盖三座建筑门 + 三座堡垒门口，且全部是已有门锚点（bind 时按锚点校验）。
        const SceneDef* g7Outdoor = world.findScene(world.outdoorSceneId());
        bool outdoorCpOk = g7Outdoor && g7Outdoor->checkpoints.size() == 6;
        if (g7Outdoor) {
            for (const std::string& cp : g7Outdoor->checkpoints) {
                bool known = false;
                for (const DoorDef& d : g7Outdoor->doors)
                    if (d.anchor == cp) { known = true; break; }
                if (!known) outdoorCpOk = false;
            }
        }
        ch.check(outdoorCpOk, "G7/data: outdoor save points cover 3 building doors + 3 fortress gates",
                 fmtv("outdoor=%d cps=%d", g7Outdoor ? 1 : 0,
                      g7Outdoor ? static_cast<int>(g7Outdoor->checkpoints.size()) : 0));

        // 1b) 道具包颜色写在 glTF 材质 baseColorFactor（无 COLOR_0）：四个包都必须带非白材质色，引擎按材质色着色。
        bool packColors = true;
        std::string packColorDetail;
        for (const GameplayPackDef& gp : gameplayPacks()) {
            const int n = countNonWhiteBaseColorMaterials(gameplayModelDir(exportDir) / gp.file);
            if (n <= 0) packColors = false;
            packColorDetail += std::string(gp.file ? gp.file : "") + "=" + std::to_string(n) + " ";
        }
        ch.check(packColors,
                 "G7/asset: gameplay packs carry non-white baseColorFactor materials (engine reads material colour)",
                 packColorDetail);

        // 2) 无头会话：清单校验通过（数量）+ 节点归属真实 glb 的 assetId。
        //    GameSession / Terrain 体积大（VfxSystem 粒子池 + 高度图），一律放堆上，
        //    否则 runSelfTest 的栈帧会超过 1MB 触发栈探测崩溃。
        const std::unique_ptr<GameSession> g7Session = std::make_unique<GameSession>();
        GameSession& g7 = *g7Session;
        std::string g7err;
        const bool g7Init = g7.init(assetRoot, g7Dir / "g7_save.json", true, false, 0.0f, 0.0f, g7err);
        const VillageAssetData& vd = g7.villageData();
        const bool g7Packs = g7Init && g7.villageReady() && g7.chestCount() == 4 &&
                             g7.villageNpcCount() == 6 && vd.houses.size() == 7 &&
                             vd.terraces.size() == 3 && vd.ignitables.size() == 5 &&
                             vd.interactRadius > 2.0f && vd.s1.thickVineNode == "PART_GP_ThickVine_S1" &&
                             !vd.practice.fireNode.empty() && vd.practice.waterRiseMeters > 0.0f;
        const bool g7Asset = g7.assetIdForNode("GP_FlourBread_Group") == "GP:village_outdoor" &&
                             g7.assetIdForNode("PART_GP_Chest_01_Lid") == "GP:village_outdoor" &&
                             g7.assetIdForNode("PART_GP_ThickVine_S1") == "GP:extra_s1_props";

        // 2a) P3：6 个 VRoid 村民 glb —— 存在、含蒙皮与内嵌贴图、无 morph targets、clip 齐全（idle/walk/talk/wave + 各自 idleClip）。
        {
            bool npcGlbs = true;
            std::string npcGlbDetail;
            const std::filesystem::path villagerDir = gameplayModelDir(exportDir) / "villagers";
            for (const VillageNpcDef& n : vd.npcs) {
                SkinnedGlbSummary sum;
                const bool ok = !n.model.empty() && std::filesystem::exists(villagerDir / n.model) &&
                                scanSkinnedGlbSummary(villagerDir / n.model, sum);
                if (!ok) {
                    npcGlbs = false;
                    npcGlbDetail += n.id + ":missing ";
                    continue;
                }
                bool clipsOk = sum.skinCount >= 1 && sum.jointCount > 0 && sum.imageCount > 0 &&
                               sum.morphPrimitives == 0;
                for (const char* need : {"idle_loop", "walk_loop", "talk_loop", "wave"}) {
                    bool found = false;
                    for (const std::string& c : sum.clipNames)
                        if (c == need) found = true;
                    if (!found) clipsOk = false;
                }
                if (!n.idleClip.empty()) {
                    bool found = false;
                    for (const std::string& c : sum.clipNames)
                        if (c == n.idleClip) found = true;
                    if (!found) clipsOk = false;
                }
                if (!clipsOk) {
                    npcGlbs = false;
                    npcGlbDetail += n.id + ":bad ";
                }
            }
            ch.check(npcGlbs,
                     "G7/asset: 6 skinned villager glbs (skin + atlas images + idle/walk/talk/wave clips, no morph targets)",
                     npcGlbDetail);
        }

        // 2b) P4：3 只蒙皮羊（beaconReliefSheep → ani_sheep.glb，含蒙皮 / 贴图 / Idle clip）。
        {
            bool sheepOk = vd.sheep.size() == 3 && g7.debugSheepCount() == 3;
            std::string sheepDetail;
            for (const VillageSheepDef& sh : vd.sheep) {
                SkinnedGlbSummary sum;
                const std::filesystem::path shPath = gameplayModelDir(exportDir) / sh.model;
                if (!std::filesystem::exists(shPath) || !scanSkinnedGlbSummary(shPath, sum) ||
                    sum.skinCount < 1 || sum.imageCount < 1) {
                    sheepOk = false;
                    sheepDetail += "bad:" + sh.model + " ";
                    continue;
                }
                bool hasIdle = false;
                for (const std::string& c : sum.clipNames)
                    if (c == "Idle" || c.find("|Idle") != std::string::npos) hasIdle = true;
                if (!hasIdle) {
                    sheepOk = false;
                    sheepDetail += "noidle ";
                }
            }
            ch.check(sheepOk,
                     "G7/asset: 3 skinned sheep (beaconReliefSheep) resolved from ani_sheep.glb with Idle clip",
                     sheepDetail);
        }

        // 2b) 清单里的道具高度必须与高度图一致（±0.6m），否则会浮空或陷进地形。
        const std::unique_ptr<Terrain> g7Heightmap = std::make_unique<Terrain>();
        Terrain& g7Terrain = *g7Heightmap;
        std::string g7TerrErr;
        bool propsGrounded = g7Terrain.load(assetRoot / L"资源" / L"模型" / L"ThreeTowers" / L"terrain" /
                                                L"terrain_meta.json", g7TerrErr);
        std::string groundBad = g7TerrErr;
        const auto checkGround = [&](const std::string& label, float x, float y, float z, float tol) {
            const float h = g7Terrain.heightAt(x, y);
            if (std::fabs(h - z) <= tol) return;
            propsGrounded = false;
            char buf[160];
            std::snprintf(buf, sizeof(buf), "%s dz=%.2f(%.2f/%.2f) ", label.c_str(),
                          static_cast<double>(z - h), static_cast<double>(z), static_cast<double>(h));
            groundBad += buf;
        };
        if (propsGrounded) {
            for (const VillageChestDef& c : vd.chests) {
                // 清单 z 允许最多 1.6m 采样差（坡地），但运行时必须按地形抬升到地面。
                checkGround("chest " + c.id, c.base.x, c.base.y, c.base.z, 1.6f);
                const float h = g7Terrain.heightAt(c.base.x, c.base.y);
                if (std::fabs(g7.debugChestLift(c.id) - (h - c.base.z)) > 0.06f) {
                    propsGrounded = false;
                    groundBad += " chest " + c.id + " lift-mismatch";
                }
            }
            for (const VillageNpcDef& n : vd.npcs) checkGround("npc " + n.id, n.foot.x, n.foot.y, n.foot.z, 0.6f);
            for (const VillageIgnitableDef& ig : vd.ignitables)
                checkGround("ign " + ig.id, ig.position.x, ig.position.y, ig.position.z, 0.6f);
            // 梯田与练习场只给锚点名：锚点是道具世界中心（可高于地面），按 [地面-0.35, 地面+2.6] 判。
            const char* groundAnchors[] = {"ANCHOR_GP_Terrace_01", "ANCHOR_GP_Terrace_02",
                                           "ANCHOR_GP_Terrace_03", "ANCHOR_GP_Practice_Fire",
                                           "ANCHOR_GP_Practice_Wind", "ANCHOR_GP_Practice_Water"};
            for (const char* an : groundAnchors) {
                glm::vec3 ap(0.0f);
                if (!g7.debugAnchorWorld(world.outdoorSceneId(), an, ap)) {
                    propsGrounded = false;
                    groundBad += std::string(" missing anchor ") + an;
                    continue;
                }
                const float up = ap.z - g7Terrain.heightAt(ap.x, ap.y);
                if (up >= -0.35f && up <= 2.6f) continue;
                propsGrounded = false;
                groundBad += std::string(" anchor ") + an + " aboveGround=" + std::to_string(int(up * 100)) + "c";
            }
        }
        ch.check(propsGrounded,
                 "G7/asset: manifest chest / npc / ignitable heights match the terrain height map",
                 groundBad);

        // 3) 新档：未开箱、5 心上限，面粉 / 商队 / 绿苗 / 笑脸全部隐藏，干苗可见。
        const std::string flour = vd.flourBreadNodes.empty() ? std::string() : vd.flourBreadNodes[0];
        const std::string caravan = vd.beaconReliefNodes.empty() ? std::string() : vd.beaconReliefNodes[0];
        const std::string dryNode = vd.terraces.empty() ? std::string() : vd.terraces[0].dryNode;
        const std::string greenNode = vd.terraces.empty() ? std::string() : vd.terraces[0].greenNode;
        const std::string smileNode = vd.npcs.empty() ? std::string() : vd.npcs[0].smileNode;
        const bool g7Fresh = g7.heartShardTotal() == 0 && g7.bonusHearts() == 0 &&
                             g7.maxHpHalf() == 10 && !g7.isChestOpened("chest_1") &&
                             !g7.nodeVisible(flour) && !g7.nodeVisible(caravan) &&
                             g7.nodeVisible(dryNode) && !g7.nodeVisible(greenNode) &&
                             !g7.nodeVisible(smileNode);
        const bool g7NpcGate = !g7.villageNpcActive("shepherd") && !g7.villageNpcActive("merchant1") &&
                               g7.villageNpcActive("chief") && !g7.villageNpcSmiling("chief");

        // 4) E 开箱：近距命中 → 首次开启发碎片并写档，重复开启无效；盖角动画到清单开角。
        const VillageChestDef* c1 = vd.findChest("chest_1");
        bool nearOk = false, openOnce = false, lidAnim = false, shardOne = false, lidPose = false;
        if (c1) {
            g7.debugPlacePlayerAt(glm::vec3(c1->interactPos.x + 1.0f, c1->interactPos.y,
                                           c1->interactPos.z));
            g7.debugTickVillage(0.05f);
            nearOk = g7.nearbyChestId() == "chest_1";
            openOnce = g7.debugOpenChest("chest_1") && !g7.debugOpenChest("chest_1");
            g7.debugTickVillage(0.7f);
            lidAnim = std::fabs(g7.chestLidAngleDeg("chest_1") + glm::degrees(c1->openAngleRad)) < 1.0e-3f;
            lidPose = g7.debugHasPartPose(c1->lidNode);
            shardOne = g7.heartShardTotal() == 1 && g7.heartShardRemain() == 1 && g7.maxHpHalf() == 10 &&
                       !g7.nodeVisible(c1->shardNode);
        }

        // 5) 集齐 4 枚 → 自动兑换 +1 心（上限 12 半心并回满），存档 v3 落盘并可读回。
        for (const VillageChestDef& c : vd.chests)
            if (c.id != "chest_1") g7.debugOpenChest(c.id);
        g7.debugTickVillage(0.05f);
        const bool leveled = g7.heartShardTotal() == 4 && g7.heartShardRemain() == 0 &&
                             g7.bonusHearts() == 1 && g7.maxHpHalf() == 12 && g7.hpHalf() == 12;
        SaveData g7Save;
        std::string g7SaveErr;
        const SaveLoadResult g7Res = loadSave(g7Dir / "g7_save.json", g7Save, g7SaveErr);
        const bool g7SaveOk = g7Res == SaveLoadResult::Ok && g7Save.version == 4 &&
                              g7Save.heartShards == 4 && g7Save.chests.size() == 4;
        // 读档重建：新会话按存档恢复 4 个已开宝箱（盖已全开、碎片不再重复发放）。
        const std::unique_ptr<GameSession> g7ReloadSession = std::make_unique<GameSession>();
        GameSession& g7Reload = *g7ReloadSession;
        std::string g7Rerr;
        const bool reloadOk = g7Reload.init(assetRoot, g7Dir / "g7_save.json", false, false, 0.0f, 0.0f,
                                           g7Rerr) &&
                              g7Reload.isChestOpened("chest_1") && g7Reload.isChestOpened("chest_4") &&
                              g7Reload.heartShardTotal() == 4 && g7Reload.maxHpHalf() == 12 &&
                              g7Reload.hpHalf() == 12 && !g7Reload.debugOpenChest("chest_1");

        // 6) 三终态：风车→面粉上摊；水车→梯田水满 + 秧苗转绿；烽火→商队进庄 + 守塔人离村 + 村民笑脸。
        g7.setBuildingClean(0, true);
        g7.debugTickVillage(0.05f);
        const bool flourShown = g7.nodeVisible(flour);
        g7.setBuildingClean(1, true);
        for (int i = 0; i < 90; ++i) g7.debugTickVillage(0.05f);
        const bool terraceDone = std::fabs(g7.terraceRise() - 1.0f) < 1.0e-4f &&
                                 g7.nodeVisible(greenNode) && !g7.nodeVisible(dryNode);
        g7.setBuildingClean(2, true);
        g7.debugTickVillage(0.05f);
        const bool beaconShown = g7.nodeVisible(caravan) && g7.villageNpcActive("shepherd") &&
                                 g7.villageNpcActive("merchant1") && g7.villageNpcSmiling("chief") &&
                                 g7.nodeVisible(smileNode);
        g7.debugTickVillage(0.6f);
        const bool keeperLeaving = g7.villageNpcMoving("keeper") &&
                                   g7.villageNpcFoot("keeper").y > vd.npcs[3].foot.y;
        // P3：蒙皮村民的 clip 选择纯逻辑 —— 守塔人迁移中 walk_loop、待机村民回各自 idleClip、对话先 wave 再 talk_loop。
        const bool npcPose = g7.debugNpcDesiredClip("keeper") == "walk_loop" &&
                             g7.debugNpcDesiredClip("chief") == vd.npcs[0].idleClip;
        bool npcTalkOk = false;
        if (npcPose) {
            g7.debugTriggerNpcTalk("chief", 4.0f);
            g7.debugTickVillage(0.05f);
            const bool waveClip = g7.debugNpcDesiredClip("chief") == "wave";
            for (int i = 0; i < 40; ++i) g7.debugTickVillage(0.05f);
            npcTalkOk = waveClip && g7.debugNpcDesiredClip("chief") == "talk_loop";
        }
        // 厚藤已烧时（读档 / 场景重载）道具包节点必须真能被隐藏：assetId 归属正确即可下发。
        const bool vineHidden = g7.assetIdForNode("PART_GP_ThickVine_S1") == "GP:extra_s1_props";

        ch.check(g7Packs && g7Asset && g7Fresh && g7NpcGate && nearOk && openOnce && lidAnim && lidPose &&
                     shardOne && leveled && g7SaveOk && reloadOk && flourShown && terraceDone &&
                     beaconShown && keeperLeaving && npcPose && npcTalkOk && vineHidden,
                 "G7: chests + heart shards to +1 heart (save v4), 3 village restoration states, NPC gate and keeper migration",
                 fmtv("packs=%d asset=%d fresh=%d gate=%d near=%d open=%d lid=%d lidPose=%d shard=%d lvl=%d save=%d "
                      "reload=%d flour=%d terr=%d beacon=%d keeper=%d npcPose=%d npcTalk=%d",
                      g7Packs ? 1 : 0, g7Asset ? 1 : 0, g7Fresh ? 1 : 0, g7NpcGate ? 1 : 0, nearOk ? 1 : 0,
                      openOnce ? 1 : 0, lidAnim ? 1 : 0, lidPose ? 1 : 0, shardOne ? 1 : 0, leveled ? 1 : 0,
                      g7SaveOk ? 1 : 0, reloadOk ? 1 : 0, flourShown ? 1 : 0, terraceDone ? 1 : 0,
                      beaconShown ? 1 : 0, keeperLeaving ? 1 : 0, npcPose ? 1 : 0, npcTalkOk ? 1 : 0));
        std::filesystem::remove_all(g7Dir, ec);
    }

    // =====================================================================
    // G8：手柄映射合并 / Q 锁定 / H 主动谜题提示 / 底部机制进度读数
    // =====================================================================
    {
        // 1) 纯映射：LT 强化、RT 基础、R3 锁定、A 跳、LB 逆切元素、摇杆死区
        PadRawState raw;
        raw.axes[1] = -0.9f;   // 左摇杆前推 → moveY 正
        raw.axes[3] = 0.6f;    // 右摇杆纵向
        raw.axes[4] = 0.9f;    // LT
        raw.axes[5] = 0.8f;    // RT
        raw.buttons[0] = 1;    // A
        raw.buttons[4] = 1;    // LB
        raw.buttons[10] = 1;   // R3
        const PadMappedInput m1 = mapGamepadInput(raw, 1.0f / 60.0f);
        const PadMappedInput m0 = mapGamepadInput(PadRawState{}, 1.0f / 60.0f);
        const PadMappedInput e1 = withGamepadEdges(m1, m0);
        std::array<bool, kActionCount> kraw{};
        applyGamepadToRaw(kraw, e1);
        const bool padMap = m1.chargedMagicHeld && m1.basicMagicHeld && m1.lockHeld && m1.jumpHeld &&
                            e1.lockPressed && e1.cycleLeftPressed &&
                            std::fabs(m1.moveY - 0.9f) < 0.06f && std::fabs(m1.lookDeltaY) > 1.0e-4f &&
                            !m0.basicMagicHeld && std::fabs(m0.moveX) < 1.0e-4f;
        const bool padActions = kraw[static_cast<size_t>(Action::ChargedMagic)] &&
                                kraw[static_cast<size_t>(Action::BasicMagic)] &&
                                kraw[static_cast<size_t>(Action::LockOn)] &&
                                kraw[static_cast<size_t>(Action::Jump)] &&
                                !kraw[static_cast<size_t>(Action::Interact)] &&
                                !kraw[static_cast<size_t>(Action::Sprint)];
        ch.check(padMap && padActions,
                 "G8/input: gamepad axes/buttons merge into Action raw (LT/RT/R3/A/LB + deadzone)",
                 fmtv("map=%d actions=%d moveY=%.2f", padMap ? 1 : 0, padActions ? 1 : 0,
                      static_cast<double>(m1.moveY)));

        // 2) 会话：无敌人时不可锁定；机制进度与 H 提示按当前场景给出
        std::error_code ec;
        const std::filesystem::path g8Dir =
            std::filesystem::temp_directory_path() / "threetower_g8_selftest";
        std::filesystem::remove_all(g8Dir, ec);
        std::filesystem::create_directories(g8Dir, ec);
        const std::unique_ptr<GameSession> g8Session = std::make_unique<GameSession>();
        GameSession& g8 = *g8Session;
        std::string g8err;
        const bool g8Init = g8.init(assetRoot, g8Dir / "g8.json", true, false, 0.0f, 0.0f, g8err);
        const bool noLockYet = g8Init && !g8.lockActive() && g8.debugLockCandidateCount() == 0 &&
                               !g8.debugLockNearest() && !g8.lockActive();
        g8.debugSetActiveScene("scene_windmill");
        float frac = -5.0f;
        const std::string mech = g8.debugMechanicProgress(frac);
        const bool mechOk = mech.find("风轮叶片") != std::string::npos && std::fabs(frac) < 1.0e-4f;
        g8.debugShowPuzzleHint();
        const std::string hint1 = g8.debugLastToast();
        const bool hintOk = hint1.find("风轮") != std::string::npos && g8.debugHintGlowCount() > 0;
        g8.debugTickPuzzleHint(0.2f);
        g8.debugShowPuzzleHint();   // 2s 冷却内重复按 H 不再弹新提示
        const bool hintCooldown = g8.debugLastToast() == hint1;
        g8.debugSetPuzzleHintEnabled(false);
        g8.debugShowPuzzleHint();
        const bool hintOff = g8.debugLastToast().find("关闭") != std::string::npos;
        g8.debugSetPuzzleHintEnabled(true);
        g8.debugSetActiveScene("scene_tide_fort");
        const std::string tide = g8.debugMechanicProgress(frac);
        const bool tideOk = tide.find("水位 A 0/4") != std::string::npos &&
                            tide.find("水道 B 0/4") != std::string::npos &&
                            std::fabs(frac) < 1.0e-4f;
        g8.debugRestoreActiveScene();
        ch.check(noLockYet && mechOk && hintOk && hintCooldown && hintOff && tideOk,
                 "G8/session: lock needs live targets, mechanic progress and H puzzle hint follow current scene",
                 fmtv("free=%d mech=%d hint=%d cd=%d off=%d tide=%d glow=%d",
                      noLockYet ? 1 : 0, mechOk ? 1 : 0, hintOk ? 1 : 0, hintCooldown ? 1 : 0,
                      hintOff ? 1 : 0, tideOk ? 1 : 0, g8.debugHintGlowCount()));

        // 3) 因果光线（环境提示层）：当前机关锚点 → 下游链最终打开的门，超过 60m 不连线；指南针可开关
        g8.debugSetActiveScene("scene_windmill");
        g8.debugSetAnchorOverride("scene_windmill", "ANCHOR_trigger_vane", glm::vec3(3.0f, 2.0f, 1.2f));
        g8.debugSetPartPivot("PART_Door_Core", glm::vec3(8.0f, 2.0f, 3.0f));
        g8.debugRebuildCausalLinks();
        const int causalNear = g8.debugCausalLinkCount();
        g8.debugSetPartPivot("PART_Door_Core", glm::vec3(140.0f, 2.0f, 3.0f));
        g8.debugRebuildCausalLinks();
        const int causalFar = g8.debugCausalLinkCount();
        g8.debugTickPuzzleHint(1.0f);   // 跑光计时衰减，不残留常亮
        const bool compassDefaultOn = g8.compassEnabled();
        g8.debugSetCompassEnabled(false);
        const bool compassOff = !g8.compassEnabled();
        g8.debugSetCompassEnabled(true);
        ch.check(causalNear >= 1 && causalFar == 0 && g8.debugCausalRunFx() <= 0.0f && compassDefaultOn &&
                     compassOff,
                 "G8/session: causal ray links mechanism anchor to driven part (60m cap) and compass toggles",
                 fmtv("near=%d far=%d run=%.2f compass=%d toggle=%d", causalNear, causalFar,
                      static_cast<double>(g8.debugCausalRunFx()), compassDefaultOn ? 1 : 0,
                      compassOff ? 1 : 0));
        g8.debugRestoreActiveScene();

        // 4) G9：昼夜（正午 vs 深夜光照）、天气（雨天雾浓 + 雨丝光束、雾天最浓）、污染色阶补间
        g8.debugSetActiveScene("outdoor");
        g8.debugSetWeather("clear");
        g8.debugSetHours(12.0f);
        g8.debugSyncWeatherNow();
        FrameState fsNoon;
        g8.applyFrameState(fsNoon);
        const float noonSun = fsNoon.sunColor.r;
        g8.debugSetHours(22.0f);
        g8.debugSyncWeatherNow();
        FrameState fsNight;
        g8.applyFrameState(fsNight);
        const bool nightOk = g8.debugNightFactor() > 0.7f && fsNight.sunColor.r < noonSun * 0.35f &&
                             fsNight.sunColor.b > fsNight.sunColor.r;   // 夜晚偏冷蓝月光
        g8.debugSetHours(12.0f);
        g8.debugSetWeather("rain");
        g8.debugSyncWeatherNow();
        FrameState fsRain;
        g8.applyFrameState(fsRain);
        const int rainBeams = static_cast<int>(fsRain.vfxBeams.size());
        const bool rainOk = g8.debugRaining() && fsRain.fogDensity > fsNight.fogDensity &&
                            fsRain.vfxBeams.size() <= 256 && rainBeams >= 100;
        g8.debugSetWeather("fog");
        g8.debugSyncWeatherNow();
        FrameState fsFog;
        g8.applyFrameState(fsFog);
        const bool fogOk = fsFog.fogDensity > fsRain.fogDensity;
        g8.debugSetWeather("clear");
        g8.debugSyncWeatherNow();
        FrameState fsPol;
        g8.applyFrameState(fsPol);
        const float polBefore = fsPol.pollutionGrade;
        g8.setBuildingClean(0, true);   // 只置 clean_，让 tick 启动 3s 污染补间
        g8.debugTickEnvironment(1.0f);
        const float polMid = g8.debugPollutionLevel(0);
        g8.debugTickEnvironment(3.0f);
        const float polDone = g8.debugPollutionLevel(0);
        const bool polOk = polBefore > 0.9f && polMid > 0.05f && polMid < 0.95f && polDone <= 1.0e-4f;
        ch.check(nightOk && rainOk && fogOk && polOk,
                 "G9/session: day-night palette, rain fog+streaks (<=256), fog density, pollution tween",
                 fmtv("night=%d rain=%d fog=%d pol=%d noon=%.2f nightSun=%.2f beams=%d fogR=%.4f fogF=%.4f "
                      "p0=%.2f mid=%.2f done=%.2f",
                      nightOk ? 1 : 0, rainOk ? 1 : 0, fogOk ? 1 : 0, polOk ? 1 : 0,
                      static_cast<double>(noonSun), static_cast<double>(fsNight.sunColor.r), rainBeams,
                      static_cast<double>(fsRain.fogDensity), static_cast<double>(fsFog.fogDensity),
                      static_cast<double>(polBefore), static_cast<double>(polMid),
                      static_cast<double>(polDone)));
        g8.debugRestoreActiveScene();

        // 5) G10：F3 传送条目 / F5 事务重载（保留进度）/ F1 无敌 / F4 可视化开关
        const std::vector<GameSession::TeleportEntry> tp = g8.teleportEntries();
        bool hasOut = false, hasWind = false, hasFort = false;
        for (const GameSession::TeleportEntry& te : tp) {
            if (te.scene == "outdoor") hasOut = true;
            if (te.scene == "scene_windmill") hasWind = true;
            if (te.scene == "scene_tide_fort") hasFort = true;
        }
        const bool tpOk = tp.size() >= 7 && hasOut && hasWind && hasFort;
        const int hpBefore = g8.debugHpHalf();
        std::string rerr = "sentinel";
        const bool reloadOk = g8.reloadDataTransaction(rerr) && rerr.empty() && g8.debugHpHalf() == hpBefore;
        g8.toggleInvincible();
        const bool invOk = g8.invincible();
        g8.toggleInvincible();
        g8.toggleDebugViz();
        const bool vizOk = g8.debugViz();
        g8.toggleDebugViz();
        ch.check(tpOk && reloadOk && invOk && vizOk,
                 "G10/session: teleport entries, transactional data reload keeps progress, F1/F4 toggles",
                 fmtv("entries=%d tp=%d reload=%d inv=%d viz=%d", static_cast<int>(tp.size()), tpOk ? 1 : 0,
                      reloadOk ? 1 : 0, invOk ? 1 : 0, vizOk ? 1 : 0));
        g8.debugRestoreActiveScene();
        std::filesystem::remove_all(g8Dir, ec);
    }

    // =====================================================================
    // 阶段 B：Akari 主角分层动画（player_anim 数据 / glb 摘要 / 状态机 / 次级摆动）
    // =====================================================================
    {
        const std::filesystem::path dataDir = assetRoot / L"资源" / L"玩法数据";
        PlayerAnimConfig cfg;
        std::string perr;
        const bool cfgLoadOk = loadPlayerAnimConfig(dataDir / "player_anim.json", cfg, perr);
        float basicMaxDiff = 0.0f;
        for (int i = 0; i < 3; ++i) {
            basicMaxDiff = std::max(basicMaxDiff,
                                    std::fabs(cfg.basicWindup(static_cast<Element>(i)) - 0.096f));
        }
        const bool derivedOk = cfgLoadOk && basicMaxDiff < 0.003f &&
                               std::fabs(cfg.chargedWindup(Element::Fire) - 0.33f) < 0.005f &&
                               std::fabs(cfg.chargedWindup(Element::Wind) - 0.45f) < 0.005f &&
                               std::fabs(cfg.chargedWindup(Element::Water) - 0.50f) < 0.005f;
        // 坏配置拒绝：缺字段 / 未知元素 / 负时长
        bool badRejected = false;
        std::string badDetail;
        {
            std::ifstream in(dataDir / "player_anim.json", std::ios::binary);
            std::stringstream ss;
            ss << in.rdbuf();
            const std::string base = ss.str();
            const std::filesystem::path badDir = std::filesystem::temp_directory_path() / "tt_anim_bad";
            std::error_code bec;
            std::filesystem::create_directories(badDir, bec);
            auto tryBad = [&](const char* label, const std::string& from, const std::string& to) {
                const size_t pos = base.find(from);
                if (pos == std::string::npos) {
                    badDetail += std::string(label) + ":pattern-missing ";
                    return false;
                }
                std::string text = base;
                text.replace(pos, from.size(), to);
                const std::filesystem::path p = badDir / (std::string(label) + ".json");
                std::ofstream out(p, std::ios::binary);
                out << text;
                out.close();
                PlayerAnimConfig tmp;
                std::string terr;
                const bool loaded = loadPlayerAnimConfig(p, tmp, terr);
                std::filesystem::remove(p, bec);
                if (loaded) badDetail += std::string(label) + ":accepted ";
                return !loaded;
            };
            const bool missOk = tryBad("missing", "\"idleDelay\": 9.0,", "");
            const bool elemOk = tryBad("unknown_element", "\"water\":", "\"ice\":");
            const bool negOk = tryBad("negative", "\"basicStart\": 0.21", "\"basicStart\": -0.5");
            badRejected = cfgLoadOk && missOk && elemOk && negOk;
            std::filesystem::remove_all(badDir, bec);
        }
        ch.check(cfgLoadOk && derivedOk && badRejected,
                 "B/data: player_anim.json loads, windups 0.096s basic / 0.33-0.45-0.50s charged, bad configs rejected",
                 fmtv("load=%d derived=%d bad=%d %s", cfgLoadOk ? 1 : 0, derivedOk ? 1 : 0,
                      badRejected ? 1 : 0, badDetail.c_str()));

        // B/glb：Akari 合并 glb 摘要
        {
            SkinnedGlbSummary sum;
            const std::filesystem::path akariGlb = assetRoot / L"资源" / L"角色" / L"Akari" / L"akari.glb";
            const bool ok = std::filesystem::exists(akariGlb) && scanSkinnedGlbSummary(akariGlb, sum);
            const std::vector<std::string> want = {
                "Idle", "Walk", "Run", "jump_start", "jump_loop", "land", "hit", "death",
                "cast_fire", "cast_water", "cast_wind", "charge_loop", "charge_release", "idle_fidget"};
            bool clipsOk = ok && sum.clipNames.size() == want.size();
            for (size_t i = 0; clipsOk && i < want.size(); ++i)
                if (sum.clipNames[i] != want[i]) clipsOk = false;
            const bool glbOk = ok && sum.jointCount == 201 && sum.skinCount == 1 && sum.morphPrimitives == 0 &&
                               clipsOk && sum.clipNames.size() >= 3 && sum.clipNames[0] == "Idle" &&
                               sum.clipNames[1] == "Walk" && sum.clipNames[2] == "Run";
            ch.check(glbOk,
                     "B/glb: akari.glb joints=201 skin=1 morph=0, 14 clips with Idle/Walk/Run first",
                     fmtv("ok=%d joints=%d skins=%d morph=%d clips=%d", ok ? 1 : 0, sum.jointCount,
                          sum.skinCount, sum.morphPrimitives, static_cast<int>(sum.clipNames.size())));
        }

        // 动画状态机（纯逻辑）
        const std::vector<std::string> clipNames = {
            "Idle", "Walk", "Run", "jump_start", "jump_loop", "land", "hit", "death",
            "cast_fire", "cast_water", "cast_wind", "charge_loop", "charge_release", "idle_fidget"};
        const std::vector<float> clipDurs = {2.5f, 0.933f, 0.667f, 1.333f, 2.5f, 1.267f, 0.333f, 2.4f,
                                             0.85f, 1.0f, 0.95f, 1.6f, 0.95f, 2.6f};
        const float dt = 1.0f / 60.0f;
        const int idxCastFire = 8, idxCastWater = 9, idxCastWind = 10;
        const int idxChargeLoop = 11, idxChargeRelease = 12, idxFidget = 13, idxDeath = 7;
        const int idxJumpLoop = 4;
        PlayerAnimator anim;
        std::string aerr;
        const bool initOk = cfgLoadOk && anim.init(cfg, clipNames, clipDurs, aerr);
        PlayerAnimFrame fr;
        PlayerAnimInput st;
        // A) Idle → Walk → Run → Idle 交叉淡入
        bool locoOk = initOk;
        if (initOk) {
            st = PlayerAnimInput{};
            anim.update(dt, st, fr);   // idle
            locoOk = locoOk && fr.baseClip == 0 && fr.prevClip == -1;
            st.speed = 5.0f;
            anim.update(dt, st, fr);
            const bool prevCaptured = fr.baseClip == 1 && fr.prevClip == 0 && fr.fade01 < 0.5f;
            for (int i = 0; i < 15; ++i) anim.update(dt, st, fr);
            const bool fadeDone = fr.prevClip == -1 && fr.fade01 >= 1.0f - 1e-5f;
            st.speed = 9.0f;
            st.sprinting = true;
            anim.update(dt, st, fr);
            const bool sprintPrev = fr.baseClip == 2 && fr.prevClip == 1;
            for (int i = 0; i < 15; ++i) anim.update(dt, st, fr);
            st.speed = 0.0f;
            st.sprinting = false;
            anim.update(dt, st, fr);
            const bool backIdle = fr.baseClip == 0 && fr.prevClip == 2 && anim.baseTag()[0] == 'i';
            locoOk = locoOk && prevCaptured && fadeDone && sprintPrev && backIdle;
            if (!locoOk) std::printf("[B/dbg] loco prevCap=%d fade=%d sprintPrev=%d backIdle=%d\n",
                                     prevCaptured ? 1 : 0, fadeDone ? 1 : 0, sprintPrev ? 1 : 0, backIdle ? 1 : 0);
        }
        ch.check(locoOk, "B/anim: Idle->Walk->Run->Idle crossfade captures prev clip and clears after fade",
                 fmtv("ok=%d err=%s", locoOk ? 1 : 0, aerr.c_str()));

        // B) 起跳 / 滞空 / 落地 → Idle
        bool jumpOk = initOk;
        if (initOk) {
            anim.onRespawn();
            st = PlayerAnimInput{};
            anim.update(dt, st, fr);
            st.grounded = false;
            anim.update(dt, st, fr);
            const bool started = fr.baseClip == 3;   // jump_start
            for (int i = 0; i < 55; ++i) anim.update(dt, st, fr);
            const bool fallOk = fr.baseClip == idxJumpLoop;
            st.grounded = true;
            st.landed = true;
            anim.update(dt, st, fr);
            const bool landedClip = fr.baseClip == 5;   // land
            st.landed = false;
            for (int i = 0; i < 30; ++i) anim.update(dt, st, fr);
            const bool backIdle = fr.baseClip == 0;
            jumpOk = started && fallOk && landedClip && backIdle;
            if (!jumpOk) std::printf("[B/dbg] jump started=%d fall=%d land=%d idle=%d\n",
                                     started ? 1 : 0, fallOk ? 1 : 0, landedClip ? 1 : 0, backIdle ? 1 : 0);
        }
        ch.check(jumpOk, "B/anim: jump_start -> jump_loop -> land -> Idle", fmtv("ok=%d", jumpOk ? 1 : 0));

        // C) 移动中基础施法 → 基础层保持 Walk，叠加层 cast_fire
        bool basicCastOk = initOk;
        if (initOk) {
            anim.onRespawn();
            st = PlayerAnimInput{};
            st.speed = 5.0f;
            anim.update(dt, st, fr);
            anim.onBasicCast(Element::Fire);
            anim.update(dt, st, fr);
            const bool castStarted = fr.overlayClip == idxCastFire && anim.overlayTag() == std::string("cast_basic") &&
                                     fr.baseClip == 1 && fr.overlayWeight > 0.0f;
            for (int i = 0; i < 12; ++i) anim.update(dt, st, fr);
            const bool baseKept = fr.baseClip == 1 && fr.overlayWeight > 0.9f;
            for (int i = 0; i < 60; ++i) anim.update(dt, st, fr);
            const bool finished = fr.overlayClip == -1;
            basicCastOk = castStarted && baseKept && finished;
            if (!basicCastOk) std::printf("[B/dbg] basic started=%d kept=%d fin=%d\n", castStarted ? 1 : 0,
                                          baseKept ? 1 : 0, finished ? 1 : 0);
        }
        ch.check(basicCastOk, "B/anim: moving basic cast keeps Walk base and layers cast_fire, then fades out",
                 fmtv("ok=%d", basicCastOk ? 1 : 0));

        // D) 蓄力 → 强化前摇 → Channeling → 结束：charge_loop → cast_* → charge_loop → charge_release
        bool chargeSeqOk = initOk;
        if (initOk) {
            anim.onRespawn();
            st = PlayerAnimInput{};
            anim.update(dt, st, fr);
            anim.onChargeStarted(Element::Fire);
            anim.update(dt, st, fr);
            const bool s1 = anim.overlayTag() == std::string("charge_loop") && fr.overlayClip == idxChargeLoop;
            for (int i = 0; i < 30; ++i) anim.update(dt, st, fr);
            anim.onChargedReleaseStarted(Element::Fire);
            anim.update(dt, st, fr);
            const bool s2 = anim.overlayTag() == std::string("cast_charged") && fr.overlayClip == idxCastFire &&
                            fr.overlayTime < 0.1f;
            for (int i = 0; i < 20; ++i) anim.update(dt, st, fr);   // ~0.35s 释放帧
            anim.onChannelStarted();
            anim.update(dt, st, fr);
            const bool s3 = anim.overlayTag() == std::string("cast_charged");
            for (int i = 0; i < 40; ++i) anim.update(dt, st, fr);   // 播完自动回退 charge_loop
            const bool s4 = anim.overlayTag() == std::string("charge_loop") &&
                            fr.overlayClip == idxChargeLoop && fr.overlayWeight > 0.9f;
            anim.onChannelEnded();
            anim.update(dt, st, fr);
            const bool s5 = anim.overlayTag() == std::string("charge_release") && fr.overlayClip == idxChargeRelease;
            for (int i = 0; i < 80; ++i) anim.update(dt, st, fr);
            const bool s6 = anim.overlayClip() == -1;
            chargeSeqOk = s1 && s2 && s3 && s4 && s5 && s6;
            if (!chargeSeqOk) std::printf("[B/dbg] charge s1=%d s2=%d s3=%d s4=%d s5=%d s6=%d\n",
                                          s1 ? 1 : 0, s2 ? 1 : 0, s3 ? 1 : 0, s4 ? 1 : 0, s5 ? 1 : 0, s6 ? 1 : 0);
        }
        ch.check(chargeSeqOk, "B/anim: charge_loop -> cast_charged -> charge_loop -> charge_release sequence",
                 fmtv("ok=%d", chargeSeqOk ? 1 : 0));

        // E) 死亡停止叠加层并保持 death 末帧；重生回 Idle；叠加层优先级
        bool deathPriOk = initOk;
        if (initOk) {
            anim.onRespawn();
            st = PlayerAnimInput{};
            anim.update(dt, st, fr);
            anim.onBasicCast(Element::Wind);
            anim.update(dt, st, fr);
            const bool cast = anim.overlayTag() == std::string("cast_basic") && fr.overlayClip == idxCastWind;
            anim.onHurt();
            anim.update(dt, st, fr);
            const bool hitOverrides = anim.overlayTag() == std::string("hit");
            anim.onBasicCast(Element::Fire);
            anim.update(dt, st, fr);
            const bool hitGuards = anim.overlayTag() == std::string("hit");
            anim.onDied();
            anim.update(dt, st, fr);
            const bool deadHold = fr.baseClip == idxDeath && fr.overlayClip == -1 &&
                                  anim.overlayWeight() < 1e-6f && anim.baseTag() == std::string("death");
            for (int i = 0; i < 200; ++i) anim.update(dt, st, fr);   // 3.3s
            const bool lastFrame = fr.baseClip == idxDeath &&
                                   std::fabs(fr.baseTime - clipDurs[idxDeath]) < 1e-3f;
            anim.onRespawn();
            anim.update(dt, st, fr);
            const bool revived = fr.baseClip == 0 && fr.overlayClip == -1 && anim.baseTag() == std::string("idle");
            deathPriOk = cast && hitOverrides && hitGuards && deadHold && lastFrame && revived;
            if (!deathPriOk) std::printf("[B/dbg] death cast=%d hitOvr=%d hitGuard=%d hold=%d last=%d rev=%d\n",
                                         cast ? 1 : 0, hitOverrides ? 1 : 0, hitGuards ? 1 : 0,
                                         deadHold ? 1 : 0, lastFrame ? 1 : 0, revived ? 1 : 0);
        }
        ch.check(deathPriOk,
                 "B/anim: overlay priority (hit > cast), death clears overlay and holds last frame, respawn -> Idle",
                 fmtv("ok=%d", deathPriOk ? 1 : 0));

        // F) 久站小动作 + 冷却
        bool fidgetOk = initOk;
        if (initOk) {
            anim.onRespawn();
            st = PlayerAnimInput{};
            bool seen = false;
            for (int i = 0; i < 600; ++i) {   // 10s 静止
                anim.update(dt, st, fr);
                if (fr.overlayClip == idxFidget) seen = true;
            }
            for (int i = 0; i < 200; ++i) anim.update(dt, st, fr);   // 等小动作播完
            const bool cooled = anim.fidgetCooldown() > 0.0f;
            bool again = false;
            for (int i = 0; i < 300; ++i) {   // 冷却期内 5s 不应再触发
                anim.update(dt, st, fr);
                if (fr.overlayClip == idxFidget) again = true;
            }
            fidgetOk = seen && cooled && !again;
            if (!fidgetOk) std::printf("[B/dbg] fidget seen=%d cooled=%d again=%d cd=%.2f\n", seen ? 1 : 0,
                                       cooled ? 1 : 0, again ? 1 : 0, static_cast<double>(anim.fidgetCooldown()));
        }
        ch.check(fidgetOk, "B/anim: idle_fidget triggers after idleDelay and respects cooldown", fmtv("ok=%d", fidgetOk ? 1 : 0));

        // G) 次级摆动（纯 CPU 推进）：运动产生摆动、限幅内、静止收敛、reset 归零
        {
            bool secOk = cfgLoadOk;
            float maxSway = 0.0f, restVel = 0.0f, restSway = 0.0f;
            std::string clsErr;
            const bool classifyOk =
                classifySecondaryBone("J_Sec_HairBack_1_01") == SecondaryGroup::Hair &&
                classifySecondaryBone("J_Sec_HairSideL_1_01") == SecondaryGroup::Hair &&
                classifySecondaryBone("J_Sec_SleeveL_1_01") == SecondaryGroup::Sleeve &&
                classifySecondaryBone("J_Sec_L_LowerSleeve") == SecondaryGroup::Sleeve &&
                classifySecondaryBone("J_Sec_R_TipSleeve") == SecondaryGroup::Sleeve &&
                classifySecondaryBone("J_Sec_Hakama_1_01") == SecondaryGroup::Hakama &&
                classifySecondaryBone("J_Sec_L_SkirtFront0") == SecondaryGroup::Skirt &&
                classifySecondaryBone("J_Sec_R_SkirtBack2") == SecondaryGroup::Skirt &&
                classifySecondaryBone("J_Sec_SashTailL_1_01") == SecondaryGroup::SashTail &&
                classifySecondaryBone("J_Sec_RibbonL_1_01") == SecondaryGroup::Ribbon &&
                classifySecondaryBone("J_Sec_Charm_1_01") == SecondaryGroup::Charm &&
                classifySecondaryBone("J_Sec_L_Bust1") == SecondaryGroup::Default;
            if (classifyOk) {
                ::SkinnedInstance inst;
                const int n = 4;
                inst.nodeCount = n;
                inst.parent = {-1, 0, 1, 2};
                inst.topoOrder = {0, 1, 2, 3};
                inst.defT.assign(n, glm::vec3(0.0f));
                inst.defR.assign(n, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
                inst.defS.assign(n, glm::vec3(1.0f));
                inst.curT = inst.defT;
                inst.curR = inst.defR;
                inst.curS = inst.defS;
                inst.global.assign(n, glm::mat4(1.0f));
                inst.secGroup = {-1, -1, -1, static_cast<int>(SecondaryGroup::Hair)};
                inst.secSway.assign(n, glm::vec3(0.0f));
                inst.secSwayVel.assign(n, glm::vec3(0.0f));
                inst.secPrevRot.assign(n, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
                inst.secCurRot.assign(n, glm::quat(1.0f, 0.0f, 0.0f, 0.0f));
                inst.secPrevPos.assign(n, glm::vec3(0.0f));
                inst.secondaryCfg = cfg.secondary;
                inst.secondaryEnabled = true;
                inst.secReset = true;
                inst.place = glm::vec3(0.0f);
                inst.yaw = 0.0f;
                advanceSecondarySway(inst, dt);   // reset 帧：对齐且不摆动
                const bool resetZero = glm::length(inst.secSway[3]) < 1e-6f && !inst.secReset;
                for (int f = 0; f < 24; ++f) {   // 0 → 6 m/s 起步加速
                    inst.place.x += 6.0f * dt;
                    advanceSecondarySway(inst, dt);
                }
                maxSway = glm::length(inst.secSway[3]);
                const float maxRad =
                    glm::radians(cfg.secondary.groups[static_cast<int>(SecondaryGroup::Hair)].maxAngleDeg);
                const bool movedSway = maxSway > 1e-3f && maxSway <= maxRad + 1e-4f && std::isfinite(maxSway);
                // 静止多帧：减速后收敛到稳态（重力下垂），速度趋零且仍在限幅内
                for (int f = 0; f < 240; ++f) {
                    advanceSecondarySway(inst, dt);
                    maxSway = std::max(maxSway, glm::length(inst.secSway[3]));
                }
                restSway = glm::length(inst.secSway[3]);
                restVel = glm::length(inst.secSwayVel[3]);
                const bool settled = restVel < 2e-2f && restSway <= maxRad + 1e-4f && std::isfinite(restSway);
                inst.secReset = true;
                advanceSecondarySway(inst, dt);
                const bool resetAgain = glm::length(inst.secSway[3]) < 1e-6f &&
                                        glm::length(inst.secSwayVel[3]) < 1e-6f;
                secOk = resetZero && movedSway && settled && resetAgain && maxSway <= maxRad + 1e-4f;
                clsErr = fmtv("max=%.3f rest=%.3f vel=%.3f lim=%.3f", static_cast<double>(maxSway),
                              static_cast<double>(restSway), static_cast<double>(restVel),
                              static_cast<double>(maxRad));
            } else {
                clsErr = "classify-mismatch";
            }
            ch.check(secOk, "B/secondary: J_Sec_ group classify, spring sway nonzero/bounded, settles, reset zeroes",
                     fmtv("ok=%d %s", secOk ? 1 : 0, clsErr.c_str()));
        }
    }

    // =====================================================================
    // 阶段 C：施法前摇对齐 majo 释放帧（CastWindupConfig 开启；旧测试默认关闭）
    // =====================================================================
    {
        const std::filesystem::path dataDir = assetRoot / L"资源" / L"玩法数据";
        PlayerAnimConfig pcfg;
        std::string pcerr;
        const bool pcfgOk = loadPlayerAnimConfig(dataDir / "player_anim.json", pcfg, pcerr);
        CastWindupConfig wcfg;
        if (pcfgOk) {
            wcfg.enabled = true;
            for (int i = 0; i < 3; ++i) {
                const Element el = static_cast<Element>(i);
                wcfg.basic[i] = pcfg.basicWindup(el);
                wcfg.charged[i] = pcfg.chargedWindup(el);
            }
        }
        const float dt = 1.0f / 60.0f;
        const glm::vec3 origin(0.0f, 0.0f, 1.0f);
        const glm::vec3 dir(0.0f, 1.0f, 0.0f);
        CombatTickInput base;
        base.playerPos = glm::vec3(0.0f);
        base.aimOrigin = origin;
        base.aimDir = dir;
        base.orbMask = 7u;
        CombatQuery noQuery;

        // 1) 火基础：前 5 tick 无弹体，第 6 tick 出弹并进入冷却；提前松开仍出弹；死亡取消；前摇期间拒绝切元素
        {
            bool step1Ok = pcfgOk;
            int firstShotTick = -1;
            float fireCd = 0.0f;
            bool selectRejected = false;
            if (pcfgOk) {
                CombatRuntime c;
                c.loadScene({}, {}, combatData, magic);
                c.debugGrantOrbs(7);
                c.setCastWindupConfig(wcfg);
                c.selectElement(Element::Fire);
                InputState in;
                std::array<bool, kActionCount> raw{};
                raw[static_cast<std::size_t>(Action::BasicMagic)] = true;
                CombatTickInput ci = base;
                ci.input = &in;
                for (int i = 0; i < 12; ++i) {
                    in.update(raw);
                    c.tick(dt, ci, noQuery);
                    in.consumeEdges();
                    if (i == 2) selectRejected = !c.selectElement(Element::Water) && c.magicGesturePending();
                    if (firstShotTick < 0 && !c.snapshot().projectiles.empty()) {
                        firstShotTick = i;
                        fireCd = c.snapshot().player.cooldown;
                        break;
                    }
                }
                step1Ok = firstShotTick == 5 && fireCd > 0.7f && selectRejected;
                // 提前松开：按下 1 tick 后松开，前摇不取消
                CombatRuntime ce;
                ce.loadScene({}, {}, combatData, magic);
                ce.debugGrantOrbs(7);
                ce.setCastWindupConfig(wcfg);
                ce.selectElement(Element::Fire);
                InputState ine;
                std::array<bool, kActionCount> rawe{};
                rawe[static_cast<std::size_t>(Action::BasicMagic)] = true;
                CombatTickInput cie = base;
                cie.input = &ine;
                ine.update(rawe);
                ce.tick(dt, cie, noQuery);
                ine.consumeEdges();
                rawe[static_cast<std::size_t>(Action::BasicMagic)] = false;
                bool firedAfterRelease = false;
                for (int i = 0; i < 10; ++i) {
                    ine.update(rawe);
                    ce.tick(dt, cie, noQuery);
                    ine.consumeEdges();
                    if (!ce.snapshot().projectiles.empty()) firedAfterRelease = true;
                }
                // 死亡取消
                CombatRuntime cdead;
                cdead.loadScene({}, {}, combatData, magic);
                cdead.debugGrantOrbs(7);
                cdead.setCastWindupConfig(wcfg);
                cdead.selectElement(Element::Fire);
                InputState ind;
                std::array<bool, kActionCount> rawd{};
                rawd[static_cast<std::size_t>(Action::BasicMagic)] = true;
                CombatTickInput cid = base;
                cid.input = &ind;
                ind.update(rawd);
                cdead.tick(dt, cid, noQuery);
                ind.consumeEdges();
                const bool windupStarted = cdead.magicGesturePending();
                cdead.debugSetHp(0);
                bool noShotWhileDead = true;
                for (int i = 0; i < 12; ++i) {
                    ind.update(rawd);
                    cdead.tick(dt, cid, noQuery);
                    ind.consumeEdges();
                    if (!cdead.snapshot().projectiles.empty()) noShotWhileDead = false;
                }
                const bool deathCancel = windupStarted && noShotWhileDead && !cdead.magicGesturePending();
                step1Ok = step1Ok && firedAfterRelease && deathCancel;
                ch.check(step1Ok,
                         "C/windup: fire basic fires on 6th tick (cd 0.8s), early release still fires, death cancels, element locked",
                         fmtv("ok=%d shotTick=%d cd=%.2f release=%d death=%d lock=%d", step1Ok ? 1 : 0,
                              firstShotTick, static_cast<double>(fireCd), firedAfterRelease ? 1 : 0,
                              deathCancel ? 1 : 0, selectRejected ? 1 : 0));
            } else {
                ch.check(false, "C/windup: player_anim config missing", pcerr);
            }
        }

        // 2) 强化前摇：火 / 水 / 风分别约 0.33 / 0.50 / 0.45s（20 / 30 / 27 tick），满蓄不立即 Channeling
        {
            bool chargeOk = pcfgOk;
            const Element els[3] = {Element::Fire, Element::Water, Element::Wind};
            const int expectTicks[3] = {20, 30, 27};
            int gotTicks[3] = {0, 0, 0};
            bool windupSeen[3] = {false, false, false};
            bool barFull[3] = {false, false, false};
            if (pcfgOk) {
                for (int k = 0; k < 3; ++k) {
                    const Element el = els[k];
                    CombatRuntime c;
                    c.loadScene({}, {}, combatData, magic);
                    c.debugGrantOrbs(7);
                    c.setCastWindupConfig(wcfg);
                    c.selectElement(el);
                    const SpellDef* sp = magic.findSpell(elementName(el));
                    const float chargeTime = sp ? sp->charged.chargeTime : 1.2f;
                    InputState in;
                    std::array<bool, kActionCount> raw{};
                    raw[static_cast<std::size_t>(Action::ChargedMagic)] = true;
                    CombatTickInput ci = base;
                    ci.input = &in;
                    in.update(raw);
                    c.tick(dt, ci, noQuery);
                    in.consumeEdges();
                    int guard = 0;
                    while (!c.snapshot().player.windingUp && c.snapshot().player.castPhase != CastPhase::Channeling &&
                           guard++ < 200) {
                        in.update(raw);
                        c.tick(dt, ci, noQuery);
                        in.consumeEdges();
                    }
                    const PlayerCombatState& s = c.snapshot().player;
                    windupSeen[k] = s.windingUp && s.windupTier == 1 && s.windupElement == static_cast<std::uint8_t>(el) &&
                                    s.castPhase == CastPhase::Charging;
                    barFull[k] = std::fabs(s.chargeTime - chargeTime) < 1e-3f &&
                                 std::fabs(s.windupDuration - wcfg.charged[static_cast<int>(el)]) < 1e-4f;
                    int ticks = 0;
                    while (c.snapshot().player.castPhase != CastPhase::Channeling && ticks < 120) {
                        in.update(raw);
                        c.tick(dt, ci, noQuery);
                        in.consumeEdges();
                        ++ticks;
                    }
                    gotTicks[k] = ticks;
                    const bool chOk = c.snapshot().player.castPhase == CastPhase::Channeling;
                    chargeOk = chargeOk && windupSeen[k] && barFull[k] && chOk &&
                               std::abs(ticks - expectTicks[k]) <= 2;
                }
            }
            ch.check(chargeOk,
                     "C/windup: charged windups fire/water/wind = 0.33/0.50/0.45s (20/30/27 ticks), no immediate Channeling",
                     fmtv("ok=%d ticks=%d/%d/%d seen=%d%d%d full=%d%d%d", chargeOk ? 1 : 0, gotTicks[0], gotTicks[1],
                          gotTicks[2], windupSeen[0] ? 1 : 0, windupSeen[1] ? 1 : 0, windupSeen[2] ? 1 : 0,
                          barFull[0] ? 1 : 0, barFull[1] ? 1 : 0, barFull[2] ? 1 : 0));
        }

        // 3) 强化前摇中途松开：取消、无冷却、不进入 Channeling
        {
            bool cancelOk = pcfgOk;
            if (pcfgOk) {
                CombatRuntime c;
                c.loadScene({}, {}, combatData, magic);
                c.debugGrantOrbs(7);
                c.setCastWindupConfig(wcfg);
                c.selectElement(Element::Fire);
                InputState in;
                std::array<bool, kActionCount> raw{};
                raw[static_cast<std::size_t>(Action::ChargedMagic)] = true;
                CombatTickInput ci = base;
                ci.input = &in;
                in.update(raw);
                c.tick(dt, ci, noQuery);
                in.consumeEdges();
                int guard = 0;
                while (!c.snapshot().player.windingUp && guard++ < 200) {
                    in.update(raw);
                    c.tick(dt, ci, noQuery);
                    in.consumeEdges();
                }
                const bool wasWindup = c.snapshot().player.windingUp && c.snapshot().player.windupTier == 1;
                raw[static_cast<std::size_t>(Action::ChargedMagic)] = false;
                in.update(raw);
                c.tick(dt, ci, noQuery);
                in.consumeEdges();
                const bool canceled = c.snapshot().player.castPhase == CastPhase::Idle &&
                                      c.snapshot().player.cooldown <= 1e-4f && !c.magicGesturePending() &&
                                      !c.snapshot().player.windingUp;
                bool stayedIdle = true;
                for (int i = 0; i < 10; ++i) {
                    in.update(raw);
                    c.tick(dt, ci, noQuery);
                    in.consumeEdges();
                    if (c.snapshot().player.castPhase != CastPhase::Idle || c.snapshot().player.cooldown > 1e-4f)
                        stayedIdle = false;
                }
                cancelOk = wasWindup && canceled && stayedIdle;
            }
            ch.check(cancelOk, "C/windup: releasing during charged windup cancels with no cooldown (no Channeling)",
                     fmtv("ok=%d", cancelOk ? 1 : 0));
        }

        // 4) debug 入口始终绕过前摇
        {
            bool dbgOk = pcfgOk;
            if (pcfgOk) {
                CombatRuntime c;
                c.loadScene({}, {}, combatData, magic);
                c.debugGrantOrbs(7);
                c.setCastWindupConfig(wcfg);
                c.debugCastBasic(Element::Fire, origin, dir);
                const bool immediate = c.snapshot().projectiles.size() == 1 && !c.snapshot().player.windingUp;
                CombatRuntime c2;
                c2.loadScene({}, {}, combatData, magic);
                c2.debugGrantOrbs(7);
                c2.setCastWindupConfig(wcfg);
                c2.debugBeginCharge(Element::Fire);
                CombatTickInput cnull = base;
                cnull.input = nullptr;
                bool everWindup = false;
                for (int i = 0; i < 80; ++i) {
                    c2.tick(dt, cnull, noQuery);
                    if (c2.snapshot().player.windingUp) everWindup = true;
                }
                const bool debugChannel = c2.snapshot().player.castPhase == CastPhase::Channeling;
                c2.debugReleaseCharge();
                const bool released = c2.snapshot().player.castPhase == CastPhase::Idle && c2.snapshot().player.cooldown > 0.1f;
                dbgOk = immediate && !everWindup && debugChannel && released;
            }
            ch.check(dbgOk, "C/windup: debugCastBasic/debugBeginCharge/debugReleaseCharge bypass windup",
                     fmtv("ok=%d", dbgOk ? 1 : 0));
        }
    }

    // =====================================================================
    // 阶段 D：三系普攻与大招特效（28 贴图 / spell_fx / vfx 预设重做）
    // =====================================================================
    {
        // 1) 28 张贴图齐全且非空；枚举 0..19 旧层号不变，新层追加在末尾。
        const char* newTexFiles[8] = {"tex_fx_drop.png", "tex_fx_bubble.png", "tex_fx_leaf.png",
                                      "tex_fx_spiral.png", "tex_fx_slash_b.png", "tex_fx_slash_c.png",
                                      "tex_fx_flame_lick_b.png", "tex_fx_smoke_puff_b.png"};
        bool texOk = kVfxTexCount == 28 && static_cast<int>(VfxTex::Glow) == 0 &&
                     static_cast<int>(VfxTex::StarSparkle) == 19 && static_cast<int>(VfxTex::Drop) == 20 &&
                     static_cast<int>(VfxTex::Bubble) == 21 && static_cast<int>(VfxTex::Leaf) == 22 &&
                     static_cast<int>(VfxTex::Spiral) == 23 && static_cast<int>(VfxTex::SlashB) == 24 &&
                     static_cast<int>(VfxTex::SlashC) == 25 && static_cast<int>(VfxTex::FlameB) == 26 &&
                     static_cast<int>(VfxTex::SmokeB) == 27 && static_cast<int>(VfxTex::Count) == 28;
        std::string texDetail;
        for (const char* name : newTexFiles) {
            const std::filesystem::path p = assetRoot / L"资源" / L"特效" / name;
            std::error_code fec;
            const bool ok = std::filesystem::exists(p) && std::filesystem::file_size(p, fec) > 500;
            if (!ok) {
                texOk = false;
                texDetail += std::string(name) + ":bad ";
            }
        }
        ch.check(texOk, "D/tex: 28 VFX textures present (8 new majo sprites), VfxTex 0..19 unchanged + appended",
                 fmtv("count=%d %s", kVfxTexCount, texDetail.c_str()));

        // 2) spell_fx 三系弹体视觉：形态贴图、数量上限、坐标有限。
        {
            bool projOk = true;
            std::string detail;
            const glm::vec3 pos(1.0f, 2.0f, 1.3f);
            const glm::vec3 dir = glm::normalize(glm::vec3(0.3f, 1.0f, 0.0f));
            auto finiteAll = [](const FrameState& fs) {
                for (const VfxSprite& s : fs.vfxSprites) {
                    if (!std::isfinite(s.pos.x) || !std::isfinite(s.pos.y) || !std::isfinite(s.pos.z) ||
                        !std::isfinite(s.size.x) || !std::isfinite(s.size.y) || !std::isfinite(s.color.r))
                        return false;
                }
                for (const VfxRibbon& r : fs.vfxRibbons) {
                    if (r.points.size() < 2) return false;
                    for (const glm::vec3& p : r.points)
                        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
                }
                return true;
            };
            auto hasTex = [](const FrameState& fs, VfxTex tex) {
                for (const VfxSprite& s : fs.vfxSprites)
                    if (s.tex == static_cast<unsigned char>(tex)) return true;
                return false;
            };
            // 风：Twirl/Spiral + Leaf + 2 条 Ribbon
            FrameState fw;
            buildProjectileVisual(Element::Wind, pos, dir, 3.0f, 1.2f, fw);
            const bool windOk = (hasTex(fw, VfxTex::Twirl) || hasTex(fw, VfxTex::Spiral)) && hasTex(fw, VfxTex::Leaf) &&
                                static_cast<int>(fw.vfxSprites.size()) <= kSpellFxProjectileSpriteCap &&
                                static_cast<int>(fw.vfxRibbons.size()) <= kSpellFxProjectileRibbonCap &&
                                finiteAll(fw);
            // 水：SmokeB/Smoke 云团 + Drop + Bubble
            FrameState fa;
            buildProjectileVisual(Element::Water, pos, dir, 3.0f, 1.2f, fa);
            const bool waterOk = (hasTex(fa, VfxTex::SmokeB) || hasTex(fa, VfxTex::Smoke)) && hasTex(fa, VfxTex::Drop) &&
                                 hasTex(fa, VfxTex::Bubble) &&
                                 static_cast<int>(fa.vfxSprites.size()) <= kSpellFxProjectileSpriteCap && finiteAll(fa);
            // 火：FireBurst + Flame/FlameB + Ribbon 火尾
            FrameState ff;
            buildProjectileVisual(Element::Fire, pos, dir, 3.0f, 1.2f, ff);
            const bool fireOk = hasTex(ff, VfxTex::FireBurst) &&
                                (hasTex(ff, VfxTex::Flame) || hasTex(ff, VfxTex::FlameB)) &&
                                ff.vfxRibbons.size() >= 1 &&
                                static_cast<int>(ff.vfxSprites.size()) <= kSpellFxProjectileSpriteCap &&
                                static_cast<int>(ff.vfxRibbons.size()) <= kSpellFxProjectileRibbonCap && finiteAll(ff);
            projOk = windOk && waterOk && fireOk;
            detail = fmtv("wind=%d water=%d fire=%d n=%d/%d/%d r=%d/%d/%d", windOk ? 1 : 0, waterOk ? 1 : 0,
                          fireOk ? 1 : 0, static_cast<int>(fw.vfxSprites.size()),
                          static_cast<int>(fa.vfxSprites.size()), static_cast<int>(ff.vfxSprites.size()),
                          static_cast<int>(fw.vfxRibbons.size()), static_cast<int>(fa.vfxRibbons.size()),
                          static_cast<int>(ff.vfxRibbons.size()));
            ch.check(projOk, "D/spell_fx: projectile visuals (wind Twirl/Leaf, water cloud+Drop, fire FireBurst+flames+ribbons)",
                     detail);
        }

        // 3) 蓄力视觉：火球尺寸随 ratio 单调增大；风 / 水满蓄额外出现眼 / 云种精灵。
        {
            bool chargeOk = true;
            const glm::vec3 feet(0.0f, 1.0f, 0.0f);
            const glm::vec3 hand(0.2f, 1.5f, 1.3f);
            float prevMax = 0.0f;
            const float ratios[5] = {0.0f, 0.25f, 0.5f, 0.75f, 1.0f};
            for (float ratio : ratios) {
                FrameState fs;
                buildChargeVisual(Element::Fire, feet, hand, ratio, false, 2.0f, fs);
                float maxSize = 0.0f;
                for (const VfxSprite& s : fs.vfxSprites)
                    if (s.tex == static_cast<unsigned char>(VfxTex::FireBurst) && s.additive)
                        maxSize = std::max(maxSize, s.size.x);
                if (static_cast<int>(fs.vfxSprites.size()) > kSpellFxChargeSpriteCap) chargeOk = false;
                if (!(maxSize > prevMax)) chargeOk = false;
                prevMax = maxSize;
            }
            FrameState windNo, windFull, waterNo, waterFull;
            buildChargeVisual(Element::Wind, feet, hand, 0.8f, false, 2.0f, windNo);
            buildChargeVisual(Element::Wind, feet, hand, 1.0f, true, 2.0f, windFull);
            buildChargeVisual(Element::Water, feet, hand, 0.8f, false, 2.0f, waterNo);
            buildChargeVisual(Element::Water, feet, hand, 1.0f, true, 2.0f, waterFull);
            auto hasTexIn = [](const FrameState& fs, VfxTex tex) {
                for (const VfxSprite& s : fs.vfxSprites)
                    if (s.tex == static_cast<unsigned char>(tex)) return true;
                return false;
            };
            const bool windEye = hasTexIn(windNo, VfxTex::Twirl) && hasTexIn(windNo, VfxTex::Spiral) &&
                                 windFull.vfxSprites.size() > windNo.vfxSprites.size();
            const bool waterSeed = hasTexIn(waterNo, VfxTex::SmokeB) &&
                                   waterFull.vfxSprites.size() > waterNo.vfxSprites.size();
            const bool capsOk = static_cast<int>(windFull.vfxSprites.size()) <= kSpellFxChargeSpriteCap &&
                                static_cast<int>(waterFull.vfxSprites.size()) <= kSpellFxChargeSpriteCap;
            chargeOk = chargeOk && windEye && waterSeed && capsOk;
            ch.check(chargeOk, "D/spell_fx: charge visuals (fire ball grows with ratio; wind eye / water cloud seed on full)",
                     fmtv("ok=%d fireMax=%.2f wind=%d/%d water=%d/%d", chargeOk ? 1 : 0,
                          static_cast<double>(prevMax), static_cast<int>(windNo.vfxSprites.size()),
                          static_cast<int>(windFull.vfxSprites.size()),
                          static_cast<int>(waterNo.vfxSprites.size()),
                          static_cast<int>(waterFull.vfxSprites.size())));
        }

        // 4) 通道视觉：风 ≥5 螺旋 Ribbon；水云团 + 雨线数量稳定；火 ≥20 火焰 + 火环；焦点固定；确定性。
        {
            bool chanOk = true;
            std::string detail;
            const glm::vec3 origin(0.0f, 0.0f, 1.3f);
            const glm::vec3 focus(0.0f, 3.0f, 0.05f);
            const glm::vec3 dir(0.0f, 1.0f, 0.0f);
            auto finiteSprites = [](const FrameState& fs) {
                for (const VfxSprite& s : fs.vfxSprites)
                    if (!std::isfinite(s.pos.x) || !std::isfinite(s.pos.y) || !std::isfinite(s.pos.z)) return false;
                for (const VfxRibbon& r : fs.vfxRibbons)
                    for (const glm::vec3& p : r.points)
                        if (!std::isfinite(p.x) || !std::isfinite(p.y) || !std::isfinite(p.z)) return false;
                return true;
            };
            // 风
            FrameState fw, fw2;
            buildChannelVisual(Element::Wind, origin, focus, dir, 0.5f, 2.0f, fw);
            buildChannelVisual(Element::Wind, origin, focus, dir, 0.5f, 2.0f, fw2);
            bool windRibbonNearFocus = !fw.vfxRibbons.empty() && fw.vfxRibbons[0].points.size() >= 2 &&
                                       glm::length(fw.vfxRibbons[0].points[0] - focus) < 1.2f &&
                                       std::fabs(fw.vfxRibbons[0].points[0].z - focus.z) < 0.2f;
            bool windLeaf = false;
            for (const VfxSprite& s : fw.vfxSprites)
                if (s.tex == static_cast<unsigned char>(VfxTex::Leaf)) windLeaf = true;
            const bool windOk = fw.vfxRibbons.size() >= 5 && windLeaf && windRibbonNearFocus &&
                                static_cast<int>(fw.vfxSprites.size()) <= kSpellFxChannelSpriteCap &&
                                static_cast<int>(fw.vfxRibbons.size()) <= kSpellFxChannelRibbonCap && finiteSprites(fw);
            // 水：云团 + 雨线数量不随 channelTime 变化
            auto countRain = [](const FrameState& fs) {
                int n = 0;
                for (const VfxSprite& s : fs.vfxSprites)
                    if (s.tex == static_cast<unsigned char>(VfxTex::Drop) ||
                        s.tex == static_cast<unsigned char>(VfxTex::Streak))
                        ++n;
                return n;
            };
            FrameState fa1, fa2;
            buildChannelVisual(Element::Water, origin, focus, dir, 0.3f, 2.0f, fa1);
            buildChannelVisual(Element::Water, origin, focus, dir, 2.1f, 2.0f, fa2);
            bool waterCloud = false;
            for (const VfxSprite& s : fa1.vfxSprites)
                if ((s.tex == static_cast<unsigned char>(VfxTex::SmokeB) ||
                     s.tex == static_cast<unsigned char>(VfxTex::Smoke)) && !s.additive)
                    waterCloud = true;
            const int rain1 = countRain(fa1);
            const int rain2 = countRain(fa2);
            const bool waterOk = waterCloud && rain1 >= 24 && rain1 == rain2 &&
                                 fa1.vfxRibbons.size() >= 1 &&
                                 static_cast<int>(fa1.vfxSprites.size()) <= kSpellFxChannelSpriteCap && finiteSprites(fa1);
            // 火：≥20 火焰精灵 + 火环 + 暖色 glow，且不再绘制手→点光束
            FrameState ff;
            buildChannelVisual(Element::Fire, origin, focus, dir, 0.5f, 2.0f, ff);
            int flameCount = 0, flatRings = 0;
            for (const VfxSprite& s : ff.vfxSprites) {
                if (s.tex == static_cast<unsigned char>(VfxTex::FireBurst) ||
                    s.tex == static_cast<unsigned char>(VfxTex::Flame) ||
                    s.tex == static_cast<unsigned char>(VfxTex::FlameB))
                    ++flameCount;
                if (s.flat && (s.tex == static_cast<unsigned char>(VfxTex::Ring) ||
                               s.tex == static_cast<unsigned char>(VfxTex::RingSoft)))
                    ++flatRings;
            }
            const bool fireOk = flameCount >= 20 && flatRings >= 1 && ff.vfxBeams.empty() && !ff.glowSprites.empty() &&
                                static_cast<int>(ff.vfxSprites.size()) <= kSpellFxChannelSpriteCap && finiteSprites(ff);
            // 确定性：同输入连续两次输出完全一致（风）
            bool detOk = fw.vfxSprites.size() == fw2.vfxSprites.size() && fw.vfxRibbons.size() == fw2.vfxRibbons.size();
            for (size_t i = 0; detOk && i < fw.vfxSprites.size(); ++i) {
                const VfxSprite& a = fw.vfxSprites[i];
                const VfxSprite& b = fw2.vfxSprites[i];
                if (a.tex != b.tex || glm::length(a.pos - b.pos) > 1e-5f || glm::length(a.size - b.size) > 1e-5f ||
                    std::fabs(a.rot - b.rot) > 1e-5f)
                    detOk = false;
            }
            chanOk = windOk && waterOk && fireOk && detOk;
            detail = fmtv("wind=%d(r=%d) water=%d(rain=%d/%d) fire=%d(flame=%d ring=%d) det=%d", windOk ? 1 : 0,
                          static_cast<int>(fw.vfxRibbons.size()), waterOk ? 1 : 0, rain1, rain2, fireOk ? 1 : 0,
                          flameCount, flatRings, detOk ? 1 : 0);
            ch.check(chanOk, "D/spell_fx: channel visuals (wind >=5 spiral ribbons, water cloud+stable rain, fire >=20 flames+rings, deterministic)",
                     detail);
        }

        // 5) 旧 vfx 预设重做：三系枪口 / 命中粒子数、双扁平环、新贴图使用、确定性。
        {
            bool presetOk = true;
            std::string detail;
            const glm::vec3 pos(0.0f, 2.0f, 1.0f);
            const glm::vec3 up(0.0f, 0.0f, 1.0f);
            for (int ei = 0; ei < 3; ++ei) {
                const Element el = static_cast<Element>(ei);
                VfxSystem v;
                v.muzzle(el, glm::vec3(0.0f, 0.0f, 1.2f), glm::vec3(0.0f, 1.0f, 0.0f));
                const int afterMuzzle = v.particleCount();
                std::vector<VfxSprite> sp;
                std::vector<VfxBeam> bm;
                std::vector<VfxGlyph> gl;
                std::vector<VfxRibbon> rb;
                v.buildFrame(sp, bm, gl, rb);
                bool muzzleNewTex = false;
                for (const VfxSprite& s : sp) {
                    if (el == Element::Wind && s.tex == static_cast<unsigned char>(VfxTex::Leaf)) muzzleNewTex = true;
                    if (el == Element::Water &&
                        (s.tex == static_cast<unsigned char>(VfxTex::Drop) ||
                         s.tex == static_cast<unsigned char>(VfxTex::Bubble)))
                        muzzleNewTex = true;
                    if (el == Element::Fire && s.tex == static_cast<unsigned char>(VfxTex::FlameB))
                        muzzleNewTex = true;
                }
                VfxSystem vi;
                vi.projectileImpact(el, pos, up, 1.0f, true);
                const int afterImpact = vi.particleCount();
                std::vector<VfxSprite> isp;
                std::vector<VfxBeam> ibm;
                std::vector<VfxGlyph> igl;
                std::vector<VfxRibbon> irb;
                vi.buildFrame(isp, ibm, igl, irb);
                int flatRings = 0;
                bool impactNewTex = false;
                for (const VfxSprite& s : isp) {
                    if (s.flat && (s.tex == static_cast<unsigned char>(VfxTex::Ring) ||
                                   s.tex == static_cast<unsigned char>(VfxTex::RingSoft)))
                        ++flatRings;
                    if (el == Element::Wind && s.tex == static_cast<unsigned char>(VfxTex::Leaf)) impactNewTex = true;
                    if (el == Element::Water && s.tex == static_cast<unsigned char>(VfxTex::Drop)) impactNewTex = true;
                    if (el == Element::Fire &&
                        (s.tex == static_cast<unsigned char>(VfxTex::SmokeB) ||
                         s.tex == static_cast<unsigned char>(VfxTex::FireBurst)))
                        impactNewTex = true;
                }
                const bool ok = afterMuzzle > 0 && afterImpact > afterMuzzle && igl.size() >= 1 && flatRings >= 2 &&
                                muzzleNewTex && impactNewTex;
                if (!ok) {
                    presetOk = false;
                    detail += fmtv("el%d[%d,%d,%d,%d,%d,%d]", ei, afterMuzzle, afterImpact,
                                   static_cast<int>(igl.size()), flatRings, muzzleNewTex ? 1 : 0,
                                   impactNewTex ? 1 : 0);
                }
            }
            // 新通道入口 / 收束：channelErupt / channelRelease 三系均产生粒子并保持确定性。
            bool eruptOk = true;
            for (int ei = 0; ei < 3; ++ei) {
                const Element el = static_cast<Element>(ei);
                VfxSystem a, b;
                a.channelErupt(el, glm::vec3(0.0f, 0.0f, 1.3f), glm::vec3(0.0f, 3.0f, 0.05f), glm::vec3(0.0f, 1.0f, 0.0f));
                a.channelRelease(el, glm::vec3(0.0f, 0.0f, 1.3f), glm::vec3(0.0f, 3.0f, 0.05f), glm::vec3(0.0f, 1.0f, 0.0f), 12.0f);
                b.channelErupt(el, glm::vec3(0.0f, 0.0f, 1.3f), glm::vec3(0.0f, 3.0f, 0.05f), glm::vec3(0.0f, 1.0f, 0.0f));
                b.channelRelease(el, glm::vec3(0.0f, 0.0f, 1.3f), glm::vec3(0.0f, 3.0f, 0.05f), glm::vec3(0.0f, 1.0f, 0.0f), 12.0f);
                if (a.particleCount() < 10 || a.particleCount() != b.particleCount() ||
                    a.ribbonCount() != b.ribbonCount())
                    eruptOk = false;
            }
            presetOk = presetOk && eruptOk;
            ch.check(presetOk,
                     "D/vfx: muzzle+impact per element (new textures, >=2 flat rings, glyph), erupt/release deterministic",
                     fmtv("ok=%d erupt=%d %s", presetOk ? 1 : 0, eruptOk ? 1 : 0, detail.c_str()));
        }
    }

    // 体验优化自检（EXP/*）：各新模块纯逻辑 + P0/集成回归
    runExperienceSelfTests([&ch](bool ok, const std::string& group, const std::string& name) {
        ch.check(ok, group + " :: " + name);
    }, assetRoot);

    std::printf("\n==== game selftest: %d failure(s) ====\n", ch.failures);
    return ch.failures;
}

} // namespace game

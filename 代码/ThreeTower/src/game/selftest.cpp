#include "game/selftest.h"

#include "game/player.h"
#include "game/terrain.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <glm/glm.hpp>
#include <string>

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

} // namespace

int runSelfTest(const std::filesystem::path& terrainMetaPath)
{
    Checker ch;
    const float kStep = 1.0f / 60.0f;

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
    ch.check(walked > 5.6f && walked < 6.4f, "player: walks ~6 m in 1 s at 6 m/s",
             fmt("moved %.2f m", static_cast<double>(walked)));
    ch.check(pc.state().grounded && walkGroundErr < 0.01f && afterWalk.y > startPos.y + 5.5f,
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

    std::printf("\n==== game selftest: %d failure(s) ====\n", ch.failures);
    return ch.failures;
}

} // namespace game

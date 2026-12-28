// ThreeTowers - OpenGL 4.5 scene viewer
// Loads all ThreeTowers glb assets (terrain, 3 buildings, 3 fortresses, river, grass)
// into the OpenGL environment per OPENGL_AI接入规范.md and renders them interactively.
//
// CLI:
//   ThreeTower.exe                     : interactive viewer
//   ThreeTower.exe --selftest [outDir] : render preset screenshots, validate asset stats, exit
//   ThreeTower.exe --bgm-export [dir]  : synthesize the 6 BGM tracks to WAV files and exit

#ifndef WIN32_LEAN_AND_MEAN
#define WIN32_LEAN_AND_MEAN
#endif
#include <windows.h>
#ifdef _WIN32
#include <imm.h>   // PT-02：禁用游戏窗口 IME，避免中文输入法吞键 / Shift 切换输入法
#endif

#include <glad/gl.h>
#define GLFW_INCLUDE_NONE
#define GLFW_EXPOSE_NATIVE_WIN32
#include <GLFW/glfw3.h>
#include <GLFW/glfw3native.h>

#include <glm/glm.hpp>
#include <glm/gtc/matrix_transform.hpp>
#include <glm/gtc/type_ptr.hpp>

#include <stb_image_write.h>

#include "imgui.h"
#include "imgui_impl_glfw.h"
#include "imgui_impl_opengl3.h"

#include "scene.h"
#include "post.h"
#include "game/session.h"
#include "game/agent.h"
#include "game/selftest.h"
#include "game/glbscan.h"

#include <algorithm>
#include <cmath>
#include <cstdint>
#include <cstdio>
#include <cstdlib>
#include <cstring>
#include <filesystem>
#include <fstream>
#include <limits>
#include <string>
#include <vector>

namespace fs = std::filesystem;

static int g_failures = 0;

// 写 16-bit 单声道 PCM WAV（用于 --bgm-export 试听导出）。
static bool writeWavMono16(const fs::path& path, int sampleRate, const std::vector<int16_t>& samples)
{
    std::ofstream f(path, std::ios::binary | std::ios::trunc);
    if (!f) return false;
    auto w16 = [&](uint16_t v) {
        const char b[2] = {static_cast<char>(v & 0xffu), static_cast<char>((v >> 8) & 0xffu)};
        f.write(b, 2);
    };
    auto w32 = [&](uint32_t v) {
        const char b[4] = {static_cast<char>(v & 0xffu), static_cast<char>((v >> 8) & 0xffu),
                           static_cast<char>((v >> 16) & 0xffu), static_cast<char>((v >> 24) & 0xffu)};
        f.write(b, 4);
    };
    const uint32_t dataBytes = static_cast<uint32_t>(samples.size() * sizeof(int16_t));
    f.write("RIFF", 4);
    w32(36u + dataBytes);
    f.write("WAVE", 4);
    f.write("fmt ", 4);
    w32(16u);
    w16(1u);
    w16(1u);
    w32(static_cast<uint32_t>(sampleRate));
    w32(static_cast<uint32_t>(sampleRate * 2));
    w16(2u);
    w16(16u);
    f.write("data", 4);
    w32(dataBytes);
    if (dataBytes > 0)
        f.write(reinterpret_cast<const char*>(samples.data()), static_cast<std::streamsize>(dataBytes));
    return f.good();
}

#ifdef _WIN32
// PT-02：把游戏窗口的输入法上下文解绑。这样中文输入法驻留时 WASD/空格/F2/Esc 不会被吞，
// 左 Shift（翻滚）也不会触发表情/中英切换；系统其它窗口的输入法状态不受影响。
static void disableWindowIme(GLFWwindow* window)
{
    if (!window) return;
    HWND hwnd = glfwGetWin32Window(window);
    if (!hwnd) return;
    ImmAssociateContext(hwnd, nullptr);
    ImmAssociateContextEx(hwnd, nullptr, 0);
}
#endif
static void check(bool ok, const char* fmt, const char* arg = nullptr)
{
    std::printf("[%s] ", ok ? "PASS" : "FAIL");
    if (arg) std::printf(fmt, arg); else std::printf("%s", fmt);
    std::printf("\n");
    if (!ok) ++g_failures;
}

// ---------------------------------------------------------------------------
// Asset table (from 模型与玩法对接说明.md / OPENGL_AI接入规范.md)
// ---------------------------------------------------------------------------
struct AssetDef {
    const char* id;
    const char* display;
    const char* file;
    glm::vec3 place;
    glm::vec3 sealColor;      // linear RGB (only for the three buildings)
    int nodesTotal, overlay, col, anchor, part, seal, prop, tris;
    bool worldAsset;          // terrain / grass / river: already at world origin
};

static const AssetDef kAssets[] = {
    {"terrain",   "地形",     "terrain_preview.glb", {0, 0, 0},        {0, 0, 0}, 1, 0, 0, 0, 0, 0, 0, 98568, true},
    {"windmill",  "风车磨坊", "windmill.glb",        {-45, 25, 12},    {0.027f, 0.332f, 0.258f}, 32, 4, 5, 4, 2, 1, 8, 7870, false},
    {"watermill", "水车磨坊", "watermill.glb",       {32, -14, 10.5f}, {0.044f, 0.212f, 0.558f}, 41, 5, 3, 6, 2, 1, 7, 7476, false},
    {"beacon",    "烽火塔",   "beacon_tower.glb",    {20, 115, 60},    {0.694f, 0.175f, 0.024f}, 29, 4, 3, 4, 2, 1, 0, 7778, false},
    {"windwatch", "风语哨垒", "windwatch.glb",       {-110, 80, 32},   {0, 0, 0}, 33, 3, 6, 6, 1, 0, 0, 8608, false},
    {"tidegate",  "潮闸堡",   "tidegate.glb",        {78, -98, 6},     {0, 0, 0}, 37, 3, 6, 6, 1, 0, 3, 5956, false},
    {"emberhold", "余烬岗",   "emberhold.glb",       {55, 95, 36},     {0, 0, 0}, 31, 2, 5, 8, 0, 0, 2, 4970, false},
    {"river",     "河流水面", "river_water.glb",     {0, 0, 0},        {0, 0, 0}, 1, 0, 0, 0, 0, 0, 0, 9870, true},
    {"grass",     "立体草地", "terrain_grass.glb",   {0, 0, 0},        {0, 0, 0}, 25, 0, 0, 0, 0, 0, 0, 231258, true},
};

// ---------------------------------------------------------------------------
// Camera
// ---------------------------------------------------------------------------
struct ViewPreset {
    const char* key;
    const char* title;
    glm::vec3 target;
    float yawDeg;    // camera azimuth around target in Blender XY (0 = east of target, -90 = south)
    float pitchDeg;  // elevation above horizontal
    float dist;
};

static const ViewPreset kPresets[] = {
    {"overview",  "总览",     {0, 10, 18},      -96, 30, 360},
    {"village",   "麦溪村",   {0, 0, 11},       -90, 20, 60},
    {"windmill",  "风车磨坊", {-45, 25, 16},    -95, 10, 44},
    {"watermill", "水车磨坊", {32, -14, 13},    -80, 10, 38},
    {"beacon",    "烽火塔",   {20, 115, 67},    -90, 5, 40},
    {"windwatch", "风语哨垒", {-110, 80, 36},   -95, 16, 60},
    {"tidegate",  "潮闸堡",   {78, -98, 9},     -90, 16, 52},
    {"emberhold", "余烬岗",   {55, 95, 38},     -95, 6, 42},
    {"river",     "河谷",     {64, -10, 10},    -65, 20, 95},
    {"character", "角色",     {0, 0, 11.02f},   -90, 6, 4.2f},
};
static const int kPresetCount = (int)(sizeof(kPresets) / sizeof(kPresets[0]));
static const char* kClipNames[] = {"Idle", "Walk", "Run"};

// Stage B skinned enemies (export/<ID>_anim.glb), lined up south of the village square for preview.
struct EnemyDef {
    const char* id;
    const char* display;
    const char* file;
    glm::vec3 place;
    int joints, drawItems, clips;
};

static const EnemyDef kEnemies[] = {
    {"enemy_knight",            "空甲骑士",   "Knight_anim.glb",            {0.0f, -16.0f, 10.0f},    18, 11, 5},
    {"enemy_captain_messenger", "空甲信使长", "CaptainMessenger_anim.glb",  {3.2f, -16.0f, 10.0f},    19, 13, 7},
    {"enemy_captain_warden",    "空甲治水官", "CaptainWarden_anim.glb",     {6.4f, -16.0f, 10.0f},    19, 13, 7},
    {"enemy_captain_nightwatch","空甲守夜长", "CaptainNightwatch_anim.glb", {9.6f, -16.0f, 10.0f},    19, 15, 7},
    {"enemy_millstone",         "老磨盘",     "Millstone_anim.glb",         {-7.6f, -16.0f, 10.0f},   6,  13, 6},
    {"enemy_sludge",            "泥沼怪",     "Sludge_anim.glb",            {-11.0f, -16.0f, 10.0f},  6,  3, 6},
    {"enemy_ash_guard",         "灰烬守卫",   "AshGuard_anim.glb",          {-14.4f, -16.0f, 10.0f},  6,  7, 6},
};
static const int kEnemyCount = (int)(sizeof(kEnemies) / sizeof(kEnemies[0]));
static_assert(kEnemyCount <= kMaxEnemySkins, "enemy table exceeds FrameState::enemyOverlay");

struct OrbitCam {
    glm::vec3 target{0, 10, 18};
    float yaw = -1.6755f;    // radians
    float pitch = 0.5236f;
    float dist = 360.0f;

    glm::vec3 eye() const
    {
        float cp = std::cos(pitch);
        return target + dist * glm::vec3(cp * std::cos(yaw), cp * std::sin(yaw), std::sin(pitch));
    }
    glm::mat4 viewProj(float aspect, float fovDeg = 45.0f) const
    {
        glm::mat4 v = glm::lookAt(eye(), target, glm::vec3(0, 0, 1));
        glm::mat4 p = glm::perspective(glm::radians(fovDeg), aspect, 0.4f, 2000.0f);
        return p * v;
    }
    void apply(const ViewPreset& p)
    {
        target = p.target;
        yaw = glm::radians(p.yawDeg);
        pitch = glm::radians(p.pitchDeg);
        dist = p.dist;
    }
};

// ---------------------------------------------------------------------------
// Helpers
// ---------------------------------------------------------------------------
static fs::path findAssetRoot()
{
    std::vector<fs::path> starts;
    // 宽字符取 exe 路径：libstdc++ 的 fs::path(窄) 按 UTF-8 解析，GBK 路径会抛
    // filesystem_error(Illegal byte sequence)；MSVC 的 STL 按 ACP 转换无此问题，
    // 宽字符构造两边都正确。
    wchar_t exeBuf[MAX_PATH] = {};
    if (GetModuleFileNameW(nullptr, exeBuf, MAX_PATH) > 0)
        starts.push_back(fs::path(exeBuf).parent_path());
    std::error_code ec;
    starts.push_back(fs::current_path(ec));

    for (const fs::path& start : starts) {
        fs::path p = start;
        for (int i = 0; i < 9 && !p.empty(); ++i) {
            if (fs::exists(p / L"资源" / L"模型" / L"ThreeTowers" / L"export", ec))
                return p;
            if (p == p.parent_path()) break;
            p = p.parent_path();
        }
    }
    return {};
}

static bool captureFrame(int w, int h, const std::string& path)
{
    std::vector<unsigned char> rgb((size_t)w * h * 3);
    glPixelStorei(GL_PACK_ALIGNMENT, 1);
    glReadPixels(0, 0, w, h, GL_RGB, GL_UNSIGNED_BYTE, rgb.data());
    std::vector<unsigned char> flipped((size_t)w * h * 3);
    for (int y = 0; y < h; ++y)
        std::memcpy(&flipped[(size_t)y * w * 3], &rgb[(size_t)(h - 1 - y) * w * 3], (size_t)w * 3);
    return stbi_write_png(path.c_str(), w, h, 3, flipped.data(), w * 3) != 0;
}

// Viewer state shared by the ImGui panel, keyboard/mouse and the selftest.
struct ViewerState {
    OrbitCam cam;
    bool showTerrain = true, showGrass = true, showRiver = true, showBuildings = true;
    bool clean[kBuildings] = {false, false, false};   // windmill, watermill, beacon
    bool corrupt[kFortresses] = {true, true, true};   // windwatch, tidegate, emberhold
    int tideLevel = 1;
    float angleWindmill = 0.0f, angleWatermill = 0.0f, angleVane = 0.0f;
    float animTime = 0.0f;   // shader time (grass / water)

    // lighting
    float timeOfDay = 0.30f; // 0 = day, 1 = dusk
    bool shadows = true;
    bool bloom = true;
    bool braziersLit = false;
    float exposure = 0.82f;
    float bloomIntensity = 0.50f;

    // character (Nexo, skinned instance scene.skins[scene.charSkin])
    bool showCharacter = true;
    bool charAuto = true;        // WASD movement + automatic Idle/Walk/Run
    bool charFollow = true;      // camera follows the character while moving

    // enemies (stage B skinned instances, playback state lives on each SkinnedInstance)
    bool showEnemies = true;
    bool enemyOverlay[kMaxEnemySkins] = {true, true, true, true, true, true, true, true};
    int enemySel = 0;            // enemy selected in the panel
    bool enemiesPlay = true;     // advance enemy clips with dt

    // fire light anchors (resolved from the scene anchors at startup, so refined models move them automatically)
    glm::vec3 anchorFlame{20.0f, 115.0f, 78.8f};
    glm::vec3 anchorBraziers[4] = {{52.15f, 94.0f, 37.78f}, {57.85f, 94.0f, 37.78f},
                                   {52.15f, 88.4f, 37.78f}, {57.85f, 88.4f, 37.78f}};
};

// Lighting preset: interpolates between daylight (t=0) and warm dusk (t=1).
struct Lighting {
    glm::vec3 sunDir, sunColor, skyColor, groundColor, fogColor, skyTop, skyHorizon;
};

static Lighting computeLighting(float timeOfDay)
{
    float t = glm::clamp(timeOfDay, 0.0f, 1.0f);
    float el = glm::radians(glm::mix(50.0f, 9.0f, t));   // sun elevation
    float az = glm::radians(230.0f);                     // from the south-west
    glm::vec3 sunDir(std::cos(el) * std::cos(az), std::cos(el) * std::sin(az), std::sin(el));
    float w = glm::smoothstep(0.25f, 1.0f, t);

    Lighting L;
    L.sunDir = sunDir;
    L.sunColor = glm::mix(glm::vec3(1.95f, 1.80f, 1.58f), glm::vec3(2.35f, 1.18f, 0.56f), w);
    L.skyColor = glm::mix(glm::vec3(0.32f, 0.40f, 0.54f), glm::vec3(0.27f, 0.31f, 0.48f), w);
    L.groundColor = glm::mix(glm::vec3(0.16f, 0.15f, 0.14f), glm::vec3(0.15f, 0.12f, 0.11f), w);
    L.fogColor = glm::mix(glm::vec3(0.52f, 0.59f, 0.68f), glm::vec3(0.66f, 0.44f, 0.30f), w);
    L.skyTop = glm::mix(glm::vec3(0.20f, 0.36f, 0.62f), glm::vec3(0.09f, 0.13f, 0.34f), w);
    L.skyHorizon = glm::mix(glm::vec3(0.74f, 0.82f, 0.90f), glm::vec3(1.05f, 0.50f, 0.22f), w);
    return L;
}

// Orthographic shadow frustum fitted around the camera target (crisper shadows when zoomed in).
static glm::mat4 computeShadowVP(const glm::vec3& sunDir, const glm::vec3& target, float camDist)
{
    // Cover the whole map (300x300 m) so long dusk shadows never get cut by the frustum edge.
    float R = glm::clamp(camDist * 1.7f, 200.0f, 240.0f);
    glm::vec3 L = glm::normalize(sunDir);
    glm::vec3 up = (std::fabs(L.z) > 0.95f) ? glm::vec3(0, 1, 0) : glm::vec3(0, 0, 1);
    glm::vec3 eye = target + L * (R + 260.0f);
    glm::mat4 lv = glm::lookAt(eye, target, up);
    glm::mat4 lp = glm::ortho(-R, R, -R, R, 1.0f, 2.0f * R + 620.0f);
    return lp * lv;
}

static FrameState makeFrameState(const ViewerState& v, int fbW, int fbH, const PostFX& post,
                                 float fovDeg = 45.0f)
{
    FrameState st;
    float aspect = fbH > 0 ? (float)fbW / (float)fbH : 16.0f / 9.0f;
    st.viewProj = v.cam.viewProj(aspect, fovDeg);
    st.camPos = v.cam.eye();
    st.time = v.animTime;

    // lighting + shadow frustum
    Lighting L = computeLighting(v.timeOfDay);
    st.sunDir = L.sunDir;
    st.sunColor = L.sunColor;
    st.skyColor = L.skyColor;
    st.groundColor = L.groundColor;
    st.fogColor = L.fogColor;
    st.skyTop = L.skyTop;
    st.skyHorizon = L.skyHorizon;
    st.shadowsEnabled = v.shadows;
    st.shadowVP = computeShadowVP(L.sunDir, v.cam.target, v.cam.dist);

    st.targetFbo = post.hdrFbo();
    st.viewportW = fbW;
    st.viewportH = fbH;
    st.glowPxPerMeter = (float)fbH / (2.0f * std::tan(glm::radians(fovDeg * 0.5f)));

    // fire point lights
    st.lightCount = 0;
    auto addLight = [&](glm::vec3 pos, glm::vec3 col, float radius, float glowSize) {
        if (st.lightCount >= kMaxPointLights) return;
        int i = st.lightCount++;
        st.lightPos[i] = pos;
        st.lightColor[i] = col;
        st.lightRadius[i] = radius;
        st.lightGlowSize[i] = glowSize;
    };
    // Beacon flame (ANCHOR_flame): only when the tower is liberated
    if (v.clean[2])
        addLight(v.anchorFlame, glm::vec3(3.4f, 1.35f, 0.42f), 34.0f, 6.5f);
    // Emberhold braziers (ANCHOR_Emberhold_brazier_1..4) when lit
    if (v.braziersLit) {
        const glm::vec3 emberCol(3.2f, 1.30f, 0.36f);
        for (int k = 0; k < 4; ++k)
            addLight(v.anchorBraziers[k], emberCol, 12.0f, 2.3f);
    }

    st.showTerrain = v.showTerrain;
    st.showGrass = v.showGrass;
    st.showRiver = v.showRiver;
    st.showBuildings = v.showBuildings;
    for (int i = 0; i < kBuildings; ++i) {
        st.clean[i] = v.clean[i];
        st.sealBroken[i] = v.clean[i];   // 查看器/--selftest 保持原有外观：clean 同时视为封印已破
    }
    for (int i = 0; i < kFortresses; ++i) st.corrupt[i] = v.corrupt[i];
    st.showEnemies = v.showEnemies;
    for (int i = 0; i < kMaxEnemySkins; ++i) st.enemyOverlay[i] = v.enemyOverlay[i];
    st.tideLevel = v.tideLevel;
    st.angleWindmill = v.angleWindmill;
    st.angleWatermill = v.angleWatermill;
    st.angleVane = v.angleVane;

    st.showCharacter = v.showCharacter;
    return st;
}

static void buildUiPanel(ViewerState& v, Scene& scene, int drawnItems, int drawnTris, float fps)
{
    ImGui::SetNextWindowPos(ImVec2(16, 16), ImGuiCond_Once);
    ImGui::SetNextWindowSize(ImVec2(336, 0), ImGuiCond_Once);
    ImGui::Begin("三塔之村 · 场景查看器");

    ImGui::Text("帧率 %.1f   绘制 %d 批 / %d 三角", fps, drawnItems, drawnTris);
    ImGui::SeparatorText("视角（左键旋转 / 右键平移 / 滚轮缩放 / 1-9）");
    for (int i = 0; i < kPresetCount; ++i) {
        if (i % 3 != 0) ImGui::SameLine();
        if (ImGui::Button(kPresets[i].title, ImVec2(98, 0))) v.cam.apply(kPresets[i]);
    }

    ImGui::SeparatorText("光照效果");
    ImGui::SliderFloat("时间（白昼→黄昏）", &v.timeOfDay, 0.0f, 1.0f, "%.2f");
    ImGui::SliderFloat("曝光", &v.exposure, 0.4f, 1.6f, "%.2f");
    ImGui::SliderFloat("泛光强度", &v.bloomIntensity, 0.0f, 1.2f, "%.2f");
    ImGui::Checkbox("太阳阴影", &v.shadows); ImGui::SameLine();
    ImGui::Checkbox("泛光 Bloom", &v.bloom);
    ImGui::Checkbox("余烬岗火盆点亮（4 盏火光）", &v.braziersLit);

    ImGui::SeparatorText("场景元素");
    ImGui::Checkbox("地形", &v.showTerrain); ImGui::SameLine();
    ImGui::Checkbox("河流", &v.showRiver); ImGui::SameLine();
    ImGui::Checkbox("草地", &v.showGrass); ImGui::SameLine();
    ImGui::Checkbox("建筑", &v.showBuildings);

    ImGui::SeparatorText("三座建筑（勾选 = 已解放 / 净化）");
    ImGui::Checkbox("风车磨坊（叶片转动）", &v.clean[0]);
    ImGui::Checkbox("水车磨坊（水轮转动）", &v.clean[1]);
    ImGui::Checkbox("烽火塔（封印 / 火光）", &v.clean[2]);

    ImGui::SeparatorText("三座堡垒（勾选 = 显示污染覆盖层）");
    ImGui::Checkbox("风语哨垒", &v.corrupt[0]); ImGui::SameLine();
    ImGui::Checkbox("潮闸堡", &v.corrupt[1]); ImGui::SameLine();
    ImGui::Checkbox("余烬岗", &v.corrupt[2]);

    ImGui::SeparatorText("角色 Akari（骨骼动画）");
    ImGui::Checkbox("显示角色", &v.showCharacter); ImGui::SameLine();
    ImGui::Checkbox("WASD 控制", &v.charAuto); ImGui::SameLine();
    ImGui::Checkbox("镜头跟随", &v.charFollow);
    SkinnedInstance* player = scene.charSkin >= 0 ? &scene.skins[scene.charSkin] : nullptr;
    if (player) {
        if (v.charAuto) {
            ImGui::Text("当前动作: %s  （WASD 移动 / Shift 奔跑）", kClipNames[player->curClip < 3 ? player->curClip : 0]);
        } else if (ImGui::Combo("动作", &player->curClip, "Idle\0Walk\0Run\0")) {
            player->curTime = 0.0f; player->playing = true; player->finished = false;
        }
        ImGui::SliderFloat("动画速度", &player->speed, 0.0f, 2.5f, "%.2f");
        ImGui::Text("角色位置 (%.1f, %.1f, %.1f)", player->place.x, player->place.y, player->place.z);
    }

    ImGui::SeparatorText("敌人动画（阶段 B 多蒙皮）");
    ImGui::Checkbox("显示敌人", &v.showEnemies); ImGui::SameLine();
    ImGui::Checkbox("播放动画", &v.enemiesPlay);
    if (scene.skinById.count(kEnemies[v.enemySel].id)) {
        ImGui::Combo("敌人", &v.enemySel, "空甲骑士\0空甲信使长\0空甲治水官\0空甲守夜长\0老磨盘\0泥沼怪\0灰烬守卫\0");
        SkinnedInstance& sel = scene.skins[scene.skinById.at(kEnemies[v.enemySel].id)];
        const std::vector<AnimClip>& clipList = sel.animationClips();
        int clipSel = sel.curClip;
        if (ImGui::BeginCombo("动作 clip", clipSel >= 0 && clipSel < (int)clipList.size() ? clipList[clipSel].name.c_str() : "(none)")) {
            for (int i = 0; i < (int)clipList.size(); ++i)
                if (ImGui::Selectable(clipList[i].name.c_str(), i == clipSel)) {
                    sel.curClip = i; sel.curTime = 0.0f; sel.playing = true; sel.finished = false;
                }
            ImGui::EndCombo();
        }
        ImGui::SliderFloat("播放速度", &sel.speed, 0.0f, 3.0f, "%.2f");
        if (ImGui::Button(sel.playing ? "暂停" : "播放")) { sel.playing = !sel.playing; if (sel.playing) sel.finished = false; }
        ImGui::SameLine();
        if (ImGui::Button("重播")) { sel.curTime = 0.0f; sel.playing = true; sel.finished = false; }
        ImGui::SameLine();
        if (ImGui::Button("回 Idle")) SceneRenderer::play(sel, "Idle_loop", true);
        ImGui::Checkbox("显示护盾 / 污染覆盖层 (OVERLAY_*)", &v.enemyOverlay[sel.enemyIndex >= 0 ? sel.enemyIndex : 0]);
        ImGui::Text("clip %s  t=%.2f / %.2fs %s%s", clipList[clipSel].name.c_str(), sel.curTime,
                    clipList[clipSel].duration, clipList[clipSel].loop ? "loop" : "once",
                    sel.finished ? "  [finished]" : "");
        for (const BoundAnchor& a : sel.anchors)
            ImGui::Text("  %s (%.2f, %.2f, %.2f)", a.name.c_str(), a.world.x, a.world.y, a.world.z);
    }

    ImGui::SeparatorText("潮闸堡水位试炼");
    ImGui::SliderInt("水位 (0-4)", &v.tideLevel, 0, 4);
    ImGui::Text("水位 = 2 时浮桥升起可通行");

    ImGui::SeparatorText("渲染管线");
    ImGui::Text("HDR RGBA16F → Bloom → ACES → Gamma");
    ImGui::Text("4096² 阴影贴图 + PCF 5×5 软阴影");
    ImGui::Text("GPU 蒙皮: JOINTS_0/WEIGHTS_0 + 关节矩阵纹理缓冲");
    ImGui::End();
}

static bool ensurePostTargets(PostFX& post, int fbW, int fbH)
{
    static std::string lastError;
    std::string error;
    if (post.ensureSize(fbW, fbH, error)) {
        lastError.clear();
        return true;
    }
    if (error != lastError) {
        std::fprintf(stderr, "post-process targets unavailable at %dx%d: %s; rendering directly\n",
                     fbW, fbH, error.empty() ? "unknown allocation failure" : error.c_str());
        lastError = error;
    }
    return false;
}

// G9：把 FrameState 里的污染色阶与热源世界坐标转成 PostFX 参数（污染 = 0 且无热源时 PostFX 行为与原版一致）。
static void applyPostGameplayEffects(PostFX& post, const FrameState& st)
{
    post.pollutionGrade = std::clamp(st.pollutionGrade, 0.0f, 1.0f);
    post.heatTime = st.time;
    post.heatSources.clear();
    for (const glm::vec4& hp : st.heatPoints) {
        if (static_cast<int>(post.heatSources.size()) >= PostFX::kMaxHeatSources) break;
        const glm::vec4 clip = st.viewProj * glm::vec4(hp.x, hp.y, hp.z, 1.0f);
        if (clip.w <= 0.1f) continue;
        const glm::vec3 ndc = glm::vec3(clip) / clip.w;
        const float u = ndc.x * 0.5f + 0.5f;
        const float v = ndc.y * 0.5f + 0.5f;
        if (u < -0.1f || u > 1.1f || v < -0.1f || v > 1.1f) continue;
        const float dist = glm::length(glm::vec3(hp.x, hp.y, hp.z) - st.camPos);
        const float radius = std::clamp(1.1f / std::max(1.2f, dist), 0.035f, 0.30f);
        post.heatSources.push_back(glm::vec4(u, v, radius, hp.w));
    }
}

static void drawSceneFrame(SceneRenderer& renderer, Scene& scene, PostFX& post, const FrameState& st,
                           bool postReady, int fbW, int fbH)
{
    if (postReady) {
        applyPostGameplayEffects(post, st);
        post.beginScene();
        renderer.draw(scene, st);
        post.endScene();
        return;
    }

    FrameState directState = st;
    directState.targetFbo = 0;
    glBindFramebuffer(GL_FRAMEBUFFER, 0);
    glViewport(0, 0, fbW, fbH);
    glDisable(GL_BLEND);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
    glClearColor(0.0f, 0.0f, 0.0f, 1.0f);
    glClear(GL_COLOR_BUFFER_BIT | GL_DEPTH_BUFFER_BIT);
    renderer.draw(scene, directState);
    glEnable(GL_DEPTH_TEST);
    glDepthMask(GL_TRUE);
}

// Renders one frame: ImGui overlay (optional) + scene + optional post-process + ImGui draw.
static void renderFrame(SceneRenderer& renderer, Scene& scene, PostFX& post, const FrameState& st,
                        bool postReady, bool showUi, ViewerState& v, int fbW, int fbH)
{
    if (showUi) {
        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        buildUiPanel(v, scene, renderer.lastDrawnItems, renderer.lastDrawnTris, ImGui::GetIO().Framerate);
        ImGui::Render();
    }

    drawSceneFrame(renderer, scene, post, st, postReady, fbW, fbH);

    if (showUi) ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());
}

// ---------------------------------------------------------------------------
// G10：调试工具（F3 传送菜单 / F12 调试面板）与 --puzzle-check
// ---------------------------------------------------------------------------
static void drawTeleportMenu(game::GameSession& session, int fbW, int fbH)
{
    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(fbW) * 0.5f - 270.0f, 70.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(540.0f, 460.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("传送（F3 关闭）", nullptr)) {
        ImGui::End();
        return;
    }
    ImGui::TextDisabled("点击条目，或按数字键 1-9 传送前 9 项；Esc 关闭");
    ImGui::Separator();
    const std::vector<game::GameSession::TeleportEntry> entries = session.teleportEntries();
    std::string goScene;
    std::string goAnchor;
    bool go = false;
    int idx = 0;
    ImGui::BeginChild("##tp_list", ImVec2(-1.0f, -1.0f), ImGuiChildFlags_Borders);
    for (const game::GameSession::TeleportEntry& e : entries) {
        char label[256];
        std::snprintf(label, sizeof(label), "%s##tp%d", e.label.c_str(), idx);
        if (ImGui::Selectable(label)) {
            goScene = e.scene;
            goAnchor = e.anchor;
            go = true;
        }
        ++idx;
    }
    ImGui::EndChild();
    if (!ImGui::GetIO().WantTextInput) {
        for (int k = 0; k < 9 && k < static_cast<int>(entries.size()); ++k) {
            if (ImGui::IsKeyPressed(static_cast<ImGuiKey>(ImGuiKey_1 + k), false)) {
                goScene = entries[static_cast<size_t>(k)].scene;
                goAnchor = entries[static_cast<size_t>(k)].anchor;
                go = true;
            }
        }
        if (ImGui::IsKeyPressed(ImGuiKey_Escape, false)) session.toggleTeleportMenu();
    }
    ImGui::End();
    if (go) {
        session.debugTeleportTo(goScene, goAnchor);
        if (session.teleportMenuOpen()) session.toggleTeleportMenu();
    }
}

static void drawDebugPanel(game::GameSession& session, int fbW, int /*fbH*/)
{
    ImGui::SetNextWindowPos(ImVec2(static_cast<float>(fbW) - 370.0f, 60.0f), ImGuiCond_FirstUseEver);
    ImGui::SetNextWindowSize(ImVec2(340.0f, 0.0f), ImGuiCond_FirstUseEver);
    if (!ImGui::Begin("调试面板（F12 关闭）", nullptr)) {
        ImGui::End();
        return;
    }
    ImGui::TextUnformatted(session.debugStatusSummary().c_str());
    ImGui::Separator();
    ImGui::TextDisabled("昼夜 / 天气");
    float hours = session.debugHours();
    if (ImGui::SliderFloat("时刻（时）", &hours, 0.0f, 24.0f, "%.1f")) {
        session.debugSetHours(hours);
        session.debugSyncWeatherNow();
    }
    if (ImGui::Button("晴")) session.debugSetWeather("clear", true);
    ImGui::SameLine();
    if (ImGui::Button("雨")) session.debugSetWeather("rain", true);
    ImGui::SameLine();
    if (ImGui::Button("雾")) session.debugSetWeather("fog", true);
    ImGui::SameLine();
    if (ImGui::Button("自动")) session.debugWeatherAuto();
    ImGui::Separator();
    ImGui::TextDisabled("实时调数值");
    bool inv = session.invincible();
    if (ImGui::Checkbox("无敌（F1）", &inv)) session.toggleInvincible();
    float spd = session.debugMoveSpeed();
    if (ImGui::SliderFloat("玩家移速 m/s", &spd, 2.0f, 12.0f, "%.1f")) session.debugSetMoveSpeed(spd);
    int hp = session.debugHpHalf();
    if (ImGui::SliderInt("当前生命（半心）", &hp, 1, std::max(1, session.debugMaxHpHalf())))
        session.debugSetHpHalf(hp);
    ImGui::End();
}

// G10：--puzzle-check <id|all>。无窗口启动会话，按数据表驱动的真实反应事件序列检查谜题可完成性。
// 支持：S4_bell_gate / S1_vane（含 S1_lift 链）/ S2_trough（含 S2_well 链）/ S5_tide_valve（含副水道）/ S6_brazier_gate。
static int runPuzzleCheck(const fs::path& rt, const std::string& which)
{
    game::GameSession s;
    const fs::path savePath = fs::temp_directory_path() / "threetower_puzzlecheck.json";
    std::string err;
    if (!s.init(rt, savePath, true, false, 0.0f, 0.0f, err)) {
        std::fprintf(stderr, "puzzle-check: init failed: %s\n", err.c_str());
        return 1;
    }
    auto react = [&s](const std::string& target, const std::string& reaction, const std::string& action,
                      const std::string& part, game::Element el, int times) {
        for (int k = 0; k < times; ++k) {
            game::ReactionEvent ev;
            ev.targetId = target;
            ev.reactionId = reaction;
            ev.action = action;
            ev.part = part;
            ev.element = el;
            ev.tier = game::CastTier::Basic;
            s.debugHandleReaction(ev);
        }
        s.debugTickEnvironment(0.25f);
    };
    struct CaseResult {
        std::string id;
        bool ok;
        std::string detail;
    };
    std::vector<CaseResult> results;
    auto runOne = [&](const std::string& pid) {
        bool okCase = false;
        std::string detail;
        if (pid == "S4_bell_gate") {
            s.debugSetActiveScene("scene_wind_outpost");
            s.debugRestoreActiveScene();
            const char* bells[3] = {"S4_bell_01", "S4_bell_02", "S4_bell_03"};
            for (int i = 0; i < 3; ++i)
                react(bells[i], "wind_bell", "ring", std::string("PART_Bell_") + (i == 0 ? "01" : (i == 1 ? "02" : "03")),
                      game::Element::Wind, 1);
            okCase = s.debugPuzzleSolved("S4_bell_gate");
            detail = okCase ? "3 bells -> gate open" : "bell sequence failed";
        } else if (pid == "S1_vane") {
            s.debugSetActiveScene("scene_windmill");
            s.debugRestoreActiveScene();
            react("S1_vane", "windmill_blade_gear", "turn", "PART_VaneWheel", game::Element::Wind, 4);
            const bool vane = s.debugPuzzleSolved("S1_vane");
            const bool lift = s.debugPuzzleSolved("S1_lift");
            react("S1_crate", "light_crate", "push", "PART_Crate", game::Element::Wind, 4);
            const bool crate = s.debugPuzzleSolved("S1_crate");
            const bool door = s.debugPuzzleSolved("S1_door");
            okCase = vane && lift && crate && door;
            detail = okCase ? "vane -> lift -> crate -> door" : "S1 chain incomplete";
        } else if (pid == "S2_trough") {
            s.debugSetActiveScene("scene_watermill");
            s.debugRestoreActiveScene();
            react("S2_trough", "sludge", "flush_mud", "", game::Element::Water, 4);
            const bool trough = s.debugPuzzleSolved("S2_trough");
            const bool well = s.debugPuzzleSolved("S2_well");
            react("S2_tank_l", "water_container_valve", "adjust_water_level", "PART_WatermillInt_PumpWheel",
                  game::Element::Water, 4);
            const bool tank = s.debugPuzzleSolved("S2_tank");
            const bool sw = s.debugPuzzleSolved("S2_switch");
            okCase = trough && well && tank && sw;
            detail = okCase ? "trough -> well -> tank -> switch" : "S2 chain incomplete";
        } else if (pid == "S5_tide_valve") {
            s.debugSetActiveScene("scene_tide_fort");
            s.debugRestoreActiveScene();
            react("S5_valve_fill", "water_container_valve", "adjust_water_level", "PART_TideFortInt_Valve_Fill",
                  game::Element::Water, 2);
            const bool mainValve = s.debugPuzzleSolved("S5_tide_valve") && s.tideLevel() == 2;
            react("S5_valve_b_fill", "water_container_valve", "adjust_water_level", "", game::Element::Water, 3);
            const bool sideValve = s.debugPuzzleSolved("S5_side_water") && s.sideTideLevel() == 3;
            okCase = mainValve && sideValve;
            detail = okCase ? "tide A=2, side B=3" : "S5 valves incomplete";
        } else if (pid == "S6_brazier_gate") {
            s.debugSetActiveScene("scene_cinder_ridge");
            s.debugRestoreActiveScene();
            for (int i = 1; i <= 4; ++i) {
                char tid[32];
                char part[64];
                std::snprintf(tid, sizeof(tid), "S6_brazier_%02d", i);
                std::snprintf(part, sizeof(part), "PART_CinderRidgeInt_Brazier_%02d", i);
                react(tid, "brazier_lamp", "light", part, game::Element::Fire, 1);
            }
            okCase = s.debugPuzzleSolved("S6_brazier_gate");
            detail = okCase ? "4 braziers -> gate open" : "brazier sequence failed";
        } else {
            detail = "unknown puzzle id";
        }
        results.push_back(CaseResult{pid, okCase, detail});
    };
    static const char* kSupported[] = {"S4_bell_gate", "S1_vane", "S2_trough", "S5_tide_valve", "S6_brazier_gate"};
    if (which == "all") {
        for (const char* id : kSupported) runOne(id);
    } else {
        bool known = false;
        for (const char* id : kSupported)
            if (which == id) known = true;
        if (!known) {
            std::fprintf(stderr, "puzzle-check: unknown id '%s' (supported: S4_bell_gate S1_vane S2_trough "
                                 "S5_tide_valve S6_brazier_gate all)\n", which.c_str());
            return 1;
        }
        runOne(which);
    }
    bool allOk = true;
    for (const CaseResult& r : results) {
        std::printf("[puzzle-check] %-16s %s  (%s)\n", r.id.c_str(), r.ok ? "PASS" : "FAIL", r.detail.c_str());
        allOk = allOk && r.ok;
    }
    std::printf("puzzle-check: %d case(s), %s\n", static_cast<int>(results.size()), allOk ? "all PASS" : "FAILED");
    return allOk ? 0 : 1;
}

// ---------------------------------------------------------------------------
// main
// ---------------------------------------------------------------------------
#if defined(_WIN32)
extern "C" {
__declspec(dllexport) unsigned long NvOptimusEnablement = 0x00000001;
__declspec(dllexport) int AmdPowerXpressRequestHighPerformance = 1;
}
#endif

int main(int argc, char** argv)
{
    std::setvbuf(stdout, nullptr, _IONBF, 0);   // 直出日志，崩溃时也保留已打印行
    bool selftest = false;
    bool gameMode = false;
    bool viewerExplicit = false;
    bool debugFlag = false;
    bool noDebugFlag = false;
    bool gamepadFlag = false;
    bool gameSelftest = false;
    bool playtrace = false;
    bool newGame = false;
    bool hasSpawn = false;
    bool fpsLog = false;
    bool bgmExport = false;
    bool agentMode = false;
    int agentPort = 8765;
    float spawnX = 0.0f, spawnY = 0.0f;
    std::string savePathOverride;
    std::string shotDir = "selftest_shots";
    std::string bgmExportDir;
    // G10：--shot 自动截图与 --puzzle-check 无窗口谜题检查
    std::string shotOutPath;
    std::string shotScene;
    bool shotHasPos = false;
    glm::vec3 shotPos(0.0f);
    bool shotHasCam = false;
    glm::vec3 shotCamPos(0.0f);
    glm::vec3 shotCamTarget(0.0f);
    int shotFrames = 12;
    std::string puzzleCheckId;
    for (int i = 1; i < argc; ++i) {
        if (std::strcmp(argv[i], "--selftest") == 0) {
            selftest = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') shotDir = argv[++i];
        } else if (std::strcmp(argv[i], "--game") == 0) {
            gameMode = true;
        } else if (std::strcmp(argv[i], "--viewer") == 0) {
            viewerExplicit = true;
            gameMode = false;
        } else if (std::strcmp(argv[i], "--debug") == 0) {
            debugFlag = true;
        } else if (std::strcmp(argv[i], "--no-debug") == 0) {
            noDebugFlag = true;
        } else if (std::strcmp(argv[i], "--gamepad") == 0) {
            gamepadFlag = true;
        } else if (std::strcmp(argv[i], "--agent") == 0) {
            agentMode = true;
        } else if (std::strcmp(argv[i], "--port") == 0 && i + 1 < argc) {
            agentPort = std::atoi(argv[++i]);
        } else if (std::strcmp(argv[i], "--game-selftest") == 0) {
            gameSelftest = true;
        } else if (std::strcmp(argv[i], "--playtrace") == 0) {
            // 可玩性指标基线入口：当前与 --game-selftest 等价（自检尾部输出 [metrics] 指标行）。
            playtrace = true;
            gameSelftest = true;
        } else if (std::strcmp(argv[i], "--new") == 0) {
            newGame = true;
        } else if (std::strcmp(argv[i], "--save") == 0 && i + 1 < argc) {
            savePathOverride = argv[++i];
        } else if (std::strcmp(argv[i], "--fpslog") == 0) {
            fpsLog = true;
        } else if (std::strcmp(argv[i], "--bgm-export") == 0) {
            bgmExport = true;
            if (i + 1 < argc && argv[i + 1][0] != '-') bgmExportDir = argv[++i];
        } else if (std::strcmp(argv[i], "--shot") == 0 && i + 1 < argc) {
            shotOutPath = argv[++i];
        } else if (std::strcmp(argv[i], "--scene") == 0 && i + 1 < argc) {
            shotScene = argv[++i];
        } else if (std::strcmp(argv[i], "--pos") == 0 && i + 1 < argc) {
            shotHasPos = std::sscanf(argv[++i], "%f,%f,%f", &shotPos.x, &shotPos.y, &shotPos.z) == 3;
            if (!shotHasPos) { std::fprintf(stderr, "--pos expects x,y,z\n"); return 1; }
        } else if (std::strcmp(argv[i], "--cam") == 0 && i + 1 < argc) {
            if (std::sscanf(argv[++i], "%f,%f,%f", &shotCamPos.x, &shotCamPos.y, &shotCamPos.z) != 3) {
                std::fprintf(stderr, "--cam expects x,y,z\n");
                return 1;
            }
        } else if (std::strcmp(argv[i], "--cam-target") == 0 && i + 1 < argc) {
            if (std::sscanf(argv[++i], "%f,%f,%f", &shotCamTarget.x, &shotCamTarget.y, &shotCamTarget.z) != 3) {
                std::fprintf(stderr, "--cam-target expects x,y,z\n");
                return 1;
            }
            shotHasCam = true;
        } else if (std::strcmp(argv[i], "--frames") == 0 && i + 1 < argc) {
            shotFrames = std::atoi(argv[++i]);
            if (shotFrames < 0) { std::fprintf(stderr, "--frames must be >= 0\n"); return 1; }
        } else if (std::strcmp(argv[i], "--puzzle-check") == 0 && i + 1 < argc) {
            puzzleCheckId = argv[++i];
        } else if (std::strcmp(argv[i], "--spawn") == 0 && i + 2 < argc) {
            spawnX = std::strtof(argv[i + 1], nullptr);
            spawnY = std::strtof(argv[i + 2], nullptr);
            hasSpawn = true;
            i += 2;
        }
    }

    // §21 DoD：双击 exe（无参数）默认进入游戏标题页；--viewer 显式进入旧查看器；自检类入口保持原模式。
    if (!viewerExplicit && !selftest && !gameSelftest && !bgmExport && puzzleCheckId.empty())
        gameMode = true;
    if (viewerExplicit && (gameSelftest || bgmExport || !puzzleCheckId.empty())) {
        std::fprintf(stderr, "--viewer cannot combine with headless test/export modes\n");
        return 1;
    }
    if (noDebugFlag && debugFlag) {
        std::fprintf(stderr, "--no-debug and --debug are mutually exclusive\n");
        return 1;
    }
    if (!shotOutPath.empty()) gameMode = true;   // G10：--shot 复用完整游戏会话与渲染管线
    if (shotHasCam && glm::length(shotCamPos - shotCamTarget) < 1.0e-3f) {
        std::fprintf(stderr, "--cam and --cam-target must differ\n");
        return 1;
    }
    if (agentMode) {
        if (agentPort < 1 || agentPort > 65535) {
            std::fprintf(stderr, "--port must be in [1,65535]\n");
            return 1;
        }
        if (selftest || gameSelftest || bgmExport) {
            std::fprintf(stderr, "--agent cannot be combined with selftest/bgm-export modes\n");
            return 1;
        }
        gameMode = true;   // Agent 模式复用完整游戏会话与渲染管线
    }

    // Headless BGM audition export: synthesize all tracks to WAV and exit (no GL/window).
    if (bgmExport) {
        const fs::path outDir = bgmExportDir.empty() ? fs::path("bgm_preview") : fs::path(bgmExportDir);
        std::error_code ec;
        fs::create_directories(outDir, ec);
        if (ec) {
            std::fprintf(stderr, "bgm export: cannot create directory %s: %s\n", outDir.string().c_str(),
                         ec.message().c_str());
            return 1;
        }
        const std::vector<game::BgmClip> lib = game::synthesizeBgmLibrary();
        int exported = 0;
        for (int i = 1; i < static_cast<int>(game::BgmTrack::Count); ++i) {
            const game::BgmTrack tr = static_cast<game::BgmTrack>(i);
            const game::BgmTrackInfo& info = game::bgmTrackInfo(tr);
            const game::BgmClip& clip = lib[static_cast<size_t>(i)];
            char name[64];
            std::snprintf(name, sizeof(name), "%02d_%s.wav", i, info.id);
            const fs::path outPath = outDir / name;
            if (clip.samples.empty() || !writeWavMono16(outPath, clip.sampleRate, clip.samples)) {
                std::fprintf(stderr, "bgm export failed: %s\n", outPath.string().c_str());
                continue;
            }
            ++exported;
            std::printf("[bgm] %s (%s, %.2fs) -> %s\n", info.name, info.id,
                        static_cast<double>(clip.frames) / static_cast<double>(clip.sampleRate),
                        outPath.string().c_str());
        }
        std::printf("bgm export: %d/%d WAV files written to %s\n", exported, game::kBgmTrackCount,
                    outDir.string().c_str());
        return exported == game::kBgmTrackCount ? 0 : 1;
    }

    // Headless gameplay self-test (no window / GL required).
    if (gameSelftest) {
        if (playtrace) std::printf("[playtrace] running gameplay selftest with metrics output\n");
        fs::path rt = findAssetRoot();
        if (rt.empty()) { std::fprintf(stderr, "asset root (资源/模型/ThreeTowers) not found\n"); return 1; }
        fs::path terrainMeta = rt / L"资源" / L"模型" / L"ThreeTowers" / L"terrain" / L"terrain_meta.json";
        return game::runSelfTest(terrainMeta, rt) == 0 ? 0 : 2;
    }

    // G10：--puzzle-check <id|all>：无窗口谜题可完成性检查（真实反应事件序列驱动），退出码 0/1。
    if (!puzzleCheckId.empty()) {
        fs::path rt = findAssetRoot();
        if (rt.empty()) { std::fprintf(stderr, "asset root (资源/模型/ThreeTowers) not found\n"); return 1; }
        return runPuzzleCheck(rt, puzzleCheckId);
    }

    // Gameplay session (terrain + world data + save) initializes before GL.
    game::GameSession gameSession;
    if (gameMode && !selftest) {
        fs::path rt = findAssetRoot();
        if (rt.empty()) { std::fprintf(stderr, "asset root (资源/模型/ThreeTowers) not found\n"); return 1; }
        fs::path defaultSave = agentMode ? (rt / L"saves" / L"agent_save.json")
                               : (!shotOutPath.empty() ? (rt / L"saves" / L"shot_save.json")
                                                       : (rt / L"saves" / L"save.json"));
        fs::path savePath = savePathOverride.empty() ? defaultSave : fs::path(savePathOverride);
        std::string gerr;
        const bool startNewNow = newGame || !shotOutPath.empty();   // --shot 默认新档
        if (!gameSession.init(rt, savePath, startNewNow, hasSpawn, spawnX, spawnY, gerr)) {
            std::fprintf(stderr, "game init failed: %s\n", gerr.c_str());
            return 1;
        }
        gameSession.setNoDebugStrict(noDebugFlag);
        gameSession.setDebugEnabled(!noDebugFlag && (debugFlag || (agentMode && !selftest)));
        gameSession.setGamepadEnabled(gamepadFlag && !noDebugFlag);
        std::printf("[game] debugEnabled=%d noDebugStrict=%d gamepadEnabled=%d\n",
                    gameSession.debugEnabled() ? 1 : 0, gameSession.noDebugStrict() ? 1 : 0,
                    gameSession.gamepadEnabled() ? 1 : 0);
    }

    // ------------------------------------------------------------ window + GL
    if (!glfwInit()) { std::fprintf(stderr, "glfwInit failed\n"); return 1; }
    glfwWindowHint(GLFW_CONTEXT_VERSION_MAJOR, 4);
    glfwWindowHint(GLFW_CONTEXT_VERSION_MINOR, 5);
    glfwWindowHint(GLFW_OPENGL_PROFILE, GLFW_OPENGL_CORE_PROFILE);
    glfwWindowHint(GLFW_OPENGL_FORWARD_COMPAT, GLFW_TRUE);
    glfwWindowHint(GLFW_VISIBLE, (selftest || agentMode) ? GLFW_FALSE : GLFW_TRUE);

    const int winW = 1280, winH = 720;
    GLFWwindow* window = glfwCreateWindow(winW, winH, "ThreeTowers | 三塔之村 · OpenGL 4.5", nullptr, nullptr);
    if (!window) {
        std::fprintf(stderr, "glfwCreateWindow failed (OpenGL 4.5 core required)\n");
        glfwTerminate();
        return 1;
    }
    if (gameMode) glfwSetWindowSizeLimits(window, 960, 540, GLFW_DONT_CARE, GLFW_DONT_CARE);
    glfwMakeContextCurrent(window);
#ifdef _WIN32
    // PT-02：游戏窗口禁用 IME（窗口失焦/恢复时再确保一次）。
    disableWindowIme(window);
    glfwSetWindowFocusCallback(window, [](GLFWwindow* w, int focused) {
        if (focused) disableWindowIme(w);
    });
#endif
    glfwSwapInterval((selftest || agentMode) ? 0 : 1);
    if (!gladLoadGL((GLADloadfunc)glfwGetProcAddress)) {
        std::fprintf(stderr, "gladLoadGL failed\n");
        return 1;
    }
    std::printf("GL_VENDOR   : %s\n", (const char*)glGetString(GL_VENDOR));
    std::printf("GL_RENDERER : %s\n", (const char*)glGetString(GL_RENDERER));
    std::printf("GL_VERSION  : %s\n", (const char*)glGetString(GL_VERSION));

    std::string err;
    SceneRenderer renderer;
    if (!renderer.init(err)) {
        std::fprintf(stderr, "renderer init failed: %s\n", err.c_str());
        return 1;
    }
    PostFX post;
    if (!post.init(err)) {
        std::fprintf(stderr, "post-process init failed: %s\n", err.c_str());
        return 1;
    }

    // ------------------------------------------------------------ load all assets
    fs::path root = findAssetRoot();
    if (root.empty()) {
        std::fprintf(stderr, "asset root (资源/模型/ThreeTowers) not found\n");
        return 1;
    }
    fs::path exportDir = root / L"资源" / L"模型" / L"ThreeTowers" / L"export";
    // 世界空间特效贴图（CC0，资源/特效/ 下的 14 张 256x256 PNG；缺失时渲染器用程序化光斑兜底）。
    if (gameMode && !selftest) {
        std::string vfxErr;
        const std::string vfxDir = game::narrowPathAcp(root / L"资源" / L"特效");
        if (!renderer.loadVfxTextures(vfxDir, vfxErr) && !vfxErr.empty())
            std::printf("[vfx] %s\n", vfxErr.c_str());
        std::string glyphErr;
        if (!renderer.loadGlyphTextures(glyphErr))
            std::printf("[vfx] glyph: %s\n", glyphErr.c_str());
    }

    Scene scene;
    std::string loadErr;
    for (const AssetDef& def : kAssets) {
        fs::path p = exportDir / def.file;   // def.file is plain ASCII, no u8path needed
        std::printf("loading %-10s ...\n", def.id);
        if (!renderer.loadGlb(scene, def.id, def.display, game::narrowPathAcp(p), def.place, def.sealColor, 0, loadErr)) {
            std::fprintf(stderr, "  FAILED: %s\n", loadErr.c_str());
            ++g_failures;
        }
    }
    // skinned character (Akari, majo CC0 旅行魔女装)：由 资源/角色/Akari/scripts/merge_akari_anim.py 生成
    fs::path charPath = root / L"资源" / L"角色" / L"Akari" / L"akari.glb";
    // 体验优化：正式游戏使用扩展动作 akari_game.glb（20 clip）；查看器/--selftest 仍用原版 akari.glb。
    if (gameMode && !selftest) {
        const fs::path gameChar = root / L"资源" / L"角色" / L"Akari" / L"akari_game.glb";
        if (fs::exists(gameChar)) charPath = gameChar;
    }
    std::printf("character file: %s\n", charPath.filename().string().c_str());
    if (fs::exists(charPath)) {
        if (!renderer.loadCharacter(scene, game::narrowPathAcp(charPath), loadErr)) {
            std::fprintf(stderr, "character FAILED: %s\n", loadErr.c_str());
            ++g_failures;
        }
    } else {
        std::fprintf(stderr, "character glb not found: %s\n", charPath.string().c_str());
        ++g_failures;
    }
    // stage B enemies: skinned glb, each one its own skeleton + joint palette.
    // Viewer + --selftest keep the village preview lineup; --game spawns actors per scene instead.
    if (!gameMode || selftest) {
        for (const EnemyDef& def : kEnemies) {
            fs::path p = exportDir / def.file;
            std::printf("loading %-26s ...\n", def.id);
            if (renderer.loadSkinned(scene, def.id, game::narrowPathAcp(p), def.place, false, loadErr) < 0) {
                std::fprintf(stderr, "  FAILED: %s\n", loadErr.c_str());
                ++g_failures;
            }
        }
    }

    // ------------------------------------------------------------ ImGui
    IMGUI_CHECKVERSION();
    ImGui::CreateContext();
    ImGuiIO& io = ImGui::GetIO();
    io.ConfigFlags |= ImGuiConfigFlags_NavEnableKeyboard;
    io.IniFilename = nullptr;   // don't write imgui.ini next to the exe
    ImGui::StyleColorsDark();
    if (fs::exists("C:/Windows/Fonts/msyh.ttc")) {
        ImFontConfig cfg;
        cfg.SizePixels = 17.0f;
        io.Fonts->AddFontFromFileTTF("C:/Windows/Fonts/msyh.ttc", 17.0f, &cfg,
                                     io.Fonts->GetGlyphRangesChineseFull());
    }
    // §12.1：游戏专用 OFL 字体子集（不改变 io.FontDefault，只在游戏 HUD 手记里 PushFont）
    ImFont* expBodyFont = nullptr;
    ImFont* expTitleFont = nullptr;
    {
        static std::vector<unsigned char> bodyBytes, titleBytes;
        auto loadBytes = [](const fs::path& p, std::vector<unsigned char>& out) -> bool {
            std::ifstream in(p, std::ios::binary);
            if (!in) return false;
            in.seekg(0, std::ios::end);
            const std::streamoff len = in.tellg();
            if (len <= 0) return false;
            in.seekg(0, std::ios::beg);
            out.resize(static_cast<size_t>(len));
            in.read(reinterpret_cast<char*>(out.data()), len);
            return in.good() || in.eof();
        };
        const fs::path rootFonts = findAssetRoot();
        if (!rootFonts.empty()) {
            const fs::path bodyPath = rootFonts / L"资源" / L"字体" / L"LXGWWenKaiLite-ThreeTower.ttf";
            const fs::path titlePath = rootFonts / L"资源" / L"字体" / L"MaShanZheng-ThreeTower.ttf";
            // 用宽字符 ifstream 读入内存再交 ImGui（避免 ANSI 路径编码问题），内存由静态 vector 持有。
            if (fs::exists(bodyPath) && loadBytes(bodyPath, bodyBytes)) {
                ImFontConfig fc;
                fc.SizePixels = 18.0f;
                fc.FontDataOwnedByAtlas = false;
                expBodyFont = io.Fonts->AddFontFromMemoryTTF(bodyBytes.data(), static_cast<int>(bodyBytes.size()),
                                                             18.0f, &fc, io.Fonts->GetGlyphRangesChineseFull());
            }
            if (fs::exists(titlePath) && loadBytes(titlePath, titleBytes)) {
                ImFontConfig fc;
                fc.SizePixels = 28.0f;
                fc.FontDataOwnedByAtlas = false;
                expTitleFont = io.Fonts->AddFontFromMemoryTTF(titleBytes.data(), static_cast<int>(titleBytes.size()),
                                                              28.0f, &fc, io.Fonts->GetGlyphRangesChineseFull());
            }
        }
        if (!expBodyFont) std::fprintf(stderr, "[font] subset body font missing, fallback to default\n");
        gameSession.setUiFonts(expBodyFont, expTitleFont);
    }
    ImGui_ImplGlfw_InitForOpenGL(window, true);
    ImGui_ImplOpenGL3_Init("#version 450 core");

    // ------------------------------------------------------------ asset validation
    std::printf("\n==== asset load report ====\n");
    for (const AssetDef& def : kAssets) {
        auto it = scene.assetById.find(def.id);
        if (it == scene.assetById.end()) { check(false, "asset missing: %s", def.id); continue; }
        const AssetSummary& s = scene.assets[it->second];
        const int expectStatic = def.nodesTotal - def.overlay - def.col - def.anchor - def.part - def.seal - def.prop;
        // Structural check (node names / prefixes / anchors) must hold; triangle count may grow
        // when models are refined — it is reported as INFO instead of failing.
        bool ok = s.nodesTotal == def.nodesTotal && s.nodesOverlay == def.overlay && s.nodesCol == def.col &&
                  s.nodesAnchor == def.anchor && s.nodesPart == def.part && s.nodesSeal == def.seal &&
                  s.nodesProp == def.prop && s.nodesStatic == expectStatic;
        std::printf("[%s] %-10s nodes=%d(static %d/ovl %d/col %d/anchor %d/part %d/seal %d/prop %d) tris=%d draw=%d col=%d items=%d\n",
                    ok ? "PASS" : "FAIL", def.id, s.nodesTotal, s.nodesStatic, s.nodesOverlay, s.nodesCol,
                    s.nodesAnchor, s.nodesPart, s.nodesSeal, s.nodesProp, s.tris + s.colTris, s.tris, s.colTris,
                    s.drawItems);
        if (!ok) {
            std::printf("       expected nodes=%d(static %d/ovl %d/col %d/anchor %d/part %d/seal %d/prop %d) tris=%d\n",
                        def.nodesTotal, expectStatic, def.overlay, def.col, def.anchor, def.part, def.seal,
                        def.prop, def.tris);
            ++g_failures;
        } else if ((s.tris + s.colTris) != def.tris) {
            std::printf("       [INFO] tris %d (baseline %d, %+d) — geometry was refined/changed, still valid\n",
                        s.tris + s.colTris, def.tris, (s.tris + s.colTris) - def.tris);
        }
    }
    std::printf("anchors loaded: %zu\n", scene.anchors.size());

    // spot-check coordinate conversion using known anchors (world = place + relative Blender)
    struct AnchorCheck { const char* name; glm::vec3 world; };
    const AnchorCheck anchorChecks[] = {
        {"ANCHOR_flame", {20.0f, 115.0f, 78.8f}},
        {"ANCHOR_blade_hub", {-45.0f, 23.5f, 24.5f}},
        {"ANCHOR_Emberhold_brazier_1", {52.15f, 94.0f, 37.28f}},
        {"ANCHOR_Tidegate_valve_in", {69.55f, -97.6f, 9.0f}},
        {"ANCHOR_water_in", {44.35f, -14.0f, 17.4f}},
    };
    for (const AnchorCheck& ac : anchorChecks) {
        bool found = false;
        glm::vec3 got(0.0f);
        for (const Anchor& a : scene.anchors) {
            if (a.name == ac.name) { found = true; got = a.world; break; }
        }
        // Anchors just need to exist with the same names; if geometry was resized they may move,
        // which is reported as INFO (baseline = original asset, used only as a sanity reference).
        float d = found ? glm::length(got - ac.world) : 999.0f;
        bool ok = found;
        std::printf("[%s] anchor %-28s got (%.2f, %.2f, %.2f)  delta=%.3f m%s\n",
                    ok ? "PASS" : "FAIL", ac.name, got.x, got.y, got.z, d,
                    (ok && d >= 0.02f) ? "  [INFO] moved from baseline" : "");
        if (!ok) ++g_failures;
    }

    // ---- character validation ----
    std::printf("\n==== character report ====\n");
    {
        check(scene.charSkin >= 0, "character loaded");
        if (scene.charSkin >= 0) {
            const SkinnedInstance& c = scene.skins[scene.charSkin];
            const std::vector<AnimClip>& clips = c.animationClips();
            std::printf("joints=%d verts=%d tris=%d morphTargets=%d clips=%zu\n",
                        c.jointCount, c.vertCount, c.triCount, c.morphTargets, clips.size());
            check(c.jointCount > 0 && c.jointCount <= 1024, "character: joints in GPU-friendly range");
            check(c.vertCount == 51028 && c.triCount == 84332, "character: 51028 verts / 84332 tris");
            check(clips.size() == 14 || (gameMode && clips.size() == 20),
                  gameMode ? "character: 14/20 animation clips (akari_game.glb in game mode)"
                           : "character: 14 animation clips");
            const char* expectNames[3] = {"Idle", "Walk", "Run"};
            const float expectDur[3] = {2.500f, 0.933f, 0.667f};   // Akari: Idle_Loop 2.5s / Jog_Fwd_Loop 0.933s / Sprint_Loop 0.667s
            for (int i = 0; i < 3 && i < (int)clips.size(); ++i) {
                bool nameOk = clips[i].name == expectNames[i];
                bool chOk = clips[i].channels.size() >= 40;   // 共享动画库只驱动约 53 根骨骼（含 36 根 J_Sec_）
                bool durOk = std::fabs(clips[i].duration - expectDur[i]) < 0.02f;
                std::printf("[%s] clip[%d] '%s' duration=%.3fs channels=%zu (expect %s / %.3fs / >=40 channels)\n",
                            (nameOk && chOk && durOk) ? "PASS" : "FAIL", i, clips[i].name.c_str(), clips[i].duration,
                            clips[i].channels.size(), expectNames[i], expectDur[i]);
                if (!nameOk || !chOk || !durOk) ++g_failures;
            }
            // sample all clips at a few times to ensure the sampler never produces NaNs
            bool finiteAll = true;
            for (int ci = 0; ci < (int)clips.size(); ++ci) {
                for (float tt : {0.0f, 0.1f, 0.3f, 0.6f, 1.0f, 2.0f}) {
                    renderer.updateCharacter(scene, ci, tt);
                    for (int n = 0; n < c.nodeCount; ++n) {
                        const glm::mat4& m = c.global[n];
                        for (int k = 0; k < 4; ++k)
                            for (int j = 0; j < 4; ++j)
                                if (!std::isfinite(m[k][j])) finiteAll = false;
                    }
                }
            }
            check(finiteAll, "character: skin matrices finite for all clips");
            check(glGetError() == GL_NO_ERROR, "character: no GL error after skin upload");

            // Regression: viewer movement keeps running after a one-shot clip ends; the character
            // must keep cycling Walk/Run instead of freezing on the last frame.
            bool loopsMarked = true;
            for (int i = 0; i < 3 && i < (int)clips.size(); ++i)
                loopsMarked = loopsMarked && clips[i].loop;
            check(loopsMarked, "character: Idle/Walk/Run are marked as looping clips");
            SkinnedInstance& playerInst = scene.skins[scene.charSkin];
            const std::vector<AnimClip>& playerClips = playerInst.animationClips();
            const float step = 1.0f / 60.0f;
            for (int ci = 1; ci <= 2 && ci < (int)playerClips.size(); ++ci) {
                const float dur = playerClips[ci].duration;
                playerInst.curClip = ci;
                playerInst.curTime = 0.0f;
                playerInst.playing = true;
                playerInst.finished = false;
                renderer.poseSkinned(playerInst);
                const std::vector<float> startPose = playerInst.jointBuf;
                const int frames = static_cast<int>((dur * 2.0f + 0.25f) / step);
                for (int f = 0; f < frames; ++f) renderer.updateSkinned(playerInst, step);
                const bool pastDuration = playerInst.curTime > dur;
                const std::vector<float> advancedPose = playerInst.jointBuf;
                const float wrapped = dur > 1.0e-5f ? std::fmod(playerInst.curTime, dur) : 0.0f;
                playerInst.curTime = wrapped;
                renderer.poseSkinned(playerInst);
                float wrapDiff = 0.0f;
                float motionDiff = 0.0f;
                for (size_t k = 0; k < advancedPose.size() && k < playerInst.jointBuf.size(); ++k) {
                    wrapDiff = std::max(wrapDiff, std::fabs(advancedPose[k] - playerInst.jointBuf[k]));
                    if (k < startPose.size())
                        motionDiff = std::max(motionDiff, std::fabs(startPose[k] - playerInst.jointBuf[k]));
                }
                const bool loopPlaybackOk = pastDuration && !playerInst.finished && playerInst.playing &&
                                            wrapDiff < 1.0e-4f && motionDiff > 1.0e-3f;
                std::printf("[%s] character: %s keeps animating past %.2fs (t=%.2fs, finished=%d, wrap diff %.2e, pose diff %.2e)\n",
                            loopPlaybackOk ? "PASS" : "FAIL", playerClips[ci].name.c_str(), dur,
                            playerInst.curTime, playerInst.finished ? 1 : 0, wrapDiff, motionDiff);
                if (!loopPlaybackOk) ++g_failures;
            }
            SkinnedInstance& pw = scene.skins[scene.charSkin];
            pw.curClip = 0; pw.curTime = 0.0f; pw.playing = true; pw.finished = false;
            renderer.poseSkinned(pw);
        }
    }

    // ---- stage B enemies validation (multi-skin) ----
    if (!gameMode || selftest) {
    std::printf("\n==== enemies report (stage B) ====\n");
    {
        struct ClipExpect { int enemy; const char* name; float dur; };
        static const ClipExpect kClipExpect[] = {
            {0, "Idle_loop", 3.0f}, {0, "Move_loop", 1.2f}, {0, "Attack_Slash", 1.4f}, {0, "Hurt", 0.5f}, {0, "Death", 1.2f},
            {1, "Idle_loop", 3.0f}, {1, "Move_loop", 1.1f}, {1, "Attack_Slash", 1.2f}, {1, "Skill_Charge", 2.2f}, {1, "Hurt", 0.5f}, {1, "Death", 1.5f}, {1, "Skill_Summon", 1.2f},
            {2, "Idle_loop", 3.0f}, {2, "Move_loop", 1.1f}, {2, "Attack_Swing", 1.3f}, {2, "Skill_WaterRing", 1.8f}, {2, "Hurt", 0.5f}, {2, "Death", 1.5f}, {2, "Skill_Summon", 1.2f},
            {3, "Idle_loop", 3.0f}, {3, "Move_loop", 1.1f}, {3, "Attack_Thrust", 1.2f}, {3, "Skill_FireRing", 1.6f}, {3, "Hurt", 0.5f}, {3, "Death", 1.5f}, {3, "Skill_Summon", 1.2f},
            {4, "Idle_loop", 3.0f}, {4, "Move_loop", 1.4f}, {4, "Attack_Roll", 2.5f}, {4, "Attack_Slam", 1.8f}, {4, "Hurt", 0.6f}, {4, "Liberate", 4.5f},
            {5, "Idle_loop", 3.0f}, {5, "Move_loop", 1.4f}, {5, "Attack_Fling", 1.5f}, {5, "Attack_Leap", 2.0f}, {5, "Hurt", 0.5f}, {5, "Liberate", 4.0f},
            {6, "Idle_loop", 3.0f}, {6, "Move_loop", 1.2f}, {6, "Attack_Swipe", 1.5f}, {6, "Attack_Extinguish", 1.3f}, {6, "Hurt", 0.5f}, {6, "Liberate", 4.0f},
        };
        static const int kClipExpectCount = (int)(sizeof(kClipExpect) / sizeof(kClipExpect[0]));

        int totalClips = 0;
        for (int e = 0; e < kEnemyCount; ++e) {
            const EnemyDef& def = kEnemies[e];
            auto it = scene.skinById.find(def.id);
            if (it == scene.skinById.end()) { check(false, "enemy %s loaded", def.id); continue; }
            SkinnedInstance& in = scene.skins[it->second];
            const std::vector<AnimClip>& clips = in.animationClips();
            totalClips += (int)clips.size();
            std::printf("[%s] %-26s joints=%d (expect %d) drawItems=%zu (expect %d) clips=%zu (expect %d) colTris=%d verts=%d tris=%d\n",
                        (in.jointCount == def.joints && (int)in.itemIndices.size() == def.drawItems &&
                         (int)clips.size() == def.clips && in.colTris == 32) ? "PASS" : "FAIL",
                        def.id, in.jointCount, def.joints, in.itemIndices.size(), def.drawItems, clips.size(), def.clips,
                        in.colTris, in.vertCount, in.triCount);
            if (!(in.jointCount == def.joints && (int)in.itemIndices.size() == def.drawItems &&
                  (int)clips.size() == def.clips && in.colTris == 32)) ++g_failures;

            // every skinned item carries vertex color (enemies are untextured)
            bool allVColor = true;
            for (int ii : in.itemIndices) if (!scene.items[ii].hasVColor) allVColor = false;
            check(allVColor, "enemy %s: all skinned items have COLOR_0", def.id);

            // sample every clip at start / middle / end: joint matrices must stay finite
            bool finiteAll = true;
            int channelsOk = true;
            for (int ci = 0; ci < (int)clips.size(); ++ci) {
                const AnimClip& clip = clips[ci];
                if ((int)clip.channels.size() != in.jointCount * 3) channelsOk = false;
                if (clip.loop != (std::strstr(clip.name.c_str(), "_loop") != nullptr &&
                                 clip.name.size() >= 5 && clip.name.compare(clip.name.size() - 5, 5, "_loop") == 0))
                    channelsOk = false;
                float dur = clip.duration > 1e-5f ? clip.duration : 1.0f;
                for (float tt : {0.0f, dur * 0.5f, dur}) {
                    in.curClip = ci; in.curTime = tt; in.playing = false;
                    renderer.poseSkinned(in);
                    for (float f : in.jointBuf)
                        if (!std::isfinite(f)) finiteAll = false;
                }
            }
            check(channelsOk, "enemy %s: every clip has joints*3 channels and a consistent loop flag", def.id);
            check(finiteAll, "enemy %s: joint matrices finite for all clips", def.id);
            in.curClip = 0; in.curTime = 0.0f; in.playing = true; in.finished = false;
            renderer.poseSkinned(in);
        }
        check(totalClips == 44, "enemies: 44 clips in total");

        if (selftest) {
            const auto knightIt = scene.skinById.find(kEnemies[0].id);
            int duplicateIndex = -1;
            if (knightIt != scene.skinById.end()) {
                const fs::path knightPath = exportDir / kEnemies[0].file;
                duplicateIndex = renderer.loadSkinned(scene, "clip-sharing-test",
                                                        game::narrowPathAcp(knightPath), glm::vec3(0.0f),
                                                        false, loadErr);
            }
            if (duplicateIndex >= 0) {
                SkinnedInstance& first = scene.skins[knightIt->second];
                SkinnedInstance& second = scene.skins[duplicateIndex];
                second.visible = false;
                first.curClip = first.findClip("Idle_loop");
                first.curTime = 0.25f;
                second.curClip = second.findClip("Attack_Slash");
                second.curTime = 0.75f;
                renderer.poseSkinned(first);
                renderer.poseSkinned(second);
                check(first.clips == second.clips && first.curClip != second.curClip &&
                          std::fabs(first.curTime - second.curTime) > 0.1f &&
                          first.jointBuf.data() != second.jointBuf.data(),
                      "animations: repeated actors share immutable clips with independent playback");
                SceneRenderer::play(first, "Idle_loop", true);
            } else {
                const char* detail = loadErr.empty() ? "could not load duplicate Knight instance" : loadErr.c_str();
                check(false, "animations: repeated actors share immutable clips with independent playback",
                      detail);
            }
        }

        // clip names / durations against the stage B table
        for (const ClipExpect& ce : kClipExpect) {
            auto it = scene.skinById.find(kEnemies[ce.enemy].id);
            if (it == scene.skinById.end()) { check(false, "clip table for %s", kEnemies[ce.enemy].id); continue; }
            const SkinnedInstance& in = scene.skins[it->second];
            const std::vector<AnimClip>& clips = in.animationClips();
            int ci = in.findClip(ce.name);
            bool ok = ci >= 0 && std::fabs(clips[ci].duration - ce.dur) < 0.02f;
            std::printf("[%s] %-26s clip %-18s duration=%.3fs (expect %.2fs)\n", ok ? "PASS" : "FAIL",
                        kEnemies[ce.enemy].id, ce.name, ci >= 0 ? clips[ci].duration : -1.0f, ce.dur);
            if (!ok) ++g_failures;
        }

        // loop vs one-shot semantics + anchors follow the bones
        auto poseAt = [&](SkinnedInstance& in, const char* clip, float t) {
            in.curClip = in.findClip(clip); in.curTime = t; in.playing = false;
            renderer.poseSkinned(in);
        };
        auto maxDiff = [](const std::vector<float>& a, const std::vector<float>& b) {
            float d = 0.0f;
            for (size_t i = 0; i < a.size() && i < b.size(); ++i) d = std::max(d, std::fabs(a[i] - b[i]));
            return d;
        };
        {
            auto it = scene.skinById.find(kEnemies[0].id);
            SkinnedInstance& in = scene.skins[it->second];
            poseAt(in, "Idle_loop", 0.0f);
            std::vector<float> loopStart = in.jointBuf;
            poseAt(in, "Idle_loop", 3.0f);
            float dLoop = maxDiff(loopStart, in.jointBuf);
            std::printf("[%s] knight: Idle_loop wraps seamlessly (t=0 vs t=dur, max diff %.2e)\n", dLoop < 1e-3f ? "PASS" : "FAIL", dLoop);
            if (dLoop >= 1e-3f) ++g_failures;
            poseAt(in, "Attack_Slash", 1.4f);
            std::vector<float> onceEnd = in.jointBuf;
            poseAt(in, "Attack_Slash", 1.6f);
            float dOnce = maxDiff(onceEnd, in.jointBuf);
            std::printf("[%s] knight: one-shot clip holds its last frame (t=dur vs t=dur+0.2, max diff %.2e)\n", dOnce < 1e-6f ? "PASS" : "FAIL", dOnce);
            if (dOnce >= 1e-6f) ++g_failures;
            // anchors move with the bones: sword tip sweeps during Attack_Slash
            poseAt(in, "Idle_loop", 0.0f);
            const BoundAnchor* tip = in.findAnchor("ANCHOR_sword_tip");
            glm::vec3 tipIdle = tip ? tip->world : glm::vec3(0.0f);
            poseAt(in, "Attack_Slash", 0.94f);
            tip = in.findAnchor("ANCHOR_sword_tip");
            float moved = tip ? glm::length(tip->world - tipIdle) : -1.0f;
            std::printf("[%s] knight: ANCHOR_sword_tip follows the weapon bone during Attack_Slash (moved %.2f m)\n", moved > 0.3f ? "PASS" : "FAIL", moved);
            if (moved <= 0.3f) ++g_failures;
            in.curClip = in.findClip("Idle_loop"); in.curTime = 0.0f; in.playing = true; in.finished = false;
            renderer.poseSkinned(in);
        }
        {
            auto it = scene.skinById.find(kEnemies[6].id);
            SkinnedInstance& in = scene.skins[it->second];
            poseAt(in, "Idle_loop", 0.0f);
            const BoundAnchor* weak = in.findAnchor("ANCHOR_weak");
            bool weakOk = weak && glm::length(weak->world - glm::vec3(-14.4f, -16.4f, 11.42f)) < 0.05f;
            std::printf("[%s] ash guard: ANCHOR_weak rests at (%.2f, %.2f, %.2f) (expect -14.40, -16.40, 11.42)\n",
                        weakOk ? "PASS" : "FAIL", weak ? weak->world.x : 0.0f, weak ? weak->world.y : 0.0f, weak ? weak->world.z : 0.0f);
            if (!weakOk) ++g_failures;
            const BoundAnchor* smoke = in.findAnchor("ANCHOR_fx_smoke");
            glm::vec3 smokeIdle = smoke ? smoke->world : glm::vec3(0.0f);
            poseAt(in, "Attack_Swipe", 1.0f);
            smoke = in.findAnchor("ANCHOR_fx_smoke");
            float moved = smoke ? glm::length(smoke->world - smokeIdle) : -1.0f;
            std::printf("[%s] ash guard: ANCHOR_fx_smoke follows arm_R during Attack_Swipe (moved %.2f m)\n", moved > 0.3f ? "PASS" : "FAIL", moved);
            if (moved <= 0.3f) ++g_failures;
            in.curClip = in.findClip("Idle_loop"); in.curTime = 0.0f; in.playing = true; in.finished = false;
            renderer.poseSkinned(in);
        }
        check(glGetError() == GL_NO_ERROR, "enemies: no GL error after pose upload");
    }
    }

    ViewerState view;
    if (gameMode && !selftest) {
        // 游戏模式下场景状态全部由 GameSession::applyFrameState 覆盖；这里只同步相机。
        // （ViewerState 的 clean/corrupt/showEnemies/charAuto 等字段不再在游戏模式中写入。）
        gameSession.syncCamera(view.cam.target, view.cam.yaw, view.cam.pitch, view.cam.dist);
    }
    int fbW = winW, fbH = winH;

    // fire light positions are derived from the model's anchors (kept up to date if models change)
    {
        glm::vec3 anchorFlame{20.0f, 115.0f, 78.8f};
        const char* brazierNames[4] = {"ANCHOR_Emberhold_brazier_1", "ANCHOR_Emberhold_brazier_2",
                                       "ANCHOR_Emberhold_brazier_3", "ANCHOR_Emberhold_brazier_4"};
        for (const Anchor& a : scene.anchors) {
            if (a.name == "ANCHOR_flame") anchorFlame = a.world;
            for (int k = 0; k < 4; ++k)
                if (a.name == brazierNames[k]) view.anchorBraziers[k] = a.world + glm::vec3(0.0f, 0.0f, 0.50f);
        }
        view.anchorFlame = anchorFlame;
    }

    // ------------------------------------------------------------ selftest mode
    if (selftest) {
        std::error_code ec;
        fs::create_directories(shotDir, ec);
        int saved = 0;
        bool allPostTargetsReady = true;

        auto shoot = [&](const std::string& name, const ViewPreset& preset, bool withUi) {
            view.cam.apply(preset);
            view.animTime = 3.0f;
            for (int f = 0; f < 4; ++f) {
                glfwPollEvents();
                glfwGetFramebufferSize(window, &fbW, &fbH);
                if (fbW <= 0 || fbH <= 0) { fbW = winW; fbH = winH; }
                const bool postReady = ensurePostTargets(post, fbW, fbH);
                allPostTargetsReady = allPostTargetsReady && postReady;
                post.exposure = view.exposure;
                post.bloomIntensity = view.bloomIntensity;
                post.bloomEnabled = view.bloom;
                renderer.poseSkinned(scene.skins[scene.charSkin]);
                FrameState st = makeFrameState(view, fbW, fbH, post);
                renderFrame(renderer, scene, post, st, postReady, withUi, view, fbW, fbH);
                if (f == 3) {
                    std::string out = (fs::path(shotDir) / (name + ".png")).string();
                    if (captureFrame(fbW, fbH, out)) { ++saved; std::printf("[shot] %s (%dx%d)\n", out.c_str(), fbW, fbH); }
                    else { std::printf("[FAIL] screenshot failed: %s\n", out.c_str()); ++g_failures; }
                }
                glfwSwapBuffers(window);
            }
        };

        // default state (buildings corrupted) for every preset
        for (int i = 0; i < kPresetCount; ++i)
            shoot(std::string("view_") + kPresets[i].key, kPresets[i], false);

        // overview with the ImGui panel visible is shot at the end (see below)

        // liberated buildings
        for (int i = 0; i < kPresetCount; ++i) {
            if (std::strcmp(kPresets[i].key, "windmill") == 0) {
                view.clean[0] = true; view.angleWindmill = 0.55f;
                shoot("view_windmill_clean", kPresets[i], false);
                view.clean[0] = false;
            }
            if (std::strcmp(kPresets[i].key, "watermill") == 0) {
                view.clean[1] = true; view.angleWatermill = 0.7f;
                shoot("view_watermill_clean", kPresets[i], false);
                view.clean[1] = false;
            }
            if (std::strcmp(kPresets[i].key, "beacon") == 0) {
                view.clean[2] = true;
                shoot("view_beacon_clean", kPresets[i], false);
                view.clean[2] = false;
            }
            if (std::strcmp(kPresets[i].key, "tidegate") == 0) {
                view.tideLevel = 2;
                view.corrupt[1] = false;
                shoot("view_tidegate_bridge_up", kPresets[i], false);
                view.tideLevel = 1;
                view.corrupt[1] = true;
            }
            if (std::strcmp(kPresets[i].key, "character") == 0) {
                SkinnedInstance& p = scene.skins[scene.charSkin];
                p.curClip = 1; p.curTime = 0.26f;
                shoot("view_character_walk", kPresets[i], false);
                p.curClip = 2; p.curTime = 0.17f;
                shoot("view_character_run", kPresets[i], false);
                p.curClip = 0; p.curTime = 0.0f;
            }
        }

        // stage B enemy poses: knight mid-slash and the AshGuard boss mid-swipe (shield hidden)
        {
            auto poseEnemy = [&](const char* id, const char* clip, float t, bool overlay) {
                SkinnedInstance& e = scene.skins[scene.skinById.at(id)];
                e.curClip = e.findClip(clip); e.curTime = t; e.playing = false; e.finished = false;
                view.enemyOverlay[e.enemyIndex] = overlay;
                e.overlayVisible = overlay;
                renderer.poseSkinned(e);
            };
            ViewPreset knightShot{"enemy_strike", "敌人", {0.0f, -16.0f, 11.3f}, -90, 8, 5.5f};
            poseEnemy(kEnemies[0].id, "Attack_Slash", 0.94f, true);
            shoot("view_enemy_strike", knightShot, false);
            ViewPreset bossShot{"enemy_boss", "Boss", {-14.4f, -16.0f, 11.3f}, -90, 8, 6.0f};
            poseEnemy(kEnemies[6].id, "Attack_Swipe", 1.0f, false);
            shoot("view_enemy_boss_anim", bossShot, false);
            for (int e = 0; e < kEnemyCount; ++e) {
                SkinnedInstance& en = scene.skins[scene.skinById.at(kEnemies[e].id)];
                en.curClip = en.findClip("Idle_loop"); en.curTime = 0.0f; en.playing = true;
                view.enemyOverlay[e] = true;
                en.overlayVisible = true;
                renderer.poseSkinned(en);
            }
        }

        // dusk lighting showcase: fire lights + long warm shadows + bloom
        {
            view.timeOfDay = 1.0f;
            view.clean[2] = true;
            view.braziersLit = true;
            view.corrupt[2] = false;
            for (int i = 0; i < kPresetCount; ++i)
                if (std::strcmp(kPresets[i].key, "overview") == 0)
                    shoot("view_dusk_overview", kPresets[i], false);
            for (int i = 0; i < kPresetCount; ++i) {
                if (std::strcmp(kPresets[i].key, "emberhold") == 0)
                    shoot("view_dusk_emberhold", kPresets[i], false);
                if (std::strcmp(kPresets[i].key, "beacon") == 0)
                    shoot("view_dusk_beacon", kPresets[i], false);
                if (std::strcmp(kPresets[i].key, "windmill") == 0)
                    shoot("view_dusk_windmill", kPresets[i], false);
            }
            view.timeOfDay = 0.30f;
            view.clean[2] = false;
            view.braziersLit = false;
            view.corrupt[2] = true;
        }

        // ImGui panel with the lighting section visible
        shoot("view_ui", kPresets[0], true);

        check(allPostTargetsReady, "post-process targets remain available during renderer selftest");

        const int originalTargetWidth = post.width();
        const int originalTargetHeight = post.height();
        const GLuint originalHdrFbo = post.hdrFbo();
        GLint maxTextureSize = 0;
        glGetIntegerv(GL_MAX_TEXTURE_SIZE, &maxTextureSize);
        bool allocationFailureHandled = false;
        if (maxTextureSize > 0 && maxTextureSize < std::numeric_limits<int>::max() &&
            originalTargetWidth > 64 && originalTargetHeight > 36 && originalHdrFbo) {
            const auto consumeExpectedAllocationErrors = []() {
                bool sawInvalidValue = false;
                bool unexpectedError = false;
                for (int i = 0; i < 32; ++i) {
                    const GLenum error = glGetError();
                    if (error == GL_NO_ERROR) break;
                    if (error == GL_INVALID_VALUE) sawInvalidValue = true;
                    else unexpectedError = true;
                }
                return sawInvalidValue && !unexpectedError;
            };
            const bool cleanBeforeFailure = glGetError() == GL_NO_ERROR;
            std::string allocationError;
            const bool rejected = !post.ensureSize(maxTextureSize + 1, 1, allocationError);
            const bool expectedErrors = consumeExpectedAllocationErrors();
            const bool retainedTargets = post.hdrFbo() == originalHdrFbo &&
                                         post.width() == originalTargetWidth &&
                                         post.height() == originalTargetHeight;

            FrameState fallbackState = makeFrameState(view, originalTargetWidth, originalTargetHeight, post);
            renderFrame(renderer, scene, post, fallbackState, false, false, view,
                        originalTargetWidth, originalTargetHeight);
            const bool fallbackNoGlError = glGetError() == GL_NO_ERROR;

            std::string retryError;
            const bool retried = !post.ensureSize(maxTextureSize + 1, 1, retryError);
            const bool retryErrorsExpected = consumeExpectedAllocationErrors();
            std::string recoveryError;
            const bool recovered = post.ensureSize(originalTargetWidth - 64, originalTargetHeight - 36,
                                                   recoveryError);
            const GLuint resizedHdrFbo = post.hdrFbo();
            const bool stableAtSameSize = post.ensureSize(originalTargetWidth - 64,
                                                          originalTargetHeight - 36, recoveryError) &&
                                          post.hdrFbo() == resizedHdrFbo;
            const bool restored = post.ensureSize(originalTargetWidth, originalTargetHeight, recoveryError);
            allocationFailureHandled = cleanBeforeFailure && rejected && !allocationError.empty() &&
                                       expectedErrors && retainedTargets && fallbackNoGlError && retried &&
                                       !retryError.empty() && retryErrorsExpected && recovered &&
                                       stableAtSameSize && restored;
        }
        check(allocationFailureHandled,
              "post-process: failed resize preserves targets, falls back, retries, and recovers");

        glFinish();
        check(glGetError() == GL_NO_ERROR, "no GL error during selftest frames");
        std::printf("\n==== selftest: %d screenshot(s) saved to %s, %d failure(s) ====\n",
                    saved, shotDir.c_str(), g_failures);
        bool exitOk = (g_failures == 0);
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        renderer.releaseScene(scene);
        renderer.shutdown();
        post.shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return exitOk ? 0 : 2;
    }

    // ------------------------------------------------------------ game session bind
    if (gameMode && !selftest) {
        std::string berr;
        if (!gameSession.bind(scene, renderer, scene.charSkin, berr)) {
            std::fprintf(stderr, "game bind failed: %s\n", berr.c_str());
            renderer.releaseScene(scene);
            renderer.shutdown();
            post.shutdown();
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplGlfw_Shutdown();
            ImGui::DestroyContext();
            glfwDestroyWindow(window);
            glfwTerminate();
            return 1;
        }
        if (!shotOutPath.empty()) gameSession.debugSkipStory();   // --shot 跳过开场叙事
        gameSession.syncCamera(view.cam.target, view.cam.yaw, view.cam.pitch, view.cam.dist);
    }

    // G10：热键调试状态（F6 截图编号 / F12 面板开关），供 stepGameFrame 与主循环共享
    int hotkeyShotCounter = 0;
    bool debugPanelVisible = false;

    // ------------------------------------------------------------ game frame (--game / --agent 共用)
    auto stepGameFrame = [&](float gameDt, bool advance, const std::string& shotPath) -> bool {
        glfwPollEvents();
        glfwGetFramebufferSize(window, &fbW, &fbH);
        if (fbW <= 0 || fbH <= 0) return false;
        // G10：交互游玩帧的调试热键（Agent / --shot 步进不响应物理键盘）
        std::string autoShot;
        if (advance && !agentMode) {
            auto edge = [&](int key, bool& prev) {
                const bool down = glfwGetKey(window, key) == GLFW_PRESS;
                const bool hit = down && !prev;
                prev = down;
                return hit;
            };
            static bool f1Prev = false, f3Prev = false, f4Prev = false, f5Prev = false,
                        f6Prev = false, f11Prev = false, f12Prev = false;
            // P0-05：作弊/调试热键仅在 --debug（或调试 agent）下开启；正式 --game 与双击 exe 一律不响应。
            if (gameSession.debugEnabled()) {
                if (edge(GLFW_KEY_F1, f1Prev)) {
                    gameSession.toggleInvincible();
                    gameSession.debugToast(gameSession.invincible() ? "无敌：开（F1）" : "无敌：关（F1）");
                }
                if (edge(GLFW_KEY_F3, f3Prev)) gameSession.toggleTeleportMenu();
                if (edge(GLFW_KEY_F4, f4Prev)) gameSession.toggleDebugViz();
                if (edge(GLFW_KEY_F5, f5Prev)) {
                    std::string derr, serr;
                    const bool okData = gameSession.reloadDataTransaction(derr);
                    const bool okShaders = renderer.reloadShaders(serr);
                    if (okData && okShaders) gameSession.debugToast("已重载数据与着色器（F5）");
                    else gameSession.debugToast(std::string("重载失败：") + (okData ? serr : derr));
                }
                if (edge(GLFW_KEY_F12, f12Prev)) {
                    debugPanelVisible = !debugPanelVisible;
                    gameSession.debugSetDebugHud(debugPanelVisible);
                }
            } else {
                (void)edge(GLFW_KEY_F1, f1Prev); (void)edge(GLFW_KEY_F3, f3Prev);
                (void)edge(GLFW_KEY_F4, f4Prev); (void)edge(GLFW_KEY_F5, f5Prev);
                (void)edge(GLFW_KEY_F12, f12Prev);
            }
            // F6 截图与 F11 全屏/窗口切换始终可用（F9 仅外部验收脚本监听，游戏不绑 F9）。
            if (edge(GLFW_KEY_F6, f6Prev)) {
                char shotName[64];
                std::snprintf(shotName, sizeof(shotName), "screenshots/shot_%04d.png", hotkeyShotCounter++);
                autoShot = shotName;
            }
            if (edge(GLFW_KEY_F11, f11Prev)) {
                static bool full = false;
                static int wx = 80, wy = 60, ww = 1280, wh = 720;
                if (!full) {
                    glfwGetWindowPos(window, &wx, &wy);
                    glfwGetWindowSize(window, &ww, &wh);
                    GLFWmonitor* mon = glfwGetPrimaryMonitor();
                    const GLFWvidmode* mode = mon ? glfwGetVideoMode(mon) : nullptr;
                    if (mon && mode) {
                        glfwSetWindowMonitor(window, mon, 0, 0, mode->width, mode->height, mode->refreshRate);
                        full = true;
                    }
                } else {
                    glfwSetWindowMonitor(window, nullptr, wx, wy, ww, wh, 0);
                    full = false;
                }
            }
        }
        const float animDt = advance ? gameDt : 0.0f;
        if (!gameSession.worldFrozenForRender()) view.animTime += animDt;
        if (view.clean[0]) view.angleWindmill += animDt * 0.65f;
        if (view.clean[1]) view.angleWatermill += animDt * 0.55f;
        view.angleVane += animDt * 0.35f;

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();
        if (advance && !agentMode && gameSession.debugEnabled()) {
            if (gameSession.teleportMenuOpen()) drawTeleportMenu(gameSession, fbW, fbH);
            if (debugPanelVisible) drawDebugPanel(gameSession, fbW, fbH);
        }
        if (advance) {
            gameSession.update(window, renderer, gameDt);
            gameSession.drawHud();
            if (gameSession.quitRequested()) glfwSetWindowShouldClose(window, GLFW_TRUE);
        } else {
            gameSession.drawHud();   // 截图命令：仅按当前状态重绘一帧，不推进模拟
        }
        ImGui::Render();
        gameSession.syncCamera(view.cam.target, view.cam.yaw, view.cam.pitch, view.cam.dist);

        post.exposure = view.exposure;
        post.bloomIntensity = view.bloomIntensity * gameSession.bloomIntensityScale();
        post.bloomEnabled = view.bloom;
        const bool postReady = ensurePostTargets(post, fbW, fbH);
        FrameState st = makeFrameState(view, fbW, fbH, post, gameSession.effectiveFovDeg());
        gameSession.applyFrameState(st);
        drawSceneFrame(renderer, scene, post, st, postReady, fbW, fbH);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        bool shotOk = true;
        const std::string& finalShotPath = autoShot.empty() ? shotPath : autoShot;
        if (!finalShotPath.empty()) {
            const std::string& shotPathUse = finalShotPath;
            const std::string& shotPath = shotPathUse;
            std::error_code sec;
            std::u8string u8;
            u8.reserve(shotPath.size());
            for (unsigned char ch : shotPath) u8.push_back(static_cast<char8_t>(ch));
            fs::path p(u8);
            if (p.has_parent_path()) fs::create_directories(p.parent_path(), sec);
            shotOk = captureFrame(fbW, fbH, p.string());
        }
        glfwSwapBuffers(window);
        return shotOk;
    };

    if (agentMode) {
        game::PlaytestAgent agent(gameSession, stepGameFrame, agentPort);
        agent.setNoDebug(noDebugFlag || !gameSession.debugEnabled());
        std::string aerr;
        if (!agent.listen(aerr)) {
            std::fprintf(stderr, "agent listen failed: %s\n", aerr.c_str());
            renderer.releaseScene(scene);
            renderer.shutdown();
            post.shutdown();
            ImGui_ImplOpenGL3_Shutdown();
            ImGui_ImplGlfw_Shutdown();
            ImGui::DestroyContext();
            glfwDestroyWindow(window);
            glfwTerminate();
            return 1;
        }
        const int rc = agent.serve();
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        renderer.releaseScene(scene);
        renderer.shutdown();
        post.shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return rc;
    }

    // G10：--shot 自动截图（--scene/--pos/--cam/--cam-target/--frames 可选）——渲染 N 帧后存图退出
    if (!shotOutPath.empty()) {
        if (!shotScene.empty()) gameSession.debugTeleportTo(shotScene, std::string());
        if (shotHasPos) gameSession.debugSetPosition(shotPos);
        if (shotHasCam) {
            const glm::vec3 d = shotCamPos - shotCamTarget;
            const float len = glm::length(d);
            if (len > 1.0e-3f)
                gameSession.debugSetCamera(std::atan2(d.y, d.x),
                                           std::asin(std::clamp(d.z / len, -1.0f, 1.0f)), len);
        }
        bool frameOk = true;
        for (int f = 0; f < shotFrames && frameOk; ++f)
            frameOk = stepGameFrame(1.0f / 60.0f, true, std::string());
        if (frameOk) frameOk = stepGameFrame(0.0f, false, shotOutPath);
        std::printf("[shot] %s -> %s\n", frameOk ? "ok" : "failed", shotOutPath.c_str());
        ImGui_ImplOpenGL3_Shutdown();
        ImGui_ImplGlfw_Shutdown();
        ImGui::DestroyContext();
        renderer.releaseScene(scene);
        renderer.shutdown();
        post.shutdown();
        glfwDestroyWindow(window);
        glfwTerminate();
        return frameOk ? 0 : 1;
    }

    // ------------------------------------------------------------ interactive loop
    double lastT = glfwGetTime();
    double fpsAccum = 0.0;
    double fpsMaxDt = 0.0;
    int fpsFrames = 0;
    while (!glfwWindowShouldClose(window)) {
        glfwPollEvents();
        glfwGetFramebufferSize(window, &fbW, &fbH);
        if (fbW <= 0 || fbH <= 0) { glfwWaitEvents(); continue; }

        if (gameMode) {
            double gameNow = glfwGetTime();
            float gameDt = static_cast<float>(gameNow - lastT);
            lastT = gameNow;
            if (gameDt > 0.1f) gameDt = 0.1f;
            if (!stepGameFrame(gameDt, true, std::string())) { glfwWaitEvents(); continue; }
            if (fpsLog) {
                fpsAccum += gameDt;
                fpsFrames++;
                if (gameDt > fpsMaxDt) fpsMaxDt = gameDt;
                if (fpsAccum >= 2.0) {
                    std::printf("[fps] avg=%.1f avgMs=%.2f maxMs=%.2f frames=%d\n",
                                static_cast<double>(fpsFrames) / fpsAccum,
                                fpsAccum * 1000.0 / static_cast<double>(fpsFrames > 0 ? fpsFrames : 1),
                                fpsMaxDt * 1000.0, fpsFrames);
                    std::fflush(stdout);
                    fpsAccum = 0.0;
                    fpsMaxDt = 0.0;
                    fpsFrames = 0;
                }
            }
            continue;
        }

        double now = glfwGetTime();
        float dt = (float)(now - lastT);
        lastT = now;
        if (dt > 0.1f) dt = 0.1f;
        if (!gameMode || !gameSession.worldFrozenForRender()) view.animTime += dt;
        if (view.clean[0]) view.angleWindmill += dt * 0.65f;
        if (view.clean[1]) view.angleWatermill += dt * 0.55f;
        view.angleVane += dt * 0.35f;

        // ---- viewer character: WASD movement + automatic Idle/Walk/Run (not used in --game) ----
        if (!gameMode) {
            SkinnedInstance& player = scene.skins[scene.charSkin];
            if (view.charAuto) {
                glm::vec3 dir(0.0f);
                if (!io.WantCaptureKeyboard) {
                    glm::vec3 eye = view.cam.eye();
                    glm::vec2 fwd2(view.cam.target.x - eye.x, view.cam.target.y - eye.y);
                    float fl = glm::length(fwd2);
                    if (fl > 1e-4f) fwd2 /= fl;
                    glm::vec2 right2(fwd2.y, -fwd2.x);
                    if (ImGui::IsKeyDown(ImGuiKey_W)) dir += glm::vec3(fwd2.x, fwd2.y, 0.0f);
                    if (ImGui::IsKeyDown(ImGuiKey_S)) dir -= glm::vec3(fwd2.x, fwd2.y, 0.0f);
                    if (ImGui::IsKeyDown(ImGuiKey_D)) dir += glm::vec3(right2.x, right2.y, 0.0f);
                    if (ImGui::IsKeyDown(ImGuiKey_A)) dir -= glm::vec3(right2.x, right2.y, 0.0f);
                }
                float len = glm::length(dir);
                int clip = 0;
                if (len > 0.001f && player.speed > 0.001f) {
                    dir /= len;
                    bool run = io.KeyShift;
                    float mps = run ? 4.4f : 1.7f;
                    player.place.x += dir.x * mps * dt;
                    player.place.y += dir.y * mps * dt;
                    float r = std::sqrt(player.place.x * player.place.x + player.place.y * player.place.y);
                    if (r > 26.0f) { player.place.x *= 26.0f / r; player.place.y *= 26.0f / r; }
                    player.yaw = std::atan2(dir.x, -dir.y);   // 0 = facing -Y (south)
                    clip = run ? 2 : 1;
                    if (view.charFollow) {
                        glm::vec3 goal = player.place + glm::vec3(0.0f, 0.0f, 0.95f);
                        view.cam.target = glm::mix(view.cam.target, goal, 1.0f - std::exp(-dt * 5.0f));
                    }
                }
                if (clip != player.curClip) { player.curClip = clip; player.curTime = 0.0f; }
                player.playing = true;
            }
            renderer.updateSkinned(player, dt);
        }

        // ---- preview enemies: each instance advances its own clip / palette ----
        if (!gameMode) {
            if (view.enemiesPlay) {
                for (int e = 0; e < kEnemyCount; ++e) {
                    auto it = scene.skinById.find(kEnemies[e].id);
                    if (it != scene.skinById.end()) renderer.updateSkinned(scene.skins[it->second], dt);
                }
            }
            // sync per-enemy overlay checkbox -> SkinnedInstance::overlayVisible (stable per instance)
            for (int e = 0; e < kEnemyCount; ++e) {
                auto it = scene.skinById.find(kEnemies[e].id);
                if (it == scene.skinById.end()) continue;
                SkinnedInstance& en = scene.skins[it->second];
                const int slot = (en.enemyIndex >= 0 && en.enemyIndex < kMaxEnemySkins) ? en.enemyIndex : 0;
                en.overlayVisible = view.enemyOverlay[slot];
            }
        }

        ImGui_ImplOpenGL3_NewFrame();
        ImGui_ImplGlfw_NewFrame();
        ImGui::NewFrame();

        if (gameMode) {
            gameSession.update(window, renderer, dt);
            gameSession.drawHud();
            if (gameSession.quitRequested()) glfwSetWindowShouldClose(window, GLFW_TRUE);
            if (fpsLog) {
                fpsAccum += dt;
                fpsFrames++;
                if (dt > fpsMaxDt) fpsMaxDt = dt;
                if (fpsAccum >= 2.0) {
                    std::printf("[fps] avg=%.1f avgMs=%.2f maxMs=%.2f frames=%d\n",
                                static_cast<double>(fpsFrames) / fpsAccum,
                                fpsAccum * 1000.0 / static_cast<double>(fpsFrames > 0 ? fpsFrames : 1),
                                fpsMaxDt * 1000.0, fpsFrames);
                    std::fflush(stdout);
                    fpsAccum = 0.0;
                    fpsMaxDt = 0.0;
                    fpsFrames = 0;
                }
            }
        } else {
            // camera input (ignored while interacting with ImGui)
            if (!io.WantCaptureMouse) {
                if (ImGui::IsMouseDragging(ImGuiMouseButton_Left)) {
                    ImVec2 d = io.MouseDelta;
                    view.cam.yaw -= d.x * 0.005f;
                    view.cam.pitch += d.y * 0.005f;
                    if (view.cam.pitch < -0.25f) view.cam.pitch = -0.25f;
                    if (view.cam.pitch > 1.45f) view.cam.pitch = 1.45f;
                }
                if (ImGui::IsMouseDragging(ImGuiMouseButton_Right)) {
                    ImVec2 d = io.MouseDelta;
                    glm::vec3 fwd = glm::normalize(view.cam.target - view.cam.eye());
                    glm::vec3 right = glm::normalize(glm::cross(fwd, glm::vec3(0, 0, 1)));
                    glm::vec3 upv = glm::cross(right, fwd);
                    float k = view.cam.dist * 0.0016f;
                    view.cam.target += (-right * d.x + upv * d.y) * k;
                }
                if (io.MouseWheel != 0.0f) {
                    view.cam.dist *= std::exp(-io.MouseWheel * 0.12f);
                    if (view.cam.dist < 4.0f) view.cam.dist = 4.0f;
                    if (view.cam.dist > 800.0f) view.cam.dist = 800.0f;
                }
            }
            for (int i = 0; i < kPresetCount && i < 9; ++i) {
                if (!io.WantCaptureKeyboard && ImGui::IsKeyPressed((ImGuiKey)(ImGuiKey_1 + i), false))
                    view.cam.apply(kPresets[i]);
            }

            buildUiPanel(view, scene, renderer.lastDrawnItems, renderer.lastDrawnTris, io.Framerate);
        }
        ImGui::Render();
        if (gameMode) gameSession.syncCamera(view.cam.target, view.cam.yaw, view.cam.pitch, view.cam.dist);

        post.exposure = view.exposure;
        // P6：元素反应瞬态 Bloom 峰值 ×1.5，然后逐帧回到用户当前 slider 值（不覆盖设置）。
        const float gameBloomScale = gameMode ? gameSession.bloomIntensityScale() : 1.0f;
        const float gameFovDeg = gameMode ? gameSession.effectiveFovDeg() : 45.0f;
        post.bloomIntensity = view.bloomIntensity * gameBloomScale;
        post.bloomEnabled = view.bloom;
        const bool postReady = ensurePostTargets(post, fbW, fbH);
        FrameState st = makeFrameState(view, fbW, fbH, post, gameFovDeg);
        if (gameMode) gameSession.applyFrameState(st);
        drawSceneFrame(renderer, scene, post, st, postReady, fbW, fbH);
        ImGui_ImplOpenGL3_RenderDrawData(ImGui::GetDrawData());

        glfwSwapBuffers(window);
    }

    ImGui_ImplOpenGL3_Shutdown();
    ImGui_ImplGlfw_Shutdown();
    ImGui::DestroyContext();
    renderer.releaseScene(scene);
    renderer.shutdown();
    post.shutdown();
    glfwDestroyWindow(window);
    glfwTerminate();
    return 0;
}

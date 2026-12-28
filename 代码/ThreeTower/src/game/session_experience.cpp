// 72h 游玩体验优化：会话侧整合实现（元素场/融合、闪避、骑帚、牵星线、手记地图、叙事舞台、设置/音频）。
// 规格：docs/游玩体验优化方案.md。此文件由主 Agent 独占维护。
#include "game/session.h"

#include "game/spell_fx.h"
#include "game/json.h"
#include "game/glbscan.h"

#ifndef GLFW_INCLUDE_NONE
#define GLFW_INCLUDE_NONE
#endif
#include <GLFW/glfw3.h>
#include <glad/gl.h>
#include <stb_image.h>

#include "imgui.h"
#include "scene.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <unordered_set>

namespace game {

namespace {

constexpr float kExpPi = 3.14159265358979323846f;
constexpr float kExpYawSouth = 0.0f;

glm::vec3 expElementColor(Element e)
{
    return e == Element::Fire ? glm::vec3(1.25f, 0.52f, 0.18f)
         : (e == Element::Water ? glm::vec3(0.32f, 0.62f, 1.15f) : glm::vec3(0.24f, 1.05f, 0.90f));
}

glm::vec2 h2(const glm::vec3& a, const glm::vec3& b)
{
    return glm::vec2(a.x - b.x, a.y - b.y);
}

float numOr(const json::Value& o, const char* key, float fallback)
{
    const json::Value* v = o.find(key);
    return (v && v->isNumber() && std::isfinite(v->number)) ? static_cast<float>(v->number) : fallback;
}

std::string strOr(const json::Value& o, const char* key, const std::string& fallback = {})
{
    const json::Value* v = o.find(key);
    return (v && v->isString()) ? v->string : fallback;
}

glm::vec3 vec3Or(const json::Value& o, const char* key, const glm::vec3& fallback)
{
    const json::Value* v = o.find(key);
    if (!v || !v->isArray() || v->array.size() != 3) return fallback;
    for (int i = 0; i < 3; ++i)
        if (!v->array[static_cast<size_t>(i)].isNumber()) return fallback;
    return glm::vec3(static_cast<float>(v->array[0].number), static_cast<float>(v->array[1].number),
                     static_cast<float>(v->array[2].number));
}

std::string npcKeyFromDialogueId(const std::string& dialogueId)
{
    if (dialogueId.rfind("village_", 0) != 0) return {};
    std::string rest = dialogueId.substr(8);
    const size_t us = rest.find('_');
    if (us != std::string::npos) rest = rest.substr(0, us);
    return rest;
}

} // namespace

// ===========================================================================
// 初始化：数据加载与设置
// ===========================================================================

void GameSession::initExperienceSystems(const std::filesystem::path& dataDir)
{
    // ---- 元素场配置（由 spells.json charged 读取；读不到时保留默认 FieldMagicConfig） ----
    fieldCfg_ = FieldMagicConfig{};
    json::Value spellsRoot;
    std::string jerr;
    if (json::parseFile(dataDir / "spells.json", spellsRoot, jerr)) {
        const json::Value* arr = spellsRoot.find("spells");
        if (arr && arr->isArray()) {
            for (const json::Value& sp : arr->array) {
                const std::string id = strOr(sp, "id");
                const int ei = id == "wind" ? 0 : (id == "water" ? 1 : (id == "fire" ? 2 : -1));
                if (ei < 0) continue;
                const json::Value* c = sp.find("charged");
                if (!c || !c->isObject()) continue;
                FieldMagicElementParams& p = fieldCfg_.elements[ei];
                p.radius = numOr(*c, "fieldRadius", p.radius);
                p.height = numOr(*c, "fieldHeight", p.height);
                p.duration = numOr(*c, "fieldDuration", p.duration);
                p.cooldown = numOr(*c, "cooldown", p.cooldown);
                p.chargeTime = numOr(*c, "chargeTime", p.chargeTime);
                p.maxOverhold = numOr(*c, "maxOverhold", p.maxOverhold);
                p.tickInterval = numOr(*c, "tickInterval", p.tickInterval);
                p.damagePerSecond = numOr(*c, "damagePerSecond", p.damagePerSecond);
                p.range = numOr(*c, "range", p.range);
                p.discreteConeDeg = numOr(*c, "discreteDirectAimConeDeg", p.discreteConeDeg);
            }
        }
    }
    fieldSys_.configure(fieldCfg_);
    fieldCharge_.configure(fieldCfg_);
    fieldCharge_.reset();
    fieldSys_.clearAll();
    combat_.setFieldMode(true);

    // ---- 牵星线配置 ----
    {
        std::vector<TkPropDef> props;
        std::vector<TkSocketDef> sockets;
        json::Value root;
        if (json::parseFile(dataDir / "telekinesis.json", root, jerr)) {
            const json::Value* pa = root.find("props");
            if (pa && pa->isArray()) {
                for (const json::Value& p : pa->array) {
                    TkPropDef d;
                    d.id = strOr(p, "id");
                    d.kind = strOr(p, "kind", "crate");
                    d.radius = numOr(p, "radius", d.radius);
                    d.height = numOr(p, "height", d.height);
                    d.homePos = vec3Or(p, "homePos", glm::vec3(0.0f));
                    if (!d.id.empty()) props.push_back(d);
                }
            }
            const json::Value* sa = root.find("sockets");
            if (sa && sa->isArray()) {
                for (const json::Value& s : sa->array) {
                    TkSocketDef d;
                    d.id = strOr(s, "id");
                    d.pos = vec3Or(s, "pos", glm::vec3(0.0f));
                    d.radius = numOr(s, "radius", d.radius);
                    d.acceptKind = strOr(s, "acceptKind", "any");
                    d.rewardFlag = strOr(s, "rewardFlag");
                    d.journalKey = strOr(s, "journalKey");
                    d.confirmSeconds = numOr(s, "confirmSeconds", 0.4f);
                    d.holdHeightOffset = numOr(s, "holdHeightOffset", 0.0f);
                    if (!d.id.empty()) sockets.push_back(d);
                }
            }
        }
        tkSocketDefs_ = sockets;
        tk_.configure(props, sockets);
    }

    // ---- 叙事数据 ----
    {
        std::string nerr;
        if (!loadNarrativeData(dataDir / "narrative.json", narrativeData_, nerr)) {
            std::fprintf(stderr, "[narrative] %s; falling back to builtin\n", nerr.c_str());
            narrativeData_ = makeBuiltinNarrativeData();
        }
    }

    // ---- 全局设置（saves/settings.json；与存档解耦） ----
    settingsPath_ = savePathFs_.parent_path() / L"settings.json";
    {
        std::string serr;
        if (!loadSettings(settingsPath_, settings_, serr)) {
            settings_ = defaultSettings();
            if (!serr.empty()) std::fprintf(stderr, "[settings] load failed: %s\n", serr.c_str());
        }
    }
    applySettingsToRuntime();
    handbook_.close();
}

void GameSession::applySettingsToRuntime()
{
    settings_.clampAll();
    mouseSensitivity_ = settings_.sensitivity;
    fovDeg_ = settings_.fovDeg;
    invertY_ = settings_.invertY;
    controlsHintEnabled_ = settings_.showBottomHints;
    compassEnabled_ = settings_.showCompass;
    puzzleHintEnabled_ = settings_.puzzleHints;
    save_.sensitivity = settings_.sensitivity;
    save_.masterVolume = settings_.masterVolume;
    save_.fovDeg = settings_.fovDeg;
    save_.invertY = settings_.invertY;
    audio_.setMasterVolume(settings_.masterVolume);
    audio_.setMusicVolume(settings_.musicVolume);
    audio_.setSfxVolume(settings_.sfxVolume);
    audio_.setAmbienceVolume(settings_.ambienceVolume);
    // 全屏切换（仅在窗口可用、非 agent 虚拟输入时实际应用）
    static bool lastFullscreen = false;
    if (settings_.fullscreen != lastFullscreen && gameWindow_ && !agentInputActive_) {
        GLFWmonitor* mon = glfwGetPrimaryMonitor();
        const GLFWvidmode* mode = mon ? glfwGetVideoMode(mon) : nullptr;
        if (settings_.fullscreen && mon && mode)
            glfwSetWindowMonitor(gameWindow_, mon, 0, 0, mode->width, mode->height, mode->refreshRate);
        else
            glfwSetWindowMonitor(gameWindow_, nullptr, 80, 60, 1280, 720, 0);
        lastFullscreen = settings_.fullscreen;
    }
}

void GameSession::tickSettingsPersistence(float dt)
{
    if (settings_.disableShake && !vfx_.enabled()) { /* placeholder: vfx shake disabled below */ }
    if (settingsDebounce_.tick(dt)) {
        std::string err;
        if (!saveSettingsAtomic(settingsPath_, settings_, err))
            std::fprintf(stderr, "[settings] save failed: %s\n", err.c_str());
    }
}

// ===========================================================================
// 场景资产加载（骑帚/箱桶/小道具/Miya）与地图纹理
// ===========================================================================

void GameSession::loadExperienceSceneAssets()
{
    if (!scene_ || !renderer_ || expPropsLoaded_) return;
    expPropsLoaded_ = true;
    const std::filesystem::path expDir = assetRoot_ / L"资源" / L"模型" / L"Experience";
    const std::filesystem::path gpDir = assetRoot_ / L"资源" / L"模型" / L"Gameplay";
    std::string lerr;

    if (std::filesystem::exists(expDir / L"prop_broom.glb")) {
        if (renderer_->loadGlb(*scene_, "exp_broom", "Broom", narrowPathAcp(expDir / L"prop_broom.glb"),
                               glm::vec3(0.0f), glm::vec3(0.0f), 0, lerr)) hasBroomAsset_ = true;
        else std::fprintf(stderr, "[exp] broom load failed: %s\n", lerr.c_str());
    }
    if (std::filesystem::exists(expDir / L"prop_crate_large.glb")) {
        if (renderer_->loadGlb(*scene_, "exp_crate", "Crate", narrowPathAcp(expDir / L"prop_crate_large.glb"),
                               glm::vec3(0.0f), glm::vec3(0.0f), 0, lerr)) hasCrateAsset_ = true;
        else std::fprintf(stderr, "[exp] crate load failed: %s\n", lerr.c_str());
    }
    if (std::filesystem::exists(expDir / L"prop_barrel_large.glb")) {
        if (renderer_->loadGlb(*scene_, "exp_barrel", "Barrel", narrowPathAcp(expDir / L"prop_barrel_large.glb"),
                               glm::vec3(0.0f), glm::vec3(0.0f), 0, lerr)) hasBarrelAsset_ = true;
        else std::fprintf(stderr, "[exp] barrel load failed: %s\n", lerr.c_str());
    }
    if (std::filesystem::exists(gpDir / L"experience_props.glb")) {
        if (renderer_->loadGlb(*scene_, "exp_props", "ExperienceProps",
                               narrowPathAcp(gpDir / L"experience_props.glb"), glm::vec3(0.0f),
                               glm::vec3(0.0f), 0, lerr)) hasExpPropAsset_ = true;
        else std::fprintf(stderr, "[exp] props load failed: %s\n", lerr.c_str());
    }

    // Miya：蒙皮 NPC（资源/角色/Miya/miya.glb）
    const std::filesystem::path miyaPath = assetRoot_ / L"资源" / L"角色" / L"Miya" / L"miya.glb";
    if (std::filesystem::exists(miyaPath)) {
        const int idx = renderer_->loadSkinned(*scene_, "npc_miya", narrowPathAcp(miyaPath),
                                               glm::vec3(0.0f), false, lerr, true);
        if (idx >= 0) {
            SkinnedInstance& in = scene_->skins[idx];
            in.sceneGroup = 0;
            in.visible = false;
            SceneRenderer::play(in, "idle_loop", true);
            in.playing = true;
            in.finished = false;
            renderer_->poseSkinned(in);
            miyaSkin_ = idx;
        } else {
            std::fprintf(stderr, "[exp] miya load failed: %s\n", lerr.c_str());
        }
    }

    // 手记地图纹理（资源/界面/map_outdoor.png）
    if (mapTexture_ == 0) {
        const std::string mapPath = narrowPathAcp(assetRoot_ / L"资源" / L"界面" / L"map_outdoor.png");
        int mw = 0, mh = 0, mc = 0;
        unsigned char* pixels = stbi_load(mapPath.c_str(), &mw, &mh, &mc, 4);
        if (pixels) {
            GLuint tex = 0;
            glGenTextures(1, &tex);
            glBindTexture(GL_TEXTURE_2D, tex);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MIN_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_MAG_FILTER, GL_LINEAR);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_S, GL_CLAMP_TO_EDGE);
            glTexParameteri(GL_TEXTURE_2D, GL_TEXTURE_WRAP_T, GL_CLAMP_TO_EDGE);
            glTexImage2D(GL_TEXTURE_2D, 0, GL_SRGB8_ALPHA8, mw, mh, 0, GL_RGBA, GL_UNSIGNED_BYTE, pixels);
            glBindTexture(GL_TEXTURE_2D, 0);
            stbi_image_free(pixels);
            mapTexture_ = static_cast<unsigned int>(tex);
        } else {
            std::fprintf(stderr, "[exp] map texture not found: %s\n", mapPath.c_str());
        }
    }
}

// ===========================================================================
// 手记（J/M）与地图
// ===========================================================================

void GameSession::openHandbook(HandbookTab tab)
{
    handbook_.openTab(tab);
    if (titleMenu_ || endingSummary_ || storyActive_ || paused_ || dialogueOpen_) return;
    audio_.play(Sfx::BookOpen, 0.7f);
}

void GameSession::closeHandbook()
{
    if (!handbook_.open) return;
    handbook_.close();
    audio_.play(Sfx::BookClose, 0.7f);
}

void GameSession::toggleHandbookOrMap(HandbookTab tab)
{
    if (titleMenu_ || endingSummary_ || storyActive_ || dialogueOpen_ || cinematic_.active()) return;
    if (handbook_.open) {
        // 再按同一键关闭对应模式
        if ((tab == HandbookTab::Journey && handbook_.tab == HandbookTab::Journey) ||
            (tab == HandbookTab::Map && handbook_.tab == HandbookTab::Map)) {
            closeHandbook();
            return;
        }
        handbook_.openTab(tab);
        audio_.play(Sfx::Paper, 0.6f);
    } else {
        openHandbook(tab);
    }
}

void GameSession::drawHandbookWindow()
{
    if (!handbook_.open) return;
    ImGuiIO& io = ImGui::GetIO();
    const ImVec2 ds = io.DisplaySize;
    if (ds.x <= 0.0f || ds.y <= 0.0f) return;
    ImFont* body = bodyFont_ ? bodyFont_ : ImGui::GetFont();
    ImFont* title = titleFont_ ? titleFont_ : body;
    if (body) ImGui::PushFont(body);

    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (dl) dl->AddRectFilled(ImVec2(0, 0), ds, IM_COL32(8, 12, 22, 200));

    const float winW = std::min(ds.x * 0.86f, 1080.0f);
    const float winH = std::min(ds.y * 0.86f, 700.0f);
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowSize(ImVec2(winW, winH), ImGuiCond_Always);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.07f, 0.095f, 0.17f, 0.94f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.79f, 0.64f, 0.37f, 0.65f));
    ImGui::PushStyleColor(ImGuiCol_Text, ImVec4(0.95f, 0.92f, 0.85f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.21f, 0.32f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.26f, 0.34f, 0.48f, 1.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(18.0f, 14.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 5.0f);
    ImGui::Begin("##handbook", nullptr,
                 ImGuiWindowFlags_NoTitleBar | ImGuiWindowFlags_NoResize | ImGuiWindowFlags_NoMove |
                 ImGuiWindowFlags_NoSavedSettings);

    if (title) ImGui::PushFont(title);
    ImGui::TextUnformatted("莱娅的旅行手记");
    if (title) ImGui::PopFont();
    ImGui::SameLine();
    ImGui::TextDisabled("   J / Esc 关闭 · M 地图 · 1-4 切换页签");

    static const char* kTabNames[4] = {"旅路", "地图", "法术与手记", "日记"};
    for (int i = 0; i < 4; ++i) {
        if (i) ImGui::SameLine();
        const bool active = static_cast<int>(handbook_.tab) == i;
        if (active) ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.42f, 0.34f, 0.20f, 0.98f));
        if (ImGui::Button(kTabNames[i], ImVec2(150.0f, 34.0f))) {
            handbook_.tab = static_cast<HandbookTab>(i);
            audio_.play(Sfx::Paper, 0.55f);
        }
        if (active) ImGui::PopStyleColor();
    }
    ImGui::Separator();

    if (handbook_.tab == HandbookTab::Journey) {
        struct LineInfo { const char* name; const char* orb; int fortress; int bld; };
        static const LineInfo kLines[3] = {{"风之试炼 · 风语哨垒 / 风车磨坊", "wind", 0, 0},
                                           {"水之试炼 · 潮闸堡 / 水车磨坊", "water", 1, 1},
                                           {"火之试炼 · 余烬岗 / 烽火塔", "fire", 2, 2}};
        ImGui::BeginChild("##journey_scroll", ImVec2(0, 0), ImGuiChildFlags_None);
        for (const LineInfo& li : kLines) {
            LineProgressInput inp;
            inp.fortressCleared = !corrupt_[li.fortress];
            inp.captainDefeated = save_.defeatedCaptains.count(li.orb) > 0 || !corrupt_[li.fortress];
            inp.orbOwned = hasOrb(li.orb);
            inp.buildingClean = clean_[li.bld];
            const auto steps = buildLineSteps(inp);
            ImGui::SeparatorText(li.name);
            for (const ChapterStep& s : steps)
                ImGui::BulletText("%s  %s", s.done ? "[x]" : "[ ]", s.label.c_str());
        }
        ImGui::SeparatorText("当前建议");
        ImGui::TextWrapped("%s", objectiveText().c_str());
        ImGui::SeparatorText("可选见闻");
        ImGui::BulletText("惊喜宝箱与心之碎片：已开 %d / %d", static_cast<int>(save_.chests.size()), chestCount());
        ImGui::BulletText("日记：%d / %d", static_cast<int>(save_.diaries.size()), diaryTotalCount());
        ImGui::BulletText("元素融合发现：%d / 2", fusionCount());
        ImGui::BulletText("牵星线见闻：%d / 3", tk_.solvedSocketCount());
        ImGui::EndChild();
    } else if (handbook_.tab == HandbookTab::Map) {
        ImGui::BeginChild("##map_scroll", ImVec2(0, 0), ImGuiChildFlags_None);
        const float mapSize = std::min(winH - 130.0f, 520.0f) * (handbook_.mapZoomLevel == 0 ? 1.0f :
                                   (handbook_.mapZoomLevel == 1 ? 1.5f : 2.0f));
        if (mapTexture_ != 0) {
            ImGui::Image(static_cast<ImTextureID>(static_cast<intptr_t>(mapTexture_)), ImVec2(mapSize, mapSize));
            // 玩家箭头覆盖在地图图片上
            const ImVec2 imgPos = ImGui::GetItemRectMin();
            ImDrawList* mdl = ImGui::GetWindowDrawList();
            const glm::vec3 pp = player_.state().pos;
            const glm::vec2 uv = mapWorldToUVClamped(pp.x, pp.y);
            const ImVec2 ppos(imgPos.x + uv.x * mapSize, imgPos.y + uv.y * mapSize);
            glm::vec2 sdir = mapPlayerArrowScreenDir(camYaw_);
            mdl->AddCircleFilled(ppos, 5.0f, IM_COL32(255, 224, 130, 255));
            mdl->AddLine(ppos, ImVec2(ppos.x + sdir.x * 16.0f, ppos.y + sdir.y * 16.0f), IM_COL32(255, 224, 130, 255), 2.5f);
        } else {
            ImGui::TextWrapped("地图底图未加载（资源/界面/map_outdoor.png）。");
        }
        ImGui::TextUnformatted("适配 / 放大 1.5x / 放大 2x：");
        if (ImGui::Button("适配")) handbook_.mapZoomLevel = 0;
        ImGui::SameLine();
        if (ImGui::Button("1.5x")) handbook_.mapZoomLevel = 1;
        ImGui::SameLine();
        if (ImGui::Button("2x")) handbook_.mapZoomLevel = 2;
        ImGui::Separator();
        struct LandmarkRow { const char* name; const char* lm; const char* orb; int bld; };
        static const LandmarkRow kRows[6] = {
            {"风语哨垒（风之宝珠）", "windwatch", "wind", 0},
            {"潮闸堡（水之宝珠）", "tidegate", "water", 1},
            {"余烬岗（火之宝珠）", "emberhold", "fire", 2},
            {"风车磨坊", "windmill", nullptr, 0},
            {"水车磨坊", "watermill", nullptr, 1},
            {"烽火塔", "beacon", nullptr, 2},
        };
        for (const LandmarkRow& r : kRows) {
            const char* st = nullptr;
            if (r.orb) {
                if (save_.orbs.count(r.orb) > 0) st = "[已取宝珠]";
                else st = "[未取宝珠]";
                if (!corrupt_[r.bld]) st = "[已净化]";
            } else {
                st = clean_[r.bld] ? "[已解放]" : "[待解放]";
            }
            ImGui::BulletText("%s  %s", r.name, st);
        }
        ImGui::TextDisabled("地图仅作导航与标记，不提供快速旅行；按 F 骑帚或步行前往。");
        ImGui::EndChild();
    } else if (handbook_.tab == HandbookTab::Spells) {
        ImGui::BeginChild("##spell_scroll", ImVec2(0, 0), ImGuiChildFlags_None);
        ImGui::SeparatorText("元素法术场（右键按住 1 秒蓄力，松开在落点召唤，持续 5 秒，独立冷却 4 秒）");
        for (int i = 0; i < 3; ++i) {
            const Element el = static_cast<Element>(i);
            const SpellDef* sp = magicData_.findSpell(elementName(el));
            const char* nm = i == 0 ? "风之龙卷" : (i == 1 ? "雨云暴雨" : "火风暴");
            if (sp && hasOrb(elementName(el)))
                ImGui::BulletText("%s：每秒 %.1f 伤害，半径 %.1f m，高 %.1f m，射程 %.0f m", nm,
                                  sp->charged.damagePerSecond, sp->charged.fieldRadius, sp->charged.fieldHeight,
                                  sp->charged.range);
            else
                ImGui::BulletText("%s：尚未取得对应宝珠", nm);
        }
        ImGui::SeparatorText("元素融合");
        const bool fd = save_.flags.count("codex:fusion_firenado") > 0;
        const bool stm = save_.flags.count("codex:fusion_steam") > 0;
        ImGui::BulletText("炎旋（风 + 火）：%s", fd ? "已发现 — 火弹进入风场或火场重叠风场，风场化作 2.2/s 燃烧炎旋。"
                                                 : "未发现 — 龙卷似乎还能吞下别的元素。");
        ImGui::BulletText("蒸汽爆（水 + 火）：%s", stm ? "已发现 — 火水相撞生成 4m 蒸汽爆（2.0 伤害）并留下遮蔽普通怪的云雾 4 秒。"
                                                   : "未发现 — 柔和的雨云遇见火会怎样？");
        ImGui::SeparatorText("法术书");
        bool cl[3] = {clean_[0], clean_[1], clean_[2]};
        const auto pages = buildSpellbookPages(cl);
        for (const SpellbookPage& pg : pages) {
            ImGui::PushID(pg.key.c_str());
            if (title) ImGui::PushFont(title);
            ImGui::TextUnformatted(pg.title.c_str());
            if (title) ImGui::PopFont();
            if (pg.unlocked) ImGui::TextWrapped("%s", pg.body.c_str());
            else ImGui::TextDisabled("（解放对应建筑后浮现此页）");
            ImGui::Separator();
            ImGui::PopID();
        }
        ImGui::EndChild();
    } else {
        // 日记页
        const auto items = buildDiaryItems(allDiaryKeys(), [&]() {
            std::vector<std::string> v;
            // 标题用正文首句截断
            for (const std::string& k : allDiaryKeys()) {
                std::string body = texts_.get(k);
                const size_t cut = body.find_first_of("—：:，。");
                std::string t = body.substr(0, cut == std::string::npos ? 16 : std::min<size_t>(cut + 1, 22));
                v.push_back(t.empty() ? std::string("日记") : t);
            }
            return v;
        }(), [&]() {
            std::vector<std::string> v;
            for (const std::string& k : allDiaryKeys()) v.push_back(texts_.get(k));
            return v;
        }(), save_.diaries);
        handbook_.selectDiary(handbook_.selectedDiaryIndex, static_cast<int>(items.size()));
        ImGui::BeginChild("##diary_list", ImVec2(260.0f, 0), ImGuiChildFlags_Borders);
        int idx = 0;
        for (const DiaryListItem& it : items) {
            ImGui::PushID(idx);
            if (!it.selectable) ImGui::BeginDisabled();
            if (ImGui::Selectable((it.title + "（未收集）").c_str(), handbook_.selectedDiaryIndex == idx) && it.selectable)
                handbook_.selectedDiaryIndex = idx;
            if (!it.selectable) ImGui::EndDisabled();
            ImGui::PopID();
            ++idx;
        }
        ImGui::EndChild();
        ImGui::SameLine();
        ImGui::BeginChild("##diary_body", ImVec2(0, 0), ImGuiChildFlags_Borders);
        if (handbook_.selectedDiaryIndex >= 0 &&
            handbook_.selectedDiaryIndex < static_cast<int>(items.size()) &&
            items[static_cast<size_t>(handbook_.selectedDiaryIndex)].selectable) {
            const DiaryListItem& sel = items[static_cast<size_t>(handbook_.selectedDiaryIndex)];
            if (title) ImGui::PushFont(title);
            ImGui::TextUnformatted(sel.title.c_str());
            if (title) ImGui::PopFont();
            ImGui::Separator();
            ImGui::TextWrapped("%s", sel.body.c_str());
        } else {
            ImGui::TextDisabled("选一篇已收集的日记阅读（共 %d 篇，已收集 %d 篇）。", static_cast<int>(items.size()),
                                static_cast<int>(save_.diaries.size()));
        }
        ImGui::EndChild();
    }

    ImGui::End();
    ImGui::PopStyleVar(2);
    ImGui::PopStyleColor(5);
    if (body) ImGui::PopFont();
}

std::vector<std::string> GameSession::allDiaryKeys() const
{
    std::vector<std::string> keys;
    std::unordered_set<std::string> seen;
    auto add = [&](const std::string& k) {
        if (!k.empty() && texts_.has(k) && seen.insert(k).second) keys.push_back(k);
    };
    // 以交互定义顺序为主，再补遗落于存档里的补充日记（tk_diary_* 等）。
    for (const InteractionDef& in : puzzleData_.interactions()) add(in.diaryKey);
    for (const PuzzleDef& p : puzzleData_.puzzles())
        for (const PuzzleEffectDef& e : p.effects)
            if (e.op == "diary") add(e.target);
    for (const TkSocketDef& s : tkSocketDefs_) add(s.journalKey);
    for (const std::string& k : save_.diaryOrder) add(k);
    for (const std::string& k : save_.diaries) add(k);
    return keys;
}

// ===========================================================================
// 元素法术场与融合
// ===========================================================================

glm::vec3 GameSession::computeFieldLandingPoint(Element el, const glm::vec3& handOrigin,
                                                const glm::vec3& aimDir, const glm::vec3& camEye,
                                                bool& outInvalid, float& outRange)
{
    outInvalid = false;
    const int ei = static_cast<int>(el);
    outRange = fieldCfg_.elements[ei].range;
    // 相机射线最近交点
    float tHit = 30.0f;
    RayHit rh;
    if (collision_.segmentHit(camEye, camEye + aimDir * 60.0f, rh) && rh.t > 0.05f) tHit = std::min(tHit, rh.t);
    if (activeSceneGroup_ == 0) {
        float tt = 0.0f;
        if (terrain_.raycast(camEye, aimDir, 60.0f, tt) && tt > 0.05f) tHit = std::min(tHit, tt);
    }
    const glm::vec3 surface = camEye + aimDir * tHit;
    auto groundZ = [this](float x, float y, float refZ) -> float {
        if (activeSceneGroup_ == 0) return terrain_.heightAt(x, y);
        float sup = refZ;
        glm::vec3 n;
        if (collision_.groundAt(x, y, refZ - 3.0f, refZ + 3.0f, sup, n)) return sup;
        return refZ;
    };
    auto overlaps = [this](const glm::vec3& p, float r) -> bool {
        return collision_.overlapSphere(p + glm::vec3(0.0f, 0.0f, 0.6f), r);
    };
    glm::vec3 landing = resolveFieldLanding(handOrigin, surface, outRange, groundZ, overlaps);
    if (collision_.overlapSphere(landing + glm::vec3(0.0f, 0.0f, 0.6f), 0.5f)) outInvalid = true;
    return landing;
}

void GameSession::updateFieldPreview(const glm::vec3& handOrigin, const glm::vec3& aimDir,
                                     const glm::vec3& camEye)
{
    const Element el = combat_.snapshot().player.element;
    bool invalid = false;
    float range = 0.0f;
    fieldPreviewCenter_ = computeFieldLandingPoint(el, handOrigin, aimDir, camEye, invalid, range);
    fieldPreviewValid_ = !invalid;
    fieldPreviewHasTarget_ = false;
    const int ei = static_cast<int>(el);
    const float rad = fieldCfg_.elements[ei].radius;
    for (const ReactionTarget& t : combat_.targets()) {
        if (!t.continuous) continue;
        if (glm::length(h2(t.center, fieldPreviewCenter_)) <= rad + 0.5f) { fieldPreviewHasTarget_ = true; break; }
    }
    if (!fieldPreviewHasTarget_) {
        for (int i = 0; i < combat_.actors().count(); ++i) {
            if (!combat_.actors().alive(i) || combat_.actors().dormant(i)) continue;
            if (glm::length(h2(combat_.actors().spawn(i).pos, fieldPreviewCenter_)) <= rad + 0.5f) {
                fieldPreviewHasTarget_ = true;
                break;
            }
        }
    }
}

void GameSession::applyFusionCodex(bool firenado)
{
    const char* flag = firenado ? "codex:fusion_firenado" : "codex:fusion_steam";
    if (save_.flags.insert(flag).second) {
        showToast(texts_.get(firenado ? "toast.fusion_firenado" : "toast.fusion_steam"), 3.0f, 1);
        audio_.play(Sfx::LevelUpChime, 0.9f, 1.0f);
        std::string werr;
        saveNow(werr);
    }
}

void GameSession::applyFusionBursts(const std::vector<FieldTickResult::Burst>& bursts)
{
    for (const FieldTickResult::Burst& b : bursts) {
        if (b.steam) {
            vfx_.steamBurst(b.pos + glm::vec3(0.0f, 0.0f, 0.9f), 1.6f);
            vfx_.ring(b.pos, 0.4f, b.radius, 0.5f, glm::vec4(0.85f, 0.93f, 1.0f, 0.8f));
            audio_.play(Sfx::SteamSizzle, 0.9f, 1.0f);
            applyFusionCodex(false);
        } else {
            vfx_.burst(b.pos + glm::vec3(0.0f, 0.0f, 0.9f), glm::vec4(1.3f, 0.55f, 0.16f, 0.95f), 18, 3.4f,
                       0.34f, VfxTex::Flame, 0.8f);
            vfx_.ring(b.pos, 0.4f, b.radius, 0.45f, glm::vec4(1.2f, 0.48f, 0.14f, 0.8f));
            audio_.play(Sfx::ExplosionSmall, 0.8f, 1.1f);
            applyFusionCodex(true);
        }
        // 范围伤害（普通敌人走护盾/窗口伤害门；Shade hitsMode 不吃伤害）
        const glm::vec3 center = b.pos + glm::vec3(0.0f, 0.0f, 0.8f);
        for (int i = 0; i < combat_.actors().count(); ++i) {
            if (!combat_.actors().alive(i) || combat_.actors().dormant(i)) continue;
            const glm::vec3 epos = combat_.actors().spawn(i).pos + glm::vec3(0.0f, 0.0f, 0.8f);
            if (glm::distance(epos, center) > b.radius) continue;
            RayHit lh;
            if (!collision_.empty() && collision_.segmentHit(center, epos, lh) &&
                lh.t + 0.25f < glm::distance(center, epos))
                continue;
            combat_.applyExternalEnemyDamage(i, b.steam ? Element::Water : Element::Fire, CastTier::Charged,
                                             b.damage, b.steam ? "wet" : "burn", 0.0f, 0.0f, 0.1f);
        }
    }
}

void GameSession::applyFieldTickOutput(const FieldTickResult& res)
{
    // 1) 反应请求（持续目标 / 灯座绑定）
    for (const FieldReactionRequest& req : res.reactions) {
        if (req.lampBound) {
            boss_.onLampFieldProgress(req.lampIndex, req.element, req.dt);
            applyBossEvents();
            continue;
        }
        const ReactionTarget* rt = nullptr;
        for (const ReactionTarget& t : combat_.targets())
            if (t.id == req.targetId) { rt = &t; break; }
        if (!rt) continue;
        const ReactionDef* rd = magicData_.findReaction(rt->reaction);
        if (!rd) continue;
        ReactionEvent ev;
        ev.targetId = rt->id;
        ev.reactionId = rt->reaction;
        ev.action = rd->action(req.element, CastTier::Charged);
        ev.part = rt->part;
        ev.element = req.element;
        ev.tier = CastTier::Charged;
        handleReactionEvent(ev);
    }
    // 2) 敌人持续效果
    for (const FieldEnemyEffect& fe : res.enemyEffects) {
        const bool firenadoLike = (fe.element == Element::Fire && fe.applyBurn);
        const std::string status = fe.applyBurn ? "burn" : (fe.applyWet ? "wet" : (fe.element == Element::Wind ? "wind_stagger" : ""));
        // 场 tick 对 Shade 不刷命中次数；对普通敌人施加伤害与状态
        combat_.applyExternalEnemyDamage(fe.enemyIndex, fe.element, CastTier::Charged, fe.damage, status,
                                         fe.pushX, fe.pushY, 0.1f);
        if (boss_.configured() && fe.enemyIndex == boss_.actorIndex()) {
            // §8.2/8.4 风场打断吸灯与元素命中回调
            if (fe.element == Element::Wind) boss_.onBossElementalHit(Element::Wind, CastTier::Charged, 0.1f);
            else boss_.onBossElementalHit(fe.element, CastTier::Charged, 0.0f);
        }
        (void)firenadoLike;
    }
    // 3) 蒸汽云雾视线用于后续 AI 查询（无需在此处理）
    applyBossEvents();
}

void GameSession::releaseFieldAtAim(Element el, const glm::vec3& handOrigin, const glm::vec3& aimDir,
                                    const glm::vec3& camEye)
{
    bool invalid = false;
    float range = 0.0f;
    const glm::vec3 center = computeFieldLandingPoint(el, handOrigin, aimDir, camEye, invalid, range);
    const int ei = static_cast<int>(el);
    const size_t cloudsBefore = fieldSys_.steamClouds().size();
    const int fnBefore = fieldSys_.firenadoComboCount();
    const int steamBefore = fieldSys_.steamComboCount();
    const int newId = fieldSys_.spawnField(el, center);
    // 新场间的融合（新火场与水场重叠 / 新火场与风场重叠）
    if (fieldSys_.steamComboCount() > steamBefore && fieldSys_.steamClouds().size() > cloudsBefore) {
        const SteamCloud& c = fieldSys_.steamClouds().back();
        std::vector<FieldTickResult::Burst> b;
        FieldTickResult::Burst burst;
        burst.pos = c.center;
        burst.radius = c.radius;
        burst.damage = fieldCfg_.steamDamage;
        burst.steam = true;
        b.push_back(burst);
        applyFusionBursts(b);
    } else if (fieldSys_.firenadoComboCount() > fnBefore) {
        std::vector<FieldTickResult::Burst> b;
        FieldTickResult::Burst burst;
        burst.pos = center;
        burst.radius = fieldCfg_.firenadoBurstRadius;
        burst.damage = fieldCfg_.firenadoBurstDamage;
        burst.steam = false;
        b.push_back(burst);
        applyFusionBursts(b);
    }
    // 释放瞬间对离散目标（风铃 / 阀门 / 火盆等）做一次精准直瞄
    if (newId != 0 || true) {
        std::vector<FieldTargetInfo> infos;
        for (const ReactionTarget& t : combat_.targets()) {
            FieldTargetInfo info;
            info.id = t.id;
            info.reactionId = t.reaction;
            info.part = t.part;
            info.center = t.center;
            info.halfExtents = t.halfExtents;
            info.continuous = t.continuous;
            info.ashLamp = (t.id.rfind("S3_lamp_", 0) == 0);
            if (info.ashLamp) {
                info.lampIndex = std::max(0, std::atoi(t.id.c_str() + 8) - 1);
            }
            infos.push_back(info);
        }
        FieldDirectAimQuery aim;
        aim.rayOrigin = camEye;
        aim.rayDir = aimDir;
        FieldTickResult direct;
        const glm::vec3 losEye = camEye;
        const auto losClear = [this, &infos, losEye](int idx) -> bool {
            if (idx < 0 || idx >= static_cast<int>(infos.size())) return true;
            const glm::vec3 a = losEye;
            const glm::vec3 b = infos[static_cast<size_t>(idx)].center;
            RayHit lh;
            return !(collision_.segmentHit(a, b, lh) && lh.t + 0.3f < glm::length(b - a));
        };
        if (fieldSys_.applyDirectAimOnRelease(el, aim, range, infos, losClear, direct)) {
            applyFieldTickOutput(direct);
            // 命中光圈
            if (!direct.reactions.empty()) {
                for (const ReactionTarget& t : combat_.targets()) {
                    if (t.id == direct.reactions.front().targetId) {
                        vfx_.ring(t.center, 0.25f, 1.1f, 0.4f, VfxSystem::elementColor(el, 0.9f));
                        break;
                    }
                }
            }
        }
    }
    // 表现与音效
    const glm::vec3 ec = expElementColor(el);
    vfx_.ring(center, 0.3f, fieldCfg_.elements[ei].radius, 0.5f, glm::vec4(ec.x, ec.y, ec.z, 0.85f));
    vfx_.burst(center + glm::vec3(0.0f, 0.0f, 0.5f), glm::vec4(ec.x, ec.y, ec.z, 0.9f), 12, 2.6f, 0.3f,
               el == Element::Fire ? VfxTex::Flame : (el == Element::Water ? VfxTex::Drop : VfxTex::Leaf), 0.7f);
    audio_.play(el == Element::Fire ? Sfx::CastFire : (el == Element::Water ? Sfx::CastWater : Sfx::CastWind), 0.85f, 0.9f);
    // 冷却从释放时刻起算（独立三元素）
    combat_.startChargedCooldown(el, fieldCfg_.elements[ei].cooldown);
    ImGui::GetIO().MouseWheel = 0.0f;
}

void GameSession::tickFieldChargeAndFields(float dt, const glm::vec3& handOrigin, const glm::vec3& aimDir,
                                           const glm::vec3& camEye)
{
    const PlayerCombatState& pcs = combat_.snapshot().player;

    // ---- 右键蓄力状态机（场模式） ----
    if (dt > 0.0f) {
        const Element el = pcs.element;
        const int ei = static_cast<int>(el);
        const bool hasOrbForEl = hasOrb(elementName(el));
        const bool onGround = player_.state().grounded;
        const bool canBegin = !pcs.dead && hasOrbForEl && combat_.chargedCooldownRemaining(el) <= 1.0e-4f &&
                              onGround && broom_.state() == BroomState::Dismounted && !pcs.dodging;
        // 基础前摇期间按下 RMB 缓冲 0.25s（保持左键前摇结束当 tick 自动起蓄力）
        if (input_.pressed(Action::ChargedMagic) && combat_.magicGesturePending() && !fieldCharge_.bufferedPress())
            fieldCharge_.setBufferedPress(true);
        bool cancelRequested = input_.pressed(Action::Dodge);
        if (paused_ || titleMenu_ || storyActive_ || dialogueOpen_ || diaryOpen_ || handbook_.open)
            cancelRequested = true;
        Element outEl = el;
        const bool rbPressed = input_.pressed(Action::ChargedMagic);
        const bool rbReleased = input_.released(Action::ChargedMagic);
        const bool rbHeld = input_.held(Action::ChargedMagic);
        const FieldChargeEvent evc = fieldCharge_.tick(dt, el, rbPressed, rbReleased, rbHeld, canBegin,
                                                       cancelRequested, outEl);
        if (evc == FieldChargeEvent::Released || evc == FieldChargeEvent::AutoReleased) {
            releaseFieldAtAim(outEl, handOrigin, aimDir, camEye);
        }
        if (rbHeld && !canBegin && !hasOrbForEl && fieldCharge_.phase() == FieldChargePhase::Idle) {
            // 无宝珠提示由既有 update() 中的 toast 分支负责；此处不重复
        }
        if (broom_.state() == BroomState::Riding && rbPressed && broomRmbHintCd_ <= 0.0f) {
            showToast(texts_.has("toast.broom_rmb") ? texts_.get("toast.broom_rmb") : std::string("骑帚时无法引导元素场，按 F 落地施法"), 2.2f, 1);
            broomRmbHintCd_ = 3.0f;
        }
    }

    // ---- 预告落点环（蓄力超过 0.4s 显示） ----
    if (fieldCharge_.phase() != FieldChargePhase::Idle && fieldCharge_.heldTime() >= 0.4f) {
        updateFieldPreview(handOrigin, aimDir, camEye);
    }

    // ---- 场推进 ----
    std::vector<FieldTargetInfo> targets;
    targets.reserve(combat_.targets().size());
    for (const ReactionTarget& t : combat_.targets()) {
        FieldTargetInfo info;
        info.id = t.id;
        info.reactionId = t.reaction;
        info.part = t.part;
        info.center = t.center;
        info.halfExtents = t.halfExtents;
        info.continuous = t.continuous;
        info.ashLamp = (t.id.rfind("S3_lamp_", 0) == 0);
        if (info.ashLamp) info.lampIndex = std::max(0, std::atoi(t.id.c_str() + 8) - 1);
        targets.push_back(info);
    }
    std::vector<FieldEnemyInfo> enemies;
    for (int i = 0; i < combat_.actors().count(); ++i) {
        FieldEnemyInfo fe;
        fe.index = i;
        fe.pos = combat_.actors().spawn(i).pos;
        fe.centerZOffset = 0.85f;
        const EnemyDef* def = combat_.actors().def(i);
        fe.radius = def ? def->radius : 0.5f;
        fe.boss = def && def->boss.defined;
        fe.shade = def && def->hitsMode;
        fe.alive = combat_.actors().alive(i) && !combat_.actors().dormant(i) && !combat_.actors().invulnerable(i);
        if (fe.alive) enemies.push_back(fe);
    }
    const auto los = [this](int targetIndex, const glm::vec3& from, const glm::vec3& to) -> bool {
        (void)targetIndex;
        if (collision_.empty()) return true;
        RayHit lh;
        if (collision_.segmentHit(from, to, lh) && lh.t + 0.35f < glm::length(to - from)) return false;
        return true;
    };
    const FieldTickResult res = fieldSys_.tick(dt, targets, enemies, los);
    applyFieldTickOutput(res);

    // spawnField 融合生成的新云（处理 tick 之前已有云数比较）
    if (fieldSys_.steamClouds().size() > lastCloudCountSeen_) lastCloudCountSeen_ = fieldSys_.steamClouds().size();
    lastSteamComboSeen_ = fieldSys_.steamComboCount();

    // ---- 基础弹体与场重叠融合（§5.5 炎旋 / 蒸汽爆） ----
    if (dt > 0.0f) {
        const auto projs = combat_.snapshot().projectiles;
        std::vector<int> consumed;
        for (int pi = 0; pi < static_cast<int>(projs.size()); ++pi) {
            const Projectile& p = projs[static_cast<size_t>(pi)];
            std::vector<FieldTickResult::Burst> bursts;
            const int r = fieldSys_.onBasicProjectileOverlap(p.element, p.pos, p.radius, bursts);
            if (r == 0) continue;
            applyFusionBursts(bursts);
            if (r == 2) consumed.push_back(pi);
        }
        if (!consumed.empty()) combat_.removeProjectilesByIndices(consumed);
    }

    // ---- 场与世界系统互动（0.2s 节流） ----
    if (dt > 0.0f) {
        fieldWorldInteractTimer_ += dt;
        if (fieldWorldInteractTimer_ >= 0.2f) {
            processFieldWorldInteractions(fieldWorldInteractTimer_);
            fieldWorldInteractTimer_ = 0.0f;
        }
    }

    // ---- 风场给 Boss 传风场中心（用于吹偏冲刺）与敌弹偏转 ----
    {
        std::vector<glm::vec3> centers;
        float radius = 3.0f;
        for (const ElementField& f : fieldSys_.fields()) {
            if (f.baseElement == Element::Wind) {
                centers.push_back(f.center);
                radius = std::max(radius, f.radius);
            }
        }
        if (boss_.configured()) boss_.setWindFieldInfluence(centers, radius);
        for (const ElementField& f : fieldSys_.fields()) {
            if (f.baseElement == Element::Wind)
                ai_.enemyProjectiles().deflectByWindField(f.center, f.radius, 2.5f, dt);
        }
    }
    if (broomRmbHintCd_ > 0.0f) broomRmbHintCd_ = std::max(0.0f, broomRmbHintCd_ - dt);
}

void GameSession::processFieldWorldInteractions(float dt)
{
    if (fieldSys_.fields().empty()) return;
    for (const ElementField& f : fieldSys_.fields()) {
        if (f.baseElement == Element::Water) {
            surfaceZones_.applyElementToZones(1, true, f.center, f.radius, dt);
            beaconFireGrid_.applyWater(f.center, f.radius + 0.6f);
            outdoorFireGrid_.applyWater(f.center, f.radius + 0.6f);
            for (int k = 0; k < combat_.ignitables().count(); ++k) {
                const IgnitableDef* ig = combat_.ignitables().def(k);
                if (!ig) continue;
                if (glm::length(h2(ig->position, f.center)) <= f.radius + ig->radius) {
                    combat_.ignitables().applyHit(k, Element::Water, ignitableData_);
                }
            }
            // 雨云使场地保持湿润：降低周围燃烧地面
        } else if (f.baseElement == Element::Fire) {
            surfaceZones_.applyElementToZones(2, true, f.center, f.radius, dt);
            for (int k = 0; k < combat_.ignitables().count(); ++k) {
                const IgnitableDef* ig = combat_.ignitables().def(k);
                if (!ig) continue;
                if (glm::length(h2(ig->position, f.center)) <= f.radius + ig->radius) {
                    combat_.ignitables().applyHit(k, Element::Fire, ignitableData_);
                }
            }
        } else if (f.baseElement == Element::Wind) {
            // 吹散黯蚀雾（写 flag），并补一阵局部风
            windField_.addWindGust(f.center, glm::vec2(0.94f, 0.34f), f.radius, 0.6f);
            for (const CorruptFogZone& z : corruptFog_.zones()) {
                if (z.sceneGroup != activeSceneGroup_ || z.dispelled) continue;
                if (glm::length(h2(z.center, f.center)) <= z.radius + f.radius) {
                    corruptFog_.setDispelledInstant(z.id);
                    if (save_.flags.insert("fog:" + z.id).second) {
                        std::string werr;
                        saveNow(werr);
                        vfx_.ring(z.center, 0.2f, 2.5f, 0.5f, glm::vec4(0.55f, 0.85f, 1.0f, 0.8f));
                        showToast(texts_.get("toast.fog_dispelled"), 2.0f, 1);
                    }
                }
            }
        }
    }
}

// ===========================================================================
// 敌方投射物
// ===========================================================================

void GameSession::tickEnemyProjectiles(float dt)
{
    if (!(dt > 0.0f)) return;
    EnemyProjWorldQuery wq;
    wq.hitWorld = [this](const glm::vec3& a, const glm::vec3& b, glm::vec3& out) -> bool {
        const glm::vec3 d = b - a;
        const float len = glm::length(d);
        if (len < 1.0e-5f) return false;
        const glm::vec3 dn = d / len;
        float best = len + 1.0f;
        RayHit rh;
        if (!collision_.empty() && collision_.segmentHit(a, b, rh) && rh.t > 0.02f) best = std::min(best, rh.t);
        if (activeSceneGroup_ == 0) {
            float tt = 0.0f;
            if (terrain_.raycast(a, dn, len, tt) && tt > 0.02f) best = std::min(best, tt);
        }
        if (best > len) return false;
        out = a + dn * best;
        return true;
    };
    std::vector<EnemyProjPlayerShotView> shots;
    const auto projs = combat_.snapshot().projectiles;
    for (int i = 0; i < static_cast<int>(projs.size()); ++i) {
        const Projectile& p = projs[static_cast<size_t>(i)];
        EnemyProjPlayerShotView v;
        v.index = i;
        const glm::vec3 back = p.pos - p.dir * (p.speed * dt);
        v.prevPos = back;
        v.pos = p.pos;
        v.radius = p.radius;
        v.active = true;
        shots.push_back(v);
    }
    const PlayerCombatState& pcs = combat_.snapshot().player;
    const bool playerInvuln = pcs.dead || pcs.invulnerable > 0.0f || combat_.dodgeInvulnerable();
    const glm::vec3 feet = player_.state().pos;
    const EnemyProjTickOut out = ai_.enemyProjectiles().tick(
        dt, feet, 0.4f, 1.7f, playerInvuln, wq, shots);
    if (!out.cancelledPlayerShots.empty()) {
        combat_.removeProjectilesByIndices(out.cancelledPlayerShots);
        for (const glm::vec3& c : out.cancelPoints) {
            vfx_.steamBurst(c, 0.55f);
            audio_.play(Sfx::Steam, 0.5f, 1.2f);
        }
    }
    for (const glm::vec3& c : out.impactPoints) {
        vfx_.splashBurst(c, 0.5f);
        audio_.play(Sfx::Splash1, 0.45f, 1.0f);
    }
    for (const EnemyProjPlayerHit& h : out.playerHits) {
        if (combat_.tryEnemyHitPlayer(static_cast<float>(h.damageHalf), h.dir, 0.0f)) {
            if (h.wetSlowDuration > 0.0f) combat_.applyPlayerWetSlow(h.wetSlowDuration, h.wetSlowMul);
            vfx_.splashBurst(h.pos, 0.65f);
            vfx_.addShake(0.08f, 0.22f);
            audio_.play(Sfx::Splash2, 0.7f, 1.0f);
        }
    }
}

// ===========================================================================
// 骑帚
// ===========================================================================

void GameSession::tickBroomRuntime(float dt, const glm::vec2& worldMove)
{
    if (dt <= 0.0f) return;
    const bool contextAllowed = (activeSceneGroup_ == 0) && !titleMenu_ && !endingSummary_ &&
                                !storyActive_ && !dialogueOpen_ && !diaryOpen_ && !paused_ &&
                                !cinematic_.active() && !fade_.active() && !combat_.snapshot().player.dead &&
                                !handbook_.open && !tk_.enabled() && !openingStagePending_;
    BroomInput bi;
    bi.moveWorld = worldMove;
    bi.ascendHeld = input_.held(Action::Jump);
    bi.descendHeld = input_.held(Action::Descend);
    bi.boostHeld = input_.held(Action::Sprint);
    bi.summonPressed = input_.pressed(Action::Broom);
    bi.interactPressed = input_.pressed(Action::Interact);

    bool bossZone = false;
    if (boss_.configured() && !boss_.defeated() && boss_.guardian()) {
        // Boss 触发圈缓冲：以 Boss 位置约 9m 圈作为强敌气息区（进入自动收帚）
        const glm::vec3 target = boss_.home();
        if (glm::length(h2(broom_.pos(), target)) < 9.5f) bossZone = true;
    }

    BroomWorldQuery wq;
    wq.terrainHeight = [this](float x, float y) { return terrain_.heightAt(x, y); };
    wq.sweepObstacles = [this](const glm::vec3& a, const glm::vec3& b, float radius, glm::vec3& outPos,
                               glm::vec3& outNormal) -> bool {
        if (collision_.empty()) return false;
        const int kSamples = 8;
        for (int i = 1; i <= kSamples; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(kSamples);
            const glm::vec3 p = a + (b - a) * t + glm::vec3(0.0f, 0.0f, 0.8f);
            if (collision_.overlapSphere(p, radius)) {
                const float safeT = static_cast<float>(i - 1) / static_cast<float>(kSamples);
                outPos = a + (b - a) * safeT;
                glm::vec3 n = a - b;
                n.z = 0.0f;
                outNormal = glm::length(n) > 1.0e-4f ? glm::normalize(n) : glm::vec3(0.0f, 1.0f, 0.0f);
                return true;
            }
        }
        // 与地形净空一并由 BroomRuntime 处理；不会穿透静态COL。
        return false;
    };
    wq.hazardousBelow = [](const glm::vec3& p) -> bool { return p.z < -6.0f; };

    const BroomTickResult br = broom_.tick(dt, bi, wq, contextAllowed, bossZone);
    if (br.boundaryPushed && broomBoundaryHintCd_ <= 0.0f) {
        showToast(texts_.has("toast.broom_bound") ? texts_.get("toast.broom_bound") : std::string("前方山谷风切太强，飞不过去"), 2.0f, 1);
        broomBoundaryHintCd_ = 4.0f;
    }
    if (br.ceilingReached && broomHighHintCd_ <= 0.0f) {
        showToast(texts_.has("toast.broom_ceiling") ? texts_.get("toast.broom_ceiling") : std::string("此处风压太高，不宜再升"), 2.0f, 1);
        broomHighHintCd_ = 4.0f;
    }
    if (br.autoLandByBoss) {
        showToast(texts_.has("toast.broom_boss_land") ? texts_.get("toast.broom_boss_land") : std::string("前方强敌气息，自动收帚"), 2.0f, 1);
    }
    if (broomBoundaryHintCd_ > 0.0f) broomBoundaryHintCd_ = std::max(0.0f, broomBoundaryHintCd_ - dt);
    if (broomHighHintCd_ > 0.0f) broomHighHintCd_ = std::max(0.0f, broomHighHintCd_ - dt);

    // F 键地面唤帚（上下文允许且未在骑帚）
    if (bi.summonPressed && broom_.state() == BroomState::Dismounted && contextAllowed && !bossZone) {
        if (tk_.enabled()) {
            showToast(texts_.has("toast.tk_need_off") ? texts_.get("toast.tk_need_off") : std::string("请先按 G 收起牵星线再唤出骑帚"), 2.0f, 1);
        } else if (activeSceneGroup_ == 0) {
            broom_.requestMount(player_.state().pos);
            audio_.play(Sfx::Whoosh1, 0.7f, 1.1f);
        }
    } else if (bi.summonPressed && broom_.state() == BroomState::Dismounted && activeSceneGroup_ != 0) {
        showToast(std::string("只能在村庄外景唤出骑帚"), 2.0f, 1);
    }

    // 骑帚期间由 Broom 接管角色位置（主循环不再走 ground player step）
    if (broom_.ridingOrTransitioning()) {
        const glm::vec3 bp = broom_.pos();
        player_.state().pos = bp;
        player_.state().vel = broom_.velocity();
        player_.state().yaw = broom_.yaw();
        player_.state().grounded = false;
        player_.state().speed = broom_.horizontalSpeed();
        if (br.landedOnGround) {
            const glm::vec3 p = broom_.pos();
            player_.resetAt(p, terrain_.heightAt(p.x, p.y), broom_.yaw());
        }
    }
}

// ===========================================================================
// 牵星线
// ===========================================================================

glm::vec3 GameSession::resolvePlayerAgainstTkCrates(glm::vec3 pos) const
{
    std::vector<TkCylinderObstacle> obs;
    tk_.collectPlayerObstacles(obs);
    for (const TkCylinderObstacle& o : obs) {
        const float dx = pos.x - o.center.x, dy = pos.y - o.center.y;
        const float d = std::sqrt(dx * dx + dy * dy);
        const float minD = o.radius + 0.4f;
        if (d < minD && pos.z < o.center.z + o.halfHeight * 2.0f && pos.z + 1.7f > o.center.z) {
            const float push = minD - d;
            if (d > 1.0e-4f) { pos.x += dx / d * push; pos.y += dy / d * push; }
            else { pos.x += minD; }
        }
    }
    return pos;
}

void GameSession::tickTelekinesisRuntime(float dt)
{
    if (dt <= 0.0f) return;
    TkInput ti;
    ti.toggleModePressed = input_.pressed(Action::Telekinesis);
    if (ti.toggleModePressed && !tk_.enabled() && broom_.ridingOrTransitioning()) {
        showToast(std::string("骑帚时不能用牵星线，先按 F 落地"), 2.0f, 1);
        ti.toggleModePressed = false;
    }
    if (ti.toggleModePressed) audio_.play(tk_.enabled() ? Sfx::UiClose : Sfx::UiOpen, 0.6f);
    ti.cancelModePressed = false;   // Esc 由会话栈处理：有握物先放稳，再关模式
    ti.grabOrDropPressed = tk_.enabled() && input_.pressed(Action::BasicMagic);
    ti.cancelGrabPressed = tk_.enabled() && input_.pressed(Action::ChargedMagic);
    ti.jumpPressed = tk_.enabled() && input_.pressed(Action::Jump);
    ti.wheelDelta = tk_.enabled() ? tkWheelDelta_ : 0.0f;
    tkWheelDelta_ = 0.0f;
    if (!tk_.enabled() && ti.wheelDelta != 0.0f) { /* 非模式滚轮已给镜头 */ }

    if (tk_.enabled() && input_.pressed(Action::Pause)) {
        if (!tk_.heldPropId().empty()) { /* 先放稳由 forceReleaseToSafe 完成 */ }
        tk_.forceReleaseToSafe();
        showToast(std::string("牵星线已收起"), 1.6f, 0);
    }

    const glm::vec3 feet = player_.state().pos;
    const glm::vec3 hand = feet + glm::vec3(0.0f, 0.0f, 1.25f);
    const float cpAim = std::cos(camPitch_);
    const glm::vec3 aimDir(-cpAim * std::cos(camYaw_), -cpAim * std::sin(camYaw_), -std::sin(camPitch_));
    const glm::vec3 camEye = camTarget_ + camEffDist_ * glm::vec3(cpAim * std::cos(camYaw_),
                                                                  cpAim * std::sin(camYaw_), std::sin(camPitch_));

    TkWorldQuery wq;
    wq.sweepSphere = [this](const glm::vec3& a, const glm::vec3& b, float radius, glm::vec3& outPos) -> bool {
        const glm::vec3 d = b - a;
        const float len = glm::length(d);
        if (len < 1.0e-5f) { outPos = b; return false; }
        const int steps = std::max(2, static_cast<int>(len / 0.2f));
        glm::vec3 last = a;
        for (int i = 1; i <= steps; ++i) {
            const float t = static_cast<float>(i) / static_cast<float>(steps);
            const glm::vec3 p = a + d * t;
            bool blocked = collision_.overlapSphere(p, radius);
            if (!blocked && activeSceneGroup_ == 0) {
                // 不钻入地形
                if (p.z - radius < terrain_.heightAt(p.x, p.y) - 0.05f &&
                    p.z - radius < terrain_.heightAt(last.x, last.y) - 0.05f)
                    blocked = true;
            }
            if (blocked) { outPos = last; return true; }
            last = p;
        }
        outPos = b;
        return false;
    };
    wq.supportZ = [this](float x, float y, float refZ, float& outZ) -> bool {
        if (activeSceneGroup_ == 0) { outZ = terrain_.heightAt(x, y); return true; }
        float sup = refZ;
        glm::vec3 n;
        if (collision_.groundAt(x, y, refZ - 2.5f, refZ + 2.5f, sup, n)) { outZ = sup; return true; }
        return false;
    };
    wq.invalidDropSpot = [this](const glm::vec3& bottomCenter) -> bool {
        const std::string& sc = activeScene_;
        const SceneDef* def = world_.findScene(sc);
        if (def && !def->isOutdoor()) {
            if (waterHazardContains(*def, bottomCenter, tideLevel_)) return true;
            if (def->hasKillZ && bottomCenter.z < def->killZ + 1.5f) return true;
        } else if (activeSceneGroup_ == 0) {
            if (bottomCenter.z < terrain_.heightAt(bottomCenter.x, bottomCenter.y) - 0.4f) return true;
            if (bottomCenter.z < -2.5f) return true;
        }
        // 门触发圈附近不得停留/放下
        for (const DoorDef& door : world_.findScene(world_.outdoorSceneId())->doors) {
            const Anchor* a = scene_ ? scene_->findAnchor(0, door.anchor) : nullptr;
            if (!a) continue;
            if (glm::length(h2(a->world, bottomCenter)) <= door.radius + 1.5f) return true;
        }
        const SceneDef* def2 = world_.findScene(activeScene_);
        if (def2 && !def2->isOutdoor() && !def2->exitAnchor.empty()) {
            const Anchor* ea = scene_ ? scene_->findAnchor(def2->sceneGroup, def2->exitAnchor) : nullptr;
            if (ea && glm::length(h2(ea->world, bottomCenter)) <= def2->exitRadius + 1.5f) return true;
        }
        return false;
    };
    wq.lineOfSightClear = [this](const glm::vec3& a, const glm::vec3& b) -> bool {
        RayHit rh;
        return !(collision_.segmentHit(a, b, rh) && rh.t + 0.15f < glm::length(b - a));
    };

    const TkStepEvents ev = tk_.tick(dt, ti, feet, hand, camEye, aimDir, wq);
    if (ev.grabbed) audio_.play(Sfx::WindChime, 0.6f, 1.15f);
    if (ev.dropped) audio_.play(Sfx::Whoosh2, 0.5f, 0.9f);
    if (ev.recoveredToSafe) {
        showToast(texts_.has("toast.tk_recover") ? texts_.get("toast.tk_recover") : std::string("这里放不下，木箱回到了安全位置"), 2.2f, 1);
        audio_.play(Sfx::UiCancel, 0.4f, 1.1f);
    }
    if (!ev.lockedSocketId.empty()) {
        vfx_.ring(glm::vec3(0, 0, 0), 0.2f, 1.6f, 0.5f, glm::vec4(1.0f, 0.85f, 0.45f, 0.9f));
        audio_.play(Sfx::WindChime, 0.9f, 1.0f);
        audio_.play(Sfx::UiStamp, 0.85f, 1.0f);
    }
    if (!ev.rewardFlag.empty()) {
        bool changed = false;
        if (save_.flags.insert(ev.rewardFlag).second) changed = true;
        if (!ev.journalKey.empty() && save_.diaries.insert(ev.journalKey).second) {
            save_.diaryOrder.push_back(ev.journalKey);
            changed = true;
        }
        if (changed) {
            combat_.debugSetHp(maxHpHalf_);
            audio_.play(Sfx::HealBless, 0.9f, 1.0f);
            audio_.play(Sfx::LevelUpChime, 0.8f, 1.0f);
            showToast(texts_.has("toast.tk_locked") ? texts_.get("toast.tk_locked") : std::string("牵星线共鸣完成！压板赐福使生命回满。"), 2.8f, 1);
            std::string werr;
            saveNow(werr);
        }
    }
}

// ===========================================================================
// 解放光门 / 探望 NPC / 叙事舞台 / 终章
// ===========================================================================

bool GameSession::isPurifyPortalActiveAt(glm::vec3& outPos) const
{
    if (activeSceneGroup_ == 0 || !boss_.configured() || !boss_.guardian() || !boss_.defeated()) return false;
    const int bld = boss_.def().cleanBuilding;
    if (bld < 0 || bld >= kBuildings || !clean_[bld]) return false;
    outPos = libPortalPos_ != glm::vec3(0.0f) ? libPortalPos_ : (boss_.home() + glm::vec3(3.0f, 0.0f, 0.0f));
    return true;
}

bool GameSession::isPurifyPortalActive() const
{
    glm::vec3 p;
    return isPurifyPortalActiveAt(p);
}

bool GameSession::tryUsePurifyPortal()
{
    glm::vec3 p;
    if (!isPurifyPortalActiveAt(p)) return false;
    if (glm::length(h2(player_.state().pos, p)) > 3.0f) return false;
    const DoorDef* door = world_.findDoorTo(activeScene_);
    if (!door) return false;
    const Anchor* ret = scene_ ? scene_->findAnchor(0, door->returnAnchor) : nullptr;
    if (!ret) return false;
    const glm::vec3 spawn = ret->world + door->returnOffset;
    pendingDisarmDoorId_ = door->id;
    beginTransition(world_.outdoorSceneId(), std::string(), spawn, kExpYawSouth, false);
    audio_.play(Sfx::UiConfirm, 0.7f);
    return true;
}

void GameSession::tickPurifyVisits(float dt)
{
    if (!(dt >= 0.0f)) return;
    // 1) 洁净建筑对应守护者战后：生成净化光门安全点（一次性）
    if (activeSceneGroup_ > 0 && boss_.configured() && boss_.guardian() && boss_.defeated() && scene_) {
        const int bld = boss_.def().cleanBuilding;
        if (bld >= 0 && bld < kBuildings && clean_[bld] && libPortalPos_ == glm::vec3(0.0f)) {
            const glm::vec3 base = boss_.home();
            for (int k = 0; k < 12; ++k) {
                const float ang = static_cast<float>(k) * (6.2831853f / 12.0f);
                const glm::vec3 cand(base.x + std::cos(ang) * 3.4f, base.y + std::sin(ang) * 3.4f, base.z);
                float gz = cand.z;
                glm::vec3 n;
                if (!collision_.groundAt(cand.x, cand.y, cand.z - 2.0f, cand.z + 2.0f, gz, n)) continue;
                const glm::vec3 gp(cand.x, cand.y, gz);
                if (collision_.overlapSphere(gp + glm::vec3(0.0f, 0.0f, 0.6f), 0.5f)) continue;
                libPortalPos_ = gp;
                libPortalScene_ = activeScene_;
                break;
            }
            if (libPortalPos_ == glm::vec3(0.0f)) libPortalPos_ = base;
            libPortalScene_ = activeScene_;
        }
    }
    // 2) 室外探望 NPC：建筑刚解放后对应村民到门口感谢一次
    if (activeSceneGroup_ == 0 && villageReady_ && scene_) {
        static const char* kNpcByBuilding[3] = {"miller", "wheelwright", "keeper"};
        static const char* kDoorByBuilding[3] = {"door_windmill", "door_watermill", "door_beacon"};
        for (int i = 0; i < kBuildings; ++i) {
            const std::string metFlag = "metAfterLiberation:" + std::to_string(i);
            if (!clean_[i] || save_.flags.count(metFlag) > 0) continue;
            if (npcVisitingTotal_[i] <= 0.0f) {
                // 找到对应门的外景安全落点并开始探望计时
                const DoorDef* door = nullptr;
                const SceneDef* od = world_.findScene(world_.outdoorSceneId());
                if (od) {
                    for (const DoorDef& d : od->doors)
                        if (d.id == kDoorByBuilding[i]) { door = &d; break; }
                }
                if (!door) { continue; }
                const Anchor* a = scene_->findAnchor(0, door->returnAnchor.empty() ? door->anchor : door->returnAnchor);
                if (!a) continue;
                glm::vec3 pos = a->world + glm::vec3(3.5f, -1.5f, 0.0f);
                pos.z = terrain_.heightAt(pos.x, pos.y);
                for (VillageNpcActor& npc : npcs_) {
                    if (npc.id != kNpcByBuilding[i]) continue;
                    npc.requestMoveTo(pos, 3.4f);
                    npc.snapToGoal();
                }
                npcVisitingTotal_[i] = 180.0f;
                npcVisitingTimer_[i] = 180.0f;
                activeVisitingNpcId_ = kNpcByBuilding[i];
                showToast(texts_.has("toast.visit_npc") ? texts_.get("toast.visit_npc") :
                          std::string("被解放的村民来到门口想当面向你道谢（靠近按 E 对话）"), 3.2f, 1);
            }
            if (npcVisitingTotal_[i] > 0.0f) {
                npcVisitingTimer_[i] -= dt;
                if (npcVisitingTimer_[i] <= 0.0f) {
                    // 超时自动回家并记录已见
                    save_.flags.insert(metFlag);
                    for (VillageNpcActor& npc : npcs_)
                        if (npc.id == kNpcByBuilding[i]) npc.requestMoveTo(npc.homeFoot, 2.4f);
                    npcVisitingTotal_[i] = 0.0f;
                    activeVisitingNpcId_.clear();
                }
            }
        }
    }
    // 3) 将探望中 NPC 的交互位置同步到真实人物位置（防隔空对话）
    if (!activeVisitingNpcId_.empty()) {
        glm::vec3 foot(0.0f);
        bool found = false;
        for (const VillageNpcActor& a : npcs_)
            if (a.id == activeVisitingNpcId_ && a.active) { foot = a.currentFoot; found = true; break; }
        if (found) {
            for (ActiveInteraction& ai : sceneInteractions_) {
                if (!ai.def) continue;
                if (npcKeyFromDialogueId(ai.def->dialogueKey) == activeVisitingNpcId_) ai.pos = foot;
            }
        }
    }
    // 4) 净化光门提示
    glm::vec3 portal;
    if (isPurifyPortalActiveAt(portal)) {
        if (glm::length(h2(player_.state().pos, portal)) <= 3.0f) {
            promptText_ = texts_.has("prompt.purify_portal") ? texts_.get("prompt.purify_portal")
                                                             : std::string("E 前往建筑外 · 见证复苏");
        }
    }
    // 5) 原位置在村庄时探望 NPC 的静态 position 交互需回到真实人物位置：非探望态每帧同步一次
    if (activeSceneGroup_ == 0 && !npcs_.empty()) {
        for (ActiveInteraction& ai : sceneInteractions_) {
            if (!ai.def) continue;
            const std::string nk = npcKeyFromDialogueId(ai.def->dialogueKey);
            if (nk.empty()) continue;
            for (const VillageNpcActor& a : npcs_)
                if (a.id == nk && a.active) { ai.pos = a.currentFoot; break; }
        }
    }
}

std::string GameSession::chooseNpcDialogueId(const std::string& baseDialogueKey) const
{
    const std::string nk = npcKeyFromDialogueId(baseDialogueKey);
    if (nk.empty()) return baseDialogueKey;
    NpcDialogueContext ctx;
    ctx.visiting = (!activeVisitingNpcId_.empty() && activeVisitingNpcId_ == nk);
    int bld = nk == "chief" ? 0 : (nk == "miller" ? 0 : (nk == "wheelwright" ? 1 : (nk == "keeper" ? 2 : -1)));
    ctx.clean = bld >= 0 && clean_[bld];
    ctx.hasOrb = bld >= 0 && hasOrb(bld == 0 ? "wind" : (bld == 1 ? "water" : "fire"));
    ctx.finaleDone = save_.flags.count("m6:finale") > 0;
    const std::string stage = chooseNpcDialogueStageKey(ctx);
    const std::string cand = baseDialogueKey + "_" + stage;
    if (stage != "intro" && texts_.findDialogue(cand)) return cand;
    return baseDialogueKey;
}

void GameSession::handleDialogueClosedHooks()
{
    // 探望 NPC 对话完成：记录 metAfterLiberation 并让村民走回村庄原位
    if (activeVisitingNpcId_.empty()) return;
    static const char* kNpcByBuilding[3] = {"miller", "wheelwright", "keeper"};
    for (int i = 0; i < kBuildings; ++i) {
        if (activeVisitingNpcId_ != kNpcByBuilding[i]) continue;
        save_.flags.insert("metAfterLiberation:" + std::to_string(i));
        for (VillageNpcActor& npc : npcs_)
            if (npc.id == activeVisitingNpcId_) npc.requestMoveTo(npc.homeFoot, 2.4f);
        npcVisitingTotal_[i] = 0.0f;
        npcVisitingTimer_[i] = 0.0f;
        std::string werr;
        saveNow(werr);
        activeVisitingNpcId_.clear();
    }
}

glm::vec3 GameSession::narrativeAnchorWorld(const std::string& key) const
{
    glm::vec3 village(0.0f, 0.0f, terrain_.heightAt(0.0f, 0.0f));
    if (const Landmark* lm = terrain_.findLandmark("village"))
        village = glm::vec3(lm->x, lm->y, terrain_.heightAt(lm->x, lm->y));
    auto landmarkPos = [this](const char* id) -> glm::vec3 {
        if (const Landmark* lm = terrain_.findLandmark(id))
            return glm::vec3(lm->x, lm->y, terrain_.heightAt(lm->x, lm->y));
        return glm::vec3(0.0f, 0.0f, 10.0f);
    };
    if (key == "windmill") return landmarkPos("windmill");
    if (key == "watermill") return landmarkPos("watermill");
    if (key == "beacon") return landmarkPos("beacon");
    if (key == "plaza" || key == "plaza_far") return village;
    if (key == "miya") {
        // 米娅站位：村口炉火旁（相对村长锚点侧向偏移）
        glm::vec3 chief = village;
        if (const Anchor* a = scene_ ? scene_->findAnchor(0, "ANCHOR_GP_NPC_Chief") : nullptr) chief = a->world;
        glm::vec3 p(chief.x - 2.2f, chief.y - 2.2f, 0.0f);
        p.z = terrain_.heightAt(p.x, p.y);
        return p;
    }
    if (key == "chief") {
        if (const Anchor* a = scene_ ? scene_->findAnchor(0, "ANCHOR_GP_NPC_Chief") : nullptr) return a->world;
        return village;
    }
    if (key == "player") return player_.state().pos;
    return village;
}

void GameSession::startOpeningStaging()
{
    if (openingDone_ || narrativeData_.openingShots.empty()) { openingDone_ = true; return; }
    // 无窗口/无场景（headless 自检或测试）时退回原文本叙事机制。
    if (!scene_ || !renderer_) {
        openingStagePending_ = false;
        if (!storyActive_) beginStory("opening");
        return;
    }
    openingStagePending_ = true;
    openingPlayerSpawn_ = player_.state().pos;
    openingPlayerYaw_ = player_.state().yaw;
    stageTime_ = 0.0f;
    stageMiyaFoot_ = narrativeAnchorWorld("miya");
    stageMiyaYaw_ = 0.6f;
    stageMiyaClip_ = "idle_fold_loop";
    stageShowFlatbread_ = true;
    stageShowFeast_ = false;
    std::vector<CinematicRuntime::Shot> shots;
    for (const NarrativeShot& ns : narrativeData_.openingShots) {
        const glm::vec3 anchor = narrativeAnchorWorld(ns.anchorKey);
        CinematicRuntime::Shot s;
        s.pos = anchor + ns.offsetPos;
        s.lookAt = anchor + ns.offsetLook;
        s.moveIn = ns.moveIn;
        s.hold = ns.duration;
        s.textDelay = 0.3f;
        if (!ns.subtitles.empty()) s.subtitle = ns.subtitles[0];
        shots.push_back(s);
    }
    if (shots.empty()) { finishOpeningStaging(); return; }
    cinematicEndEffects_.clear();
    cinematic_.start("opening_v2", shots, true, true);
    input_.consumeEdges();
    promptText_.clear();
}

void GameSession::finishOpeningStaging()
{
    if (!openingStagePending_ && openingDone_) return;
    openingStagePending_ = false;
    openingDone_ = true;
    stageShowFlatbread_ = false;
    stageShowFeast_ = false;
    stageTime_ = 0.0f;
    if (activeSceneGroup_ == 0) {
        const glm::vec3 p = openingPlayerSpawn_;
        player_.resetAt(p, terrain_.heightAt(p.x, p.y), openingPlayerYaw_);
    }
    moveGate_.lock(0.25f);
    if (const Anchor* a = scene_ ? scene_->findAnchor(0, "ANCHOR_GP_NPC_Chief") : nullptr) {
        const glm::vec2 d = h2(a->world, player_.state().pos);
        if (glm::length(d) > 0.2f) camYaw_ = std::atan2(-d.y, -d.x);
    }
    showToast(std::string("WASD 移动 · 按 F 唤出骑帚 · 1/2/3 切换元素 · 左键施法"), 5.0f, 1);
}

void GameSession::startEndingStaging()
{
    if (narrativeData_.endingShots.empty() || !scene_ || !renderer_) { beginStory("ending"); return; }
    endingStagePrepared_ = true;
    stageMiyaFoot_ = narrativeAnchorWorld("plaza") + glm::vec3(1.6f, -1.8f, 0.0f);
    stageMiyaFoot_.z = terrain_.heightAt(stageMiyaFoot_.x, stageMiyaFoot_.y);
    stageMiyaYaw_ = 0.7f;
    stageMiyaClip_ = "talk_loop";
    stageShowFlatbread_ = false;
    stageShowFeast_ = true;
    stageTime_ = 0.0f;
    std::vector<CinematicRuntime::Shot> shots;
    for (const NarrativeShot& ns : narrativeData_.endingShots) {
        const glm::vec3 anchor = narrativeAnchorWorld(ns.anchorKey);
        CinematicRuntime::Shot s;
        s.pos = anchor + ns.offsetPos;
        s.lookAt = anchor + ns.offsetLook;
        s.moveIn = ns.moveIn;
        s.hold = ns.duration;
        s.textDelay = 0.3f;
        if (!ns.subtitles.empty()) s.subtitle = ns.subtitles[0];
        shots.push_back(s);
    }
    cinematicEndEffects_.clear();
    cinematic_.start("ending_v2", shots, true, true);
    input_.consumeEdges();
    promptText_.clear();
    // 舞台优先放到广场安全点
    if (activeSceneGroup_ == 0 && scene_) {
        glm::vec3 plaza = narrativeAnchorWorld("plaza");
        glm::vec3 p(plaza.x, plaza.y + 4.0f, 0.0f);
        p.z = terrain_.heightAt(p.x, p.y);
        player_.resetAt(p, p.z, kExpYawSouth);
    }
}

void GameSession::finishEndingStage()
{
    if (!endingStagePrepared_) return;
    endingStagePrepared_ = false;
    stageShowFeast_ = false;
    applyFinaleState();
    // 尾声 3 句对白：以 story 模式播放，播完进摘要
    beginStory("ending_epilogue");
}

void GameSession::applyFinaleState()
{
    save_.flags.insert("m6:finale");
    save_.flags.insert("keepsake:scarf");
    keepsakeScarf_ = true;
    // 夜晚晴朗天气（21:00），让暖灯与烽火整夜可见
    dayNight_.setHours(21.0f);
    weather_.setKind(WeatherKind::Clear, -1.0f, true);
    std::string werr;
    saveNow(werr);
}

void GameSession::stayInWorldAfterEnding()
{
    endingSummary_ = false;
    endingSummaryTime_ = 0.0f;
    applyFinaleState();
    suppressBasicTimer_ = 0.15f;
    setCursorCaptured(gameWindow_, true);
    input_.consumeEdges();
    showToast(std::string("你留在复苏的麦溪村自由游玩：按 F 骑帚、J 查看手记"), 4.0f, 1);
}

void GameSession::updateNarrativeStageVisuals(float dt)
{
    stageTime_ += dt;
    if (stageShowFlatbread_) {
        // 薄饼在米娅与玩家之间轻轻递出（0..7s 循环插值）
        const glm::vec3 mi = stageMiyaFoot_ + glm::vec3(0.0f, 0.0f, 1.0f);
        const glm::vec3 pl = player_.state().pos + glm::vec3(0.0f, 0.0f, 1.05f);
        const float k = std::clamp((stageTime_ - 2.0f) / 4.5f, 0.0f, 1.0f);
        stageFlatbreadPos_ = glm::mix(mi, pl, k * k * (3.0f - 2.0f * k));
    }
}

// ===========================================================================
// 表现层：元素场/预告/骑帚/道具/围巾/舞台道具
// ===========================================================================

void GameSession::buildExperienceFrameVisuals(FrameState& st) const
{
    const float tNow = simTime_;
    // ---- 脱手法术场视觉效果 ----
    for (const ElementField& f : fieldSys_.fields()) {
        const glm::vec3 base = f.center;
        const bool firenado = f.fusedFirenado;
        const Element visual = f.visualElement;
        const glm::vec3 ec = expElementColor(visual);
        const float rr = f.radius;
        const float hh = f.height;
        // 地面法阵环
        VfxGlyph g;
        g.pos = base + glm::vec3(0.0f, 0.0f, 0.05f);
        g.normal = glm::vec3(0.0f, 0.0f, 1.0f);
        g.size = rr * 2.0f;
        g.rotation = tNow * (visual == Element::Wind ? 1.8f : (visual == Element::Water ? -0.5f : 0.9f));
        g.progress = 1.0f;
        g.alpha = 0.55f;
        g.color = glm::vec4(ec * (firenado ? 1.3f : 1.0f), 1.0f);
        g.layer = 0;
        g.billboard = false;
        g.additive = true;
        st.vfxGlyphs.push_back(g);
        g.layer = 2;
        g.size = rr * 1.35f;
        g.rotation = -tNow * 0.9f;
        g.alpha = 0.42f;
        st.vfxGlyphs.push_back(g);
        // 主体半透明精灵（有上限）
        const int sprites = 10;
        for (int k = 0; k < sprites; ++k) {
            const float a = static_cast<float>(k) * (6.2831853f / static_cast<float>(sprites)) + tNow * 1.3f;
            const float hfrac = static_cast<float>(k % 5) / 5.0f;
            const float rad = rr * (0.35f + 0.55f * hfrac);
            VfxSprite s;
            s.pos = base + glm::vec3(std::cos(a) * rad, std::sin(a) * rad, hh * hfrac * 0.75f + 0.2f);
            s.size = glm::vec2(rr * (visual == Element::Wind ? 0.9f : 0.75f));
            s.rot = a;
            s.color = glm::vec4(ec * (0.8f + 0.3f * hfrac), 0.32f);
            s.tex = static_cast<unsigned char>(visual == Element::Wind ? VfxTex::Twirl :
                                               (visual == Element::Water ? VfxTex::SmokeB : VfxTex::FlameB));
            s.additive = visual != Element::Water;
            st.vfxSprites.push_back(s);
        }
        if (firenado) {
            for (int k = 0; k < 6; ++k) {
                const float a = static_cast<float>(k) * 1.047f - tNow * 2.4f;
                VfxSprite s;
                s.pos = base + glm::vec3(std::cos(a) * rr * 0.45f, std::sin(a) * rr * 0.45f,
                                         0.6f + 0.7f * k);
                s.size = glm::vec2(rr * 0.5f);
                s.rot = a;
                s.color = glm::vec4(ec * 1.1f, 0.42f);
                s.tex = static_cast<unsigned char>(VfxTex::Spiral);
                s.additive = true;
                st.vfxSprites.push_back(s);
            }
        }
        // 剩余时间小环
        VfxSprite life;
        life.pos = base + glm::vec3(0.0f, 0.0f, 0.12f);
        life.size = glm::vec2(rr * 1.8f);
        life.color = glm::vec4(ec, 0.35f);
        life.tex = static_cast<unsigned char>(VfxTex::RingSoft);
        life.flat = true;
        st.vfxSprites.push_back(life);
    }
    // 蒸汽云
    for (const SteamCloud& c : fieldSys_.steamClouds()) {
        for (int k = 0; k < 8; ++k) {
            const float a = static_cast<float>(k) * 0.785f + tNow * 0.35f;
            VfxSprite s;
            s.pos = c.center + glm::vec3(std::cos(a) * c.radius * 0.45f, std::sin(a) * c.radius * 0.45f,
                                         0.5f + 0.35f * static_cast<float>(k % 3));
            s.size = glm::vec2(c.radius * 1.1f);
            s.rot = a;
            s.color = glm::vec4(0.86f, 0.9f, 0.94f, 0.22f);
            s.tex = static_cast<unsigned char>(VfxTex::SmokeB);
            s.additive = false;
            st.vfxSprites.push_back(s);
        }
    }
    // 落点预览环（蓄力 >=0.4s）
    if (fieldCharge_.phase() != FieldChargePhase::Idle && fieldCharge_.heldTime() >= 0.4f &&
        fieldPreviewValid_) {
        const Element el = combat_.snapshot().player.element;
        const glm::vec3 ec = expElementColor(el);
        const float pr = fieldCfg_.elements[static_cast<int>(el)].radius;
        const glm::vec4 pc = !fieldPreviewValid_ ? glm::vec4(1.0f, 0.2f, 0.15f, 0.8f)
                              : (fieldPreviewHasTarget_ ? glm::vec4(1.0f, 0.85f, 0.35f, 0.85f)
                                                        : glm::vec4(ec, 0.65f));
        VfxSprite ring;
        ring.pos = fieldPreviewCenter_ + glm::vec3(0.0f, 0.0f, 0.08f);
        ring.size = glm::vec2(pr * 2.0f);
        ring.color = pc;
        ring.tex = static_cast<unsigned char>(VfxTex::RingSoft);
        ring.flat = true;
        st.vfxSprites.push_back(ring);
        const bool full = fieldCharge_.phase() == FieldChargePhase::ChargeReady;
        VfxSprite core;
        core.pos = fieldPreviewCenter_ + glm::vec3(0.0f, 0.0f, 0.25f);
        core.size = glm::vec2(full ? 1.1f : 0.55f);
        core.color = glm::vec4(ec, 0.5f);
        core.tex = static_cast<unsigned char>(VfxTex::Glow);
        st.vfxSprites.push_back(core);
    }
    // 落火点名预警圈
    for (const MeteorWarningVisual& mw : meteorWarnings_) {
        if (mw.remaining <= 0.0f) continue;
        VfxSprite ring;
        ring.pos = mw.pos + glm::vec3(0.0f, 0.0f, 0.1f);
        ring.size = glm::vec2(mw.radius * 2.0f);
        ring.color = glm::vec4(1.2f, 0.35f, 0.12f, 0.75f);
        ring.tex = static_cast<unsigned char>(VfxTex::Ring);
        ring.flat = true;
        st.vfxSprites.push_back(ring);
        VfxSprite inner;
        const float k = mw.total > 1.0e-4f ? std::clamp(mw.remaining / mw.total, 0.0f, 1.0f) : 0.0f;
        inner.pos = mw.pos + glm::vec3(0.0f, 0.0f, 0.12f);
        inner.size = glm::vec2(mw.radius * 2.0f * (0.15f + 0.85f * k));
        inner.color = glm::vec4(1.4f, 0.55f, 0.18f, 0.55f);
        inner.tex = static_cast<unsigned char>(VfxTex::RingSoft);
        inner.flat = true;
        st.vfxSprites.push_back(inner);
    }
    // 净化光门（室内）
    {
        glm::vec3 portal;
        if (isPurifyPortalActiveAt(portal)) {
            for (int k = 0; k < 5; ++k) {
                VfxSprite col;
                col.pos = portal + glm::vec3(0.0f, 0.0f, 0.5f + 0.45f * k);
                col.size = glm::vec2(1.1f);
                col.color = glm::vec4(1.1f, 0.95f, 0.6f, 0.35f - 0.04f * k);
                col.tex = static_cast<unsigned char>(VfxTex::Glow);
                st.vfxSprites.push_back(col);
            }
            VfxSprite ring;
            ring.pos = portal + glm::vec3(0.0f, 0.0f, 0.08f);
            ring.size = glm::vec2(2.0f);
            ring.color = glm::vec4(1.2f, 0.95f, 0.5f, 0.8f);
            ring.tex = static_cast<unsigned char>(VfxTex::RingSoft);
            ring.flat = true;
            st.vfxSprites.push_back(ring);
        }
    }
    // 骑帚模型：挂到 exp_broom 资产（place/yaw 相对模型原点）
    if (hasBroomAsset_ && broom_.ridingOrTransitioning()) {
        ItemVisual bv;
        bv.assetId = "exp_broom";
        bv.visible = true;
        bv.usePlace = true;
        bv.place = broom_.pos() + glm::vec3(0.0f, 0.0f, -0.05f);
        bv.yaw = broom_.yaw();
        st.itemVisuals.push_back(bv);
        if (broom_.state() == BroomState::Riding) {
            // 尾迹光点
            const float spd = broom_.horizontalSpeed();
            if (spd > 4.0f) {
                const glm::vec3 fwd(std::sin(broom_.yaw()), -std::cos(broom_.yaw()), 0.0f);
                st.glowSprites.push_back(GlowSprite{broom_.pos() - fwd * 1.2f + glm::vec3(0.0f, 0.0f, 0.3f),
                                                    glm::vec3(1.2f, 0.95f, 0.5f) * (spd > 18.0f ? 0.9f : 0.45f), 0.45f});
            }
        }
    }
    // 牵星线白名单道具（仅外景组可见：道具放在 group 0 资产下）
    if (activeSceneGroup_ == 0) {
        for (const TkPropRuntime& p : tk_.props()) {
            const bool useCrate = p.def.kind == "crate";
            if (useCrate && !hasCrateAsset_) continue;
            if (!useCrate && !hasBarrelAsset_) continue;
            ItemVisual iv;
            iv.assetId = useCrate ? "exp_crate" : "exp_barrel";
            iv.visible = true;
            iv.usePlace = true;
            iv.place = p.pos - glm::vec3(0.0f, 0.0f, p.def.height * 0.5f);
            iv.yaw = 0.0f;
            st.itemVisuals.push_back(iv);
            if (p.state == TkPropState::Held || p.def.id == tk_.heldPropId()) {
                st.glowSprites.push_back(GlowSprite{p.pos + glm::vec3(0.0f, 0.0f, p.def.height * 0.5f + 0.2f),
                                                    glm::vec3(1.1f, 0.9f, 0.5f) * 0.9f, 0.6f});
            }
        }
        // 压板视觉：已解则金环常亮，未解淡金虚环
        if (hasExpPropAsset_) {
            for (const TkSocketDef& s : tkSocketDefs_) {
                ItemVisual pad;
                pad.assetId = "exp_props";
                pad.nodeName = "GP_EP_TK_Pad";
                pad.visible = true;
                pad.usePlace = true;
                pad.place = s.pos;
                pad.yaw = 0.0f;
                st.itemVisuals.push_back(pad);
                const bool solved = tk_.socketSolved(s.id);
                if (solved) {
                    st.glowSprites.push_back(GlowSprite{s.pos + glm::vec3(0.0f, 0.0f, 0.3f),
                                                        glm::vec3(1.1f, 0.85f, 0.4f) * 1.0f, 0.8f});
                }
            }
            // 围巾（终章后佩戴）与舞台道具
            if (keepsakeScarf_) {
                ItemVisual sc;
                sc.assetId = "exp_props";
                sc.nodeName = "GP_EP_Scarf";
                sc.visible = true;
                sc.usePlace = true;
                const glm::vec3 pp = player_.state().pos;
                sc.place = pp + glm::vec3(0.0f, 0.0f, 1.32f);
                sc.yaw = player_.state().yaw;
                st.itemVisuals.push_back(sc);
            }
            if (stageShowFlatbread_) {
                ItemVisual fb;
                fb.assetId = "exp_props";
                fb.nodeName = "GP_EP_Flatbread";
                fb.visible = true;
                fb.usePlace = true;
                fb.place = stageFlatbreadPos_;
                fb.yaw = 0.0f;
                st.itemVisuals.push_back(fb);
            }
            if (stageShowFeast_) {
                const glm::vec3 plaza = narrativeAnchorWorld("plaza");
                for (int k = 0; k < 3; ++k) {
                    ItemVisual loaf;
                    loaf.assetId = "exp_props";
                    loaf.nodeName = "GP_EP_Bread_Loaf";
                    loaf.visible = true;
                    loaf.usePlace = true;
                    glm::vec3 p = plaza + glm::vec3(1.2f * k - 1.2f, 1.5f, 0.0f);
                    p.z = terrain_.heightAt(p.x, p.y) + 0.72f;
                    loaf.place = p;
                    loaf.yaw = 0.4f * k;
                    st.itemVisuals.push_back(loaf);
                }
            }
        }
    }
}

// ===========================================================================
// 音频导演（环境音与飞行配乐接入）
// ===========================================================================

void GameSession::updateAudioExperience(float dt)
{
    (void)dt;
    AmbienceContext ctx;
    ctx.outdoor = (activeSceneGroup_ == 0);
    ctx.nightFactor = dayNight_.nightFactor();
    ctx.raining = weather_.rainWet();
    ctx.foggy = weather_.kind() == WeatherKind::Fog;
    ctx.playerZ = player_.state().pos.z;
    // 近火：燃烧格点光/火盆点光近似 + 室内 S3
    float fireDist = 999.0f;
    for (const glm::vec3& lp : fireLightPositions_)
        fireDist = std::min(fireDist, glm::length(lp - player_.state().pos));
    if (activeScene_ == "scene_beacon") fireDist = std::min(fireDist, 6.0f);
    ctx.nearestFireDist = fireDist;
    ctx.nearestWaterDist = (activeScene_ == "scene_tide_fort" || activeScene_ == "scene_watermill") ? 6.0f
                            : ((activeSceneGroup_ == 0) ?
                               std::min(glm::length(player_.state().pos - glm::vec3(20.0f, 0.0f, 10.0f)),
                                        glm::length(player_.state().pos - glm::vec3(90.0f, -120.0f, 10.0f)))
                               : 999.0f);
    ctx.broomRiding = broom_.state() == BroomState::Riding;
    ctx.broomSpeed = broom_.horizontalSpeed();
    audio_.applyAmbienceTargets(ctx);
    const bool modalDuck = paused_ || handbook_.open || dialogueOpen_ || diaryOpen_ || storyActive_ || titleMenu_;
    audio_.setAmbienceDuck(modalDuck ? 0.45f : 1.0f);
}

// ===========================================================================
// 主角动画覆盖（闪避 / 骑帚）
// ===========================================================================

void GameSession::applyBroomAndDodgeAnim(SkinnedInstance& player)
{
    if (!scene_ || !player.clips) return;
    const auto& clips = *player.clips;
    auto findClipIdx = [&clips](const char* nm) -> int {
        for (int i = 0; i < static_cast<int>(clips.size()); ++i)
            if (clips[static_cast<size_t>(i)].name == nm) return i;
        return -1;
    };
    auto clipDur = [&clips](int idx) -> float {
        return (idx >= 0 && idx < static_cast<int>(clips.size())) ? clips[static_cast<size_t>(idx)].duration : 0.0f;
    };
    const PlayerCombatState& pcs = combat_.snapshot().player;
    if (broom_.ridingOrTransitioning()) {
        const char* clipName = "broom_ride";
        if (broom_.state() == BroomState::Mounting) clipName = "broom_mount";
        else if (broom_.state() == BroomState::Dismounting) clipName = "broom_dismount";
        else if (input_.held(Action::Sprint) || broom_.horizontalSpeed() > 16.0f) clipName = "broom_boost";
        const int ci = findClipIdx(clipName);
        if (ci >= 0) {
            if (player.curClip != ci) {
                player.curClip = ci;
                player.curTime = 0.0f;
                player.prevClip = -1;
                player.fade01 = 1.0f;
                player.overlayWeight = 0.0f;
            }
            player.speed = 1.0f;
            player.playing = true;
            player.finished = false;
        }
        player.animPitch = 0.0f;
        return;
    }
    if (pcs.dodging) {
        const int ci = findClipIdx("dodge_roll");
        if (ci >= 0) {
            const float cd = clipDur(ci);
            if (player.curClip != ci) {
                player.curClip = ci;
                player.curTime = 0.0f;
                player.prevClip = -1;
                player.fade01 = 1.0f;
                player.overlayWeight = 0.0f;
            }
            player.speed = cd > 0.05f ? cd / 0.35f : 1.0f;
            player.playing = true;
            player.finished = false;
        }
    }
}


void GameSession::debugSkipStory()
{
    openingStagePending_ = false;
    if (cinematic_.active() && (cinematic_.id() == "opening_v2" || cinematic_.id() == "ending_v2")) {
        cinematic_.skip();
        finishCinematic();
        return;
    }
    skipStory();
}

} // namespace game

#include "game/handbook.h"

#include <algorithm>
#include <cmath>

namespace game {

namespace {

bool nearVec(glm::vec2 a, glm::vec2 b, float eps = 1.0e-5f)
{
    return std::abs(a.x - b.x) <= eps && std::abs(a.y - b.y) <= eps;
}

glm::vec2 safeNormalize(glm::vec2 v)
{
    const float len2 = v.x * v.x + v.y * v.y;
    if (!(len2 > 1.0e-12f) || !std::isfinite(len2)) return glm::vec2(0.0f, 0.0f);
    return v / std::sqrt(len2);
}

// 统计 UTF-8 码点数，用于校验书页正文落在 120–180 字区间。
std::size_t utf8CodepointCount(const std::string& s)
{
    std::size_t count = 0;
    for (unsigned char c : s) {
        if ((c & 0xC0u) != 0x80u) ++count;
    }
    return count;
}

constexpr float kPi = 3.14159265358979323846f;

} // namespace

void HandbookModel::openTab(HandbookTab t)
{
    tab = t;
    open = true;
}

void HandbookModel::close()
{
    open = false;
}

void HandbookModel::selectDiary(int i, int diaryCount)
{
    if (diaryCount <= 0) {
        selectedDiaryIndex = 0;
        return;
    }
    selectedDiaryIndex = std::clamp(i, 0, diaryCount - 1);
}

glm::vec2 mapWorldToUV(float x, float y, float xMin, float xMax, float yMin, float yMax)
{
    const float spanX = (xMax != xMin) ? (xMax - xMin) : 1.0f;
    const float spanY = (yMax != yMin) ? (yMax - yMin) : 1.0f;
    return glm::vec2((x - xMin) / spanX, (yMax - y) / spanY);
}

glm::vec2 mapWorldToUVClamped(float x, float y, float xMin, float xMax, float yMin, float yMax)
{
    const glm::vec2 uv = mapWorldToUV(x, y, xMin, xMax, yMin, yMax);
    return glm::vec2(std::clamp(uv.x, 0.0f, 1.0f), std::clamp(uv.y, 0.0f, 1.0f));
}

glm::vec2 mapWorldDirToScreen(glm::vec2 worldDir)
{
    return safeNormalize(glm::vec2(worldDir.x, -worldDir.y));
}

glm::vec2 mapPlayerArrowScreenDir(float camYaw)
{
    // 引擎相机水平前向 worldFwd = (-cos(camYaw), -sin(camYaw))，经 (wx, -wy) 映射到屏幕。
    const float wx = -std::cos(camYaw);
    const float wy = -std::sin(camYaw);
    return safeNormalize(glm::vec2(wx, -wy));
}

std::vector<ChapterStep> buildLineSteps(const LineProgressInput& in)
{
    return {
        {"堡垒试炼已破", in.fortressCleared},
        {"队长击败", in.captainDefeated},
        {"宝珠取得", in.orbOwned},
        {"建筑守护者解放", in.buildingClean},
    };
}

float computeHudCalmAlpha(float secondsSinceActivity, bool isCalmContext)
{
    if (!isCalmContext || !(secondsSinceActivity >= 4.0f)) return 1.0f;
    const float t = std::clamp((secondsSinceActivity - 4.0f) / 0.3f, 0.0f, 1.0f);
    return 0.35f + 0.65f * (1.0f - t);
}

std::vector<SpellbookPage> buildSpellbookPages(const bool clean[3])
{
    std::vector<SpellbookPage> pages(3);
    pages[0] = {
        "wind",
        "信使的铃",
        "风不只是吹倒篱笆的风，也是把平安送到该去之处的信使。从前信使摇着铜铃走过吊桥，铃声响到哪里，哪里就知道远方的亲人平安。后来风停了，铃也哑了。莱娅接过风之宝珠时，并没有多出什么天赋，只是终于听懂了风的话：哪一缕来自麦田，哪一缕翻过了北面的山口。当她把信物系上铃舌，风便替她穿过长街，把那句迟到了许多年的「我回来了」，轻轻放在每一户人家的窗台上。",
        0,
        clean && clean[0],
    };
    pages[1] = {
        "water",
        "恰好的刻度",
        "治水不是水越多越好，而是在恰当的时候，让水流到恰当的地方。老磨坊的水渠边刻着刻度，春汛开到第三格，秋收退回第一格，不多一分，也不少一分。后来刻度被泥沙埋住，水灵只能一遍遍把闸门推到最满，不是顽皮，而是忘了怎么停下来。莱娅蹲在渠边擦去青苔，才明白那些数字不是命令，而是人与水的约定。当她帮水灵找回刻度，清水便顺着旧槽流进麦田，不急也不闹。",
        1,
        clean && clean[1],
    };
    pages[2] = {
        "fire",
        "怕黑的灯",
        "守夜人点火，不是为了向黑暗炫耀光亮，而是想告诉山下晚归的人：我在这里，今夜平安。山顶的灯亮起来时，人们看不见守夜人的脸，却能借着那点暖光找到回家的路。后来火熄了，灯灵缩在冰冷的石座里，把每一次靠近的脚步都当成威胁。它不是想烧毁谁，只是太怕黑。莱娅没有责备它，只把随身的小灯放在旁边，等火苗不再发抖，才点亮塔顶的火把。火光暖起来时，灯灵便变回了原来那盏灯。",
        2,
        clean && clean[2],
    };
    return pages;
}

std::vector<DiaryListItem> buildDiaryItems(const std::vector<std::string>& orderedKeys,
                                           const std::vector<std::string>& titles,
                                           const std::vector<std::string>& bodies,
                                           const std::set<std::string>& collected)
{
    std::vector<DiaryListItem> items;
    std::set<std::string> seen;
    items.reserve(orderedKeys.size());
    for (std::size_t i = 0; i < orderedKeys.size(); ++i) {
        const std::string& key = orderedKeys[i];
        if (!seen.insert(key).second) continue;   // 重复 key 只保留首次出现位置
        const std::string title = (i < titles.size()) ? titles[i] : std::string();
        const std::string body = (i < bodies.size()) ? bodies[i] : std::string();
        if (collected.count(key) > 0) {
            items.push_back({key, title, body, true, true});
        } else {
            items.push_back({key, "？？？", "", false, false});
        }
    }
    return items;
}

void runHandbookSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check)
{
    constexpr const char* kGroup = "EXP/UIAudioSave";

    check(nearVec(mapWorldToUV(-150.f, 150.f), glm::vec2(0.0f, 0.0f)), kGroup,
          "handbook: map NW corner (-150,150) maps to UV (0,0)");
    check(nearVec(mapWorldToUV(150.f, -150.f), glm::vec2(1.0f, 1.0f)) &&
          nearVec(mapWorldToUV(0.f, 0.f), glm::vec2(0.5f, 0.5f)), kGroup,
          "handbook: map SE corner and center map to (1,1) and (0.5,0.5)");
    check(nearVec(mapWorldToUVClamped(-999.f, 999.f), glm::vec2(0.0f, 0.0f)) &&
          nearVec(mapWorldToUVClamped(999.f, -999.f), glm::vec2(1.0f, 1.0f)), kGroup,
          "handbook: map UV clamped to [0,1]");

    const glm::vec2 northScreen = mapWorldDirToScreen(glm::vec2(0.0f, 1.0f));
    check(northScreen.y < 0.0f && nearVec(northScreen, glm::vec2(0.0f, -1.0f)), kGroup,
          "handbook: world north direction has screen dy < 0");
    check(nearVec(mapWorldDirToScreen(glm::vec2(4.0f, 0.0f)), glm::vec2(1.0f, 0.0f)) &&
          nearVec(mapWorldDirToScreen(glm::vec2(0.0f, 0.0f)), glm::vec2(0.0f, 0.0f)), kGroup,
          "handbook: world dir normalized and zero-safe");

    const glm::vec2 arrowNorth = mapPlayerArrowScreenDir(-kPi * 0.5f);
    check(arrowNorth.y < 0.0f && nearVec(arrowNorth, glm::vec2(0.0f, -1.0f)), kGroup,
          "handbook: camYaw=-pi/2 facing north gives screen arrow (0,-1)");
    check(nearVec(mapPlayerArrowScreenDir(kPi), glm::vec2(1.0f, 0.0f)), kGroup,
          "handbook: camYaw=pi facing east gives screen arrow (1,0)");
    check(nearVec(mapPlayerArrowScreenDir(0.0f), glm::vec2(-1.0f, 0.0f)) &&
          nearVec(mapPlayerArrowScreenDir(kPi * 0.5f), glm::vec2(0.0f, 1.0f)), kGroup,
          "handbook: camYaw=0 faces west (-1,0) and camYaw=pi/2 faces south (0,1)");

    check(computeHudCalmAlpha(3.9f, true) == 1.0f, kGroup,
          "handbook: HUD calm alpha stays 1 before 4s");
    check(computeHudCalmAlpha(10.0f, false) == 1.0f, kGroup,
          "handbook: HUD alpha stays 1 outside calm context");
    check(std::abs(computeHudCalmAlpha(5.0f, true) - 0.35f) < 1.0e-5f &&
          std::abs(computeHudCalmAlpha(4.3f, true) - 0.35f) < 1.0e-5f &&
          computeHudCalmAlpha(4.15f, true) > 0.35f && computeHudCalmAlpha(4.15f, true) < 1.0f,
          kGroup, "handbook: HUD calm alpha fades to 0.35 within 0.3s");

    const auto steps = buildLineSteps({true, true, false, false});
    check(steps.size() == 4 && steps[0].done && steps[1].done && !steps[2].done && !steps[3].done &&
          steps[0].label == "堡垒试炼已破" && steps[1].label == "队长击败" &&
          steps[2].label == "宝珠取得" && steps[3].label == "建筑守护者解放",
          kGroup, "handbook: line progress builds four ordered chapter steps");

    const bool noneClean[3] = {false, false, false};
    const auto lockedPages = buildSpellbookPages(noneClean);
    const bool partialClean[3] = {true, false, true};
    const auto partialPages = buildSpellbookPages(partialClean);
    check(lockedPages.size() == 3 && !lockedPages[0].unlocked && !lockedPages[1].unlocked &&
          !lockedPages[2].unlocked && partialPages[0].unlocked && !partialPages[1].unlocked &&
          partialPages[2].unlocked && partialPages[0].elementIndex == 0 &&
          partialPages[1].elementIndex == 1 && partialPages[2].elementIndex == 2,
          kGroup, "handbook: spellbook 3 pages lock/unlock per clean flag");
    check(lockedPages[0].key == "wind" && lockedPages[1].key == "water" &&
          lockedPages[2].key == "fire" && lockedPages[0].title == "信使的铃" &&
          lockedPages[1].title == "恰好的刻度" && lockedPages[2].title == "怕黑的灯",
          kGroup, "handbook: spellbook keys and titles match spec");
    bool bodiesOk = true;
    for (const auto& p : lockedPages) {
        const std::size_t n = utf8CodepointCount(p.body);
        if (!p.unlocked && (n < 120 || n > 180)) bodiesOk = false;
    }
    check(bodiesOk, kGroup, "handbook: spellbook bodies non-empty and 120-180 chars");

    std::vector<std::string> keys17, titles17, bodies17;
    for (int i = 0; i < 17; ++i) {
        keys17.push_back("diary_" + std::to_string(i));
        titles17.push_back("日记标题" + std::to_string(i));
        bodies17.push_back("正文" + std::to_string(i));
    }
    const std::set<std::string> col5 = {"diary_0", "diary_3", "diary_16"};
    const auto items17 = buildDiaryItems(keys17, titles17, bodies17, col5);
    check(items17.size() == 17, kGroup, "handbook: diary list reflects dynamic total 17");
    int selectable17 = 0, locked17 = 0;
    bool lockedMaskOk = true;
    for (const auto& it : items17) {
        if (it.selectable) {
            ++selectable17;
            if (!it.collected || it.title == "？？？" || it.body.empty()) lockedMaskOk = false;
        } else {
            ++locked17;
            if (it.collected || it.title != "？？？" || !it.body.empty()) lockedMaskOk = false;
        }
    }
    check(selectable17 == 3 && locked17 == 14 && lockedMaskOk, kGroup,
          "handbook: collected diary selectable with text, uncollected masked as ？？？");

    std::vector<std::string> keys20 = keys17, titles20 = titles17, bodies20 = bodies17;
    for (int i = 17; i < 20; ++i) {
        keys20.push_back("extra_" + std::to_string(i));
        titles20.push_back("补充日记" + std::to_string(i));
        bodies20.push_back("补充正文" + std::to_string(i));
    }
    check(buildDiaryItems(keys20, titles20, bodies20, {}).size() == 20, kGroup,
          "handbook: diary list reflects dynamic total 20");

    const std::vector<std::string> dupKeys = {"a", "b", "a", "c"};
    const std::vector<std::string> dupTitles = {"ta", "tb", "ta2", "tc"};
    const std::vector<std::string> dupBodies = {"ba", "bb", "ba2", "bc"};
    const auto dedupItems = buildDiaryItems(dupKeys, dupTitles, dupBodies, {"a", "a", "b"});
    check(dedupItems.size() == 3 && dedupItems[0].key == "a" && dedupItems[0].title == "ta" &&
          dedupItems[1].key == "b" && dedupItems[2].key == "c" && !dedupItems[2].selectable,
          kGroup, "handbook: duplicate keys never produce duplicate diary rows");

    HandbookModel model;
    model.openTab(HandbookTab::Spells);
    const bool openedOk = model.open && model.tab == HandbookTab::Spells;
    model.close();
    const bool closedOk = !model.open && model.tab == HandbookTab::Spells;
    model.selectDiary(5, 3);
    const bool hiClamped = model.selectedDiaryIndex == 2;
    model.selectDiary(-4, 3);
    const bool loClamped = model.selectedDiaryIndex == 0;
    model.selectDiary(2, 0);
    const bool emptyZero = model.selectedDiaryIndex == 0;
    check(openedOk && closedOk && hiClamped && loClamped && emptyZero, kGroup,
          "handbook: HandbookModel openTab/close and selectDiary clamping");
}

} // namespace game

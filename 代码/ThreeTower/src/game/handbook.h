// 旅行手记纯数据模型：四页签状态、羊皮纸地图 UV/屏幕方向、旅路清单、HUD 安静淡出、法术书与日记列表。
// 规格：docs/游玩体验优化方案.md §12.2、§12.3、§12.4。不依赖 GL / ImGui，可直接用于无头自检。
#pragma once

#include <functional>
#include <set>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

enum class HandbookTab { Journey = 0, Map = 1, Spells = 2, Diary = 3 };

struct HandbookModel {
    HandbookTab tab = HandbookTab::Journey;
    bool open = false;
    int selectedDiaryIndex = 0;
    int mapZoomLevel = 0;          // 0=适配, 1=放大 1.5x, 2=放大 2x（由 UI 解释）
    std::string mapFocusDoorId;    // 地图视图聚焦的门/地标 ID（纯查看，不传送）

    void openTab(HandbookTab t);
    void close();
    void selectDiary(int i, int diaryCount);
};

// 世界 XY（北为 +Y）转地图 UV：u 向东增大，v 向南增大（图像行向下）。西北 (-150,150)->(0,0)，东南 (150,-150)->(1,1)。
glm::vec2 mapWorldToUV(float x, float y, float xMin = -150.f, float xMax = 150.f,
                       float yMin = -150.f, float yMax = 150.f);
glm::vec2 mapWorldToUVClamped(float x, float y, float xMin = -150.f, float xMax = 150.f,
                              float yMin = -150.f, float yMax = 150.f);

// 世界水平向量转地图屏幕方向（屏幕 x 向右、y 向下）：(wx, -wy) 归一化，零向量返回 (0,0)。
glm::vec2 mapWorldDirToScreen(glm::vec2 worldDir);

// 引擎相机 yaw 约定（session.cpp / hud.cpp compassBearingDeg）：相机水平看去的方向为 (-cos(camYaw), -sin(camYaw))。
// 因此 camYaw = -π/2 朝北(+Y) -> 屏幕 (0,-1)；camYaw = π 朝东(+X) -> 屏幕 (1,0)；
// camYaw = 0 朝西(-X) -> 屏幕 (-1,0)；camYaw = π/2 朝南(-Y) -> 屏幕 (0,1)。
glm::vec2 mapPlayerArrowScreenDir(float camYaw);

struct LineProgressInput {
    bool fortressCleared = false;
    bool captainDefeated = false;
    bool orbOwned = false;
    bool buildingClean = false;
};

struct ChapterStep {
    std::string label;
    bool done = false;
};

std::vector<ChapterStep> buildLineSteps(const LineProgressInput& in);

// HUD 安静淡出：非安静场景或安静时间不足 4s 返回 1；满 4s 后在 0.3s 内线性降到 0.35 并保持。
float computeHudCalmAlpha(float secondsSinceActivity, bool isCalmContext);

struct SpellbookPage {
    std::string key;
    std::string title;
    std::string body;
    int elementIndex = 0;          // 0 风 / 1 水 / 2 火
    bool unlocked = false;
};

// clean[0..2] 分别对应风、水、火建筑是否已解放；未解放页 locked、由 UI 显示剪影提示。
std::vector<SpellbookPage> buildSpellbookPages(const bool clean[3]);

struct DiaryListItem {
    std::string key;
    std::string title;
    std::string body;
    bool collected = false;
    bool selectable = false;
};

// 按 orderedKeys 首次出现顺序去重列出全部日记；titles/bodies 与 orderedKeys 下标对应。
// 未收集项显示 "？？？"、body 为空且不可选；总数完全由 orderedKeys.size() 动态决定（支持 17 -> 20）。
std::vector<DiaryListItem> buildDiaryItems(const std::vector<std::string>& orderedKeys,
                                           const std::vector<std::string>& titles,
                                           const std::vector<std::string>& bodies,
                                           const std::set<std::string>& collected);

void runHandbookSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check);

} // namespace game

// 演出/叙事数据模型与读取：narrative.json（开场 3 镜头、终章 6 镜头、法术书标题、尾声对白）与 NPC 阶段对话选择。
// 规格：docs/游玩体验优化方案.md §11.1–§11.4。纯逻辑，不依赖 GL / ImGui / 运行时 session。
#pragma once

#include <filesystem>
#include <functional>
#include <string>
#include <vector>

#include <glm/glm.hpp>

namespace game {

struct NarrativeShot {
    std::string id;
    float duration = 5.0f;
    std::string anchorKey = "player";
    glm::vec3 offsetPos{0.0f, 0.0f, 2.0f};    // 相对锚点偏移（Z 向上，世界坐标系米）
    glm::vec3 offsetLook{0.0f, 0.0f, 1.0f};   // 相对锚点的注视点偏移
    float moveIn = 0.0f;                      // 推近距离（沿 lookAt->pos 后退方向，负值表示起始更近）
    std::vector<std::string> subtitles;
};

struct NarrativeData {
    std::vector<NarrativeShot> openingShots;
    std::vector<NarrativeShot> endingShots;
    std::vector<std::string> spellbookTitles;
    std::vector<std::string> endingPostDialogue;
    bool loaded = false;
};

// 读取并校验 narrative.json。失败返回 false 填 error，且不改动 out（先解析到临时变量成功后再赋给 out）。
bool loadNarrativeData(const std::filesystem::path& path, NarrativeData& out, std::string& error);

// 内置默认完整台本（文件缺失时的兜底）：开场 21s（6.5+7.0+7.5），终章 56s（9+9+9+9+10+10）。
NarrativeData makeBuiltinNarrativeData();

struct NpcDialogueContext {
    bool visiting = false;
    bool clean = false;
    bool hasOrb = false;
    bool finaleDone = false;
};

// 优先级：visiting > clean(afterClean) > hasOrb(hasOrbNotClean) > finaleDone(epilogueFreeRoam) > intro。
// 注：finaleDone 与 clean 同真时返回 afterClean（该线专属复苏感谢对白优先于通用自由游对白）。
std::string chooseNpcDialogueStageKey(const NpcDialogueContext& ctx);

void runNarrativeDataSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check);

} // namespace game

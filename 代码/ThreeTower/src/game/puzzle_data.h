// puzzles.json 数据层（M3）：谜题 / 交互 / 效果的原语定义与事务式引用校验。
// 引用校验：场景与 PART/COL 经 World、反应目标与 orb 经 CombatData/MagicData、
//           锚点与 OVERLAY_* 节点经 glbscan 扫描对应场景 glb、文本 key 经 TextData。
#pragma once

#include <filesystem>
#include <string>
#include <vector>

#include "game/combat_data.h"
#include "game/magic.h"
#include "game/world.h"

namespace game {

class TextData;

// 效果原语（puzzle_data 定义与 puzzle 运行时分发共用）。
struct PuzzleEffectDef {
    std::string op;       // partMove | hideOverlay | showOverlay | disableCol | enableCol |
                          // grantOrb | diary | toast | cinematic | flag
    std::string target;   // PART 节点 / OVERLAY 节点 / part 名 / orb / 文本 key / 演出 id / flag
    float value = 1.0f;   // partMove 目标值（0..1）
    float duration = 0.0f;// partMove 补间时长 s（0 = 立即）
};

struct LinkedPartDef {
    std::string node;
    float ratio = 1.0f;   // 从风轮值换算到该部件值的比率
    bool reverse = false; // 反向（齿轮交替）
};

// counter 谜题的多目标 ±步进（S5 注水阀 +1 / 排水阀 -1）。
struct CounterStepDef {
    std::string target;   // targets.json 目标 id
    int value = 1;        // 命中时的增减量（可负）
};

struct PuzzleDef {
    std::string id;
    std::string scene;
    std::string type;             // sequence | counter | progress | interact | chain
    std::string stepAction = "ring";
    std::vector<std::string> steps;   // sequence：期望 target id 顺序
    bool resetOnWrong = true;
    float stepDelta = 0.25f;      // progress：基础反应每次增量
    float channelDelta = 0.05f;   // progress：强化通道每 tick（0.1s）增量
    int counterValue = 1;         // counter：每次命中增减值
    int counterMin = 0;
    int counterMax = 0;
    int counterGoal = -1;         // counter：计数达到该值即解开（-1 = counterMax）
    std::string counterTarget;    // counter：对应 target id
    std::vector<CounterStepDef> counterSteps;   // counter：多目标 ±步进（非空时优先于 counterValue）
    bool drivesTide = false;      // counter：计数即潮闸堡水位（会话驱动浮桥 / 存档）
    std::vector<std::string> requiresPuzzles;   // chain：依赖谜题 id
    std::vector<LinkedPartDef> linkedParts;
    std::vector<std::string> lockAfterSolvedTargets;   // D7：counter 已解后锁定（忽略反应）的目标 id
    std::vector<PuzzleEffectDef> resetEffects;
    std::vector<PuzzleEffectDef> effects;
    std::string resetTextKey;
    std::string completeTextKey;
    std::string progressLabelKey;   // sequence：HUD 进度标题文本 key（空 = ui.bell_gate）
};

struct InteractionDef {
    std::string id;
    std::string scene;
    std::string anchor;
    glm::vec3 offset{0.0f};      // 可选：相对锚点的世界偏移（引擎 Z-up 坐标）
    bool hasPosition = false;    // M6：数据化世界坐标（外景村庄 NPC / 无锚点交互点）
    glm::vec3 position{0.0f};    // outdoor：x/y 地形高度取地面；indoor：场景局部 Blender 坐标
    float radius = 2.0f;
    std::string promptKey;
    std::string dialogueKey;     // M6：可选，texts.json dialogues 对话 id
    std::string requiresPuzzle;   // 空 = 无依赖
    std::string requiresFlag;
    std::string solvePuzzle;      // 可选：交互后解开某谜题
    std::vector<PuzzleEffectDef> effects;
    std::string grantOrb;
    std::string diaryKey;
    // 可选：交互后把玩家传送到锚点 + 偏移（攀上高台等；保持当前朝向）。
    std::string teleportAnchor;
    glm::vec3 teleportOffset{0.0f};
    // D2：取宝珠后传送回当前室内场景入口（堡垒捷径；入口由 scenes.json entryAnchor 提供）。
    bool returnToEntry = false;
};

class PuzzleData {
public:
    bool load(const std::filesystem::path& dataDir, const std::filesystem::path& exportDir,
              const World& world, const CombatData& combat, const MagicData& magic,
              const TextData* texts, std::string& error);

    const std::vector<PuzzleDef>& puzzles() const { return puzzles_; }
    const std::vector<InteractionDef>& interactions() const { return interactions_; }
    const PuzzleDef* findPuzzle(const std::string& id) const;
    const InteractionDef* findInteraction(const std::string& id) const;

private:
    std::vector<PuzzleDef> puzzles_;
    std::vector<InteractionDef> interactions_;
};

} // namespace game

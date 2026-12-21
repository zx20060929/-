// 谜题运行状态机（M3）：sequence / progress / counter / interact / chain。
// 纯逻辑：输入为反应事件 / 交互，输出为效果原语（PuzzleEffect）与已解 id；由会话应用到
// 部件（补间）/ OVERLAY / 碰撞 / 宝珠 / 日记 / 文本 / 演出。
#pragma once

#include <set>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/puzzle_data.h"

namespace game {

struct PuzzleEffect {
    std::string op;
    std::string target;
    float value = 1.0f;
    float duration = 0.0f;
};

class PuzzleRuntime {
public:
    // 载入数据与已解集合；已解谜题直接置为完成态（不重发效果，进入场景时用 restoreScene）。
    // counterInit：counter 谜题的计数初值（如潮闸堡水位存档值），缺省回退 goal/min。
    void load(const PuzzleData& data, const std::set<std::string>& solved,
              const std::unordered_map<std::string, int>* counterInit = nullptr);
    // 死亡 / 重进：未解谜题进度复位（并发出其 resetEffects）；已解保留。
    void resetUnsolved(const std::set<std::string>& solved);
    // 进入场景：对已解谜题幂等重放结束效果（由会话按 restore 模式应用）。
    void restoreScene(const std::string& sceneId);

    // 反应事件分派（action 为 reactions.json 动作词，charged = 强化通道）。
    void onReaction(const std::string& targetId, const std::string& action, const std::string& sceneId,
                    bool charged);
    // 交互直接解开 interact 谜题（返回是否命中）。
    bool onInteract(const std::string& puzzleId);
    void tick(float dt);

    std::vector<PuzzleEffect> drainEffects();
    std::vector<std::string> drainSolved();

    bool loaded() const { return data_ != nullptr; }

    bool isSolved(const std::string& id) const;
    int sequenceIndex(const std::string& id) const;
    int sequenceLength(const std::string& id) const;
    float progressOf(const std::string& id) const;
    int counterOf(const std::string& id) const;

private:
    struct State {
        int defIndex = -1;
        bool solved = false;
        int seqIndex = 0;
        float progress = 0.0f;
        int counter = 0;
    };

    State* findState(const std::string& id);
    const State* findState(const std::string& id) const;
    void emitEffects(const std::vector<PuzzleEffectDef>& defs);
    void solveState(State& st);
    void propagateChains();

    const PuzzleData* data_ = nullptr;
    std::vector<State> states_;
    std::vector<PuzzleEffect> effects_;
    std::vector<std::string> solvedQueue_;
};

} // namespace game

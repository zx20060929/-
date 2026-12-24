#include "game/puzzle.h"

#include <algorithm>
#include <cmath>

namespace game {

void PuzzleRuntime::load(const PuzzleData& data, const std::set<std::string>& solved,
                         const std::unordered_map<std::string, int>* counterInit)
{
    data_ = &data;
    states_.clear();
    effects_.clear();
    solvedQueue_.clear();
    states_.reserve(data.puzzles().size());
    for (int i = 0; i < static_cast<int>(data.puzzles().size()); ++i) {
        const PuzzleDef& def = data.puzzles()[static_cast<size_t>(i)];
        State st;
        st.defIndex = i;
        st.solved = solved.find(def.id) != solved.end();
        st.seqIndex = st.solved ? static_cast<int>(def.steps.size()) : 0;
        st.progress = st.solved ? 1.0f : 0.0f;
        const int goal = def.counterGoal > 0 ? def.counterGoal : def.counterMax;
        st.counter = st.solved ? goal : def.counterMin;
        if (def.type == "counter" && counterInit) {
            auto it = counterInit->find(def.id);
            if (it != counterInit->end()) {
                st.counter = std::clamp(it->second, def.counterMin, def.counterMax);
                if (goal > 0 && st.counter >= goal) st.solved = true;
            }
        }
        states_.push_back(st);
    }
    // 存档里前置已解但 chain 缺失（异常存档 / 调试钩子）时，进场景即补解，避免链式 flag 永久缺失。
    propagateChains();
}

void PuzzleRuntime::resetUnsolved(const std::set<std::string>& solved)
{
    if (!data_) return;
    for (State& st : states_) {
        const PuzzleDef& def = data_->puzzles()[static_cast<size_t>(st.defIndex)];
        const bool nowSolved = solved.find(def.id) != solved.end();
        const bool hadProgress = st.seqIndex > 0 || st.progress > 0.0f || st.counter != def.counterMin;
        if (nowSolved) {
            st.solved = true;
            st.seqIndex = static_cast<int>(def.steps.size());
            st.progress = 1.0f;
            // counter（S5 水位）：保留当前计数（0..4），死亡重生不把水位悄悄改回 goal。
            if (def.type != "counter") st.counter = def.counterMax;
            continue;
        }
        // 未解：进度复位；若之前有进度则发出 resetEffects（风铃复位等）。
        if (hadProgress && !def.resetEffects.empty()) emitEffects(def.resetEffects);
        st.solved = false;
        st.seqIndex = 0;
        st.progress = 0.0f;
        st.counter = def.counterMin;
    }
}

void PuzzleRuntime::restoreScene(const std::string& sceneId)
{
    if (!data_) return;
    for (const State& st : states_) {
        if (!st.solved) continue;
        const PuzzleDef& def = data_->puzzles()[static_cast<size_t>(st.defIndex)];
        if (def.scene != sceneId) continue;
        emitEffects(def.effects);
    }
}

void PuzzleRuntime::emitEffects(const std::vector<PuzzleEffectDef>& defs)
{
    for (const PuzzleEffectDef& d : defs) {
        PuzzleEffect e;
        e.op = d.op;
        e.target = d.target;
        e.value = d.value;
        e.duration = d.duration;
        effects_.push_back(std::move(e));
    }
}

void PuzzleRuntime::solveState(State& st)
{
    if (st.solved) return;
    st.solved = true;
    const PuzzleDef& def = data_->puzzles()[static_cast<size_t>(st.defIndex)];
    if (def.type == "sequence") st.seqIndex = static_cast<int>(def.steps.size());
    if (def.type == "progress") st.progress = 1.0f;
    // counter：保留实际计数（可能高于 counterGoal，如水位 3/4），不再写回 goal。
    emitEffects(def.effects);
    if (!def.completeTextKey.empty()) {
        PuzzleEffect toast;
        toast.op = "toast";
        toast.target = def.completeTextKey;
        effects_.push_back(std::move(toast));
    }
    solvedQueue_.push_back(def.id);
}

void PuzzleRuntime::propagateChains()
{
    bool changed = true;
    while (changed) {
        changed = false;
        for (State& st : states_) {
            if (st.solved) continue;
            const PuzzleDef& def = data_->puzzles()[static_cast<size_t>(st.defIndex)];
            if (def.type != "chain") continue;
            bool allOk = true;
            for (const std::string& req : def.requiresPuzzles) {
                const State* rs = findState(req);
                if (!rs || !rs->solved) {
                    allOk = false;
                    break;
                }
            }
            if (allOk) {
                solveState(st);
                changed = true;
            }
        }
    }
}

void PuzzleRuntime::onReaction(const std::string& targetId, const std::string& action,
                               const std::string& sceneId, bool charged)
{
    if (!data_) return;
    for (State& st : states_) {
        const PuzzleDef& def = data_->puzzles()[static_cast<size_t>(st.defIndex)];
        if (def.scene != sceneId) continue;
        // counter（S5 水位）：已解后仍继续计数（水位可继续注 / 排，淹桥判定依赖）；
        // 其余类型已解即跳过（效果已应用且不重发）。
        if (st.solved && def.type != "counter") continue;
        // requires 依赖（如 S1_crate 需先解开 S1_lift）。
        if (!def.requiresPuzzles.empty()) {
            bool met = true;
            for (const std::string& req : def.requiresPuzzles) {
                const State* rs = findState(req);
                if (!rs || !rs->solved) {
                    met = false;
                    break;
                }
            }
            if (!met) continue;
        }

        if (def.type == "sequence") {
            if (action != def.stepAction) continue;
            const auto it = std::find(def.steps.begin(), def.steps.end(), targetId);
            if (it == def.steps.end()) continue;   // 与本谜题无关的目标
            const int index = static_cast<int>(it - def.steps.begin());
            if (index == st.seqIndex) {
                ++st.seqIndex;
                if (st.seqIndex >= static_cast<int>(def.steps.size())) {
                    solveState(st);
                }
            } else if (def.resetOnWrong) {
                // 错序：进度清零 + 复位效果（铃复位） + 提示。
                st.seqIndex = 0;
                emitEffects(def.resetEffects);
                if (!def.resetTextKey.empty()) {
                    PuzzleEffect toast;
                    toast.op = "toast";
                    toast.target = def.resetTextKey;
                    effects_.push_back(std::move(toast));
                }
            }
        } else if (def.type == "progress") {
            if (action != def.stepAction) continue;
            if (!def.steps.empty() &&
                std::find(def.steps.begin(), def.steps.end(), targetId) == def.steps.end()) {
                continue;
            }
            const float delta = charged ? def.channelDelta : def.stepDelta;
            st.progress = std::clamp(st.progress + delta, 0.0f, 1.0f);
            if (st.progress >= 1.0f - 1.0e-4f) solveState(st);
        } else if (def.type == "counter") {
            if (action != def.stepAction) continue;
            // D7：已解后锁定的目标（如 S5 注水阀）只允许补回到目标水位，不允许超过（防误触淹桥）。
            // 计算本次命中的增减量：counterSteps（多目标 ± 步进）优先，其次 counterTarget/counterValue。
            int delta = 0;
            if (!def.counterSteps.empty()) {
                bool matched = false;
                for (const CounterStepDef& cs : def.counterSteps) {
                    if (cs.target == targetId) {
                        delta = cs.value;
                        matched = true;
                        break;
                    }
                }
                if (!matched) continue;   // 与本谜题无关的目标
            } else {
                if (!def.counterTarget.empty() && def.counterTarget != targetId) continue;
                if (def.counterTarget.empty() &&
                    std::find(def.steps.begin(), def.steps.end(), targetId) == def.steps.end()) {
                    continue;
                }
                delta = def.counterValue;
            }
            const int goalNow = def.counterGoal > 0 ? def.counterGoal : def.counterMax;
            const bool lockedTarget =
                std::find(def.lockAfterSolvedTargets.begin(), def.lockAfterSolvedTargets.end(), targetId) !=
                def.lockAfterSolvedTargets.end();
            if (st.solved && lockedTarget && st.counter + delta > goalNow) continue;
            st.counter = std::clamp(st.counter + delta, def.counterMin, def.counterMax);
            // M4 修复：计数达到目标值（counterGoal，默认 counterMax）即解开——
            // 否则 counter 型谜题（水位 / 目标计数）只 clamp 计数、永远不会 solve。
            const int goal = def.counterGoal > 0 ? def.counterGoal : def.counterMax;
            if (!st.solved && st.counter >= goal) solveState(st);
        }
    }
    propagateChains();
}

bool PuzzleRuntime::onExtinguishStep(const std::string& targetId, const std::string& sceneId)
{
    if (!data_) return false;
    bool changed = false;
    for (State& st : states_) {
        const PuzzleDef& def = data_->puzzles()[static_cast<size_t>(st.defIndex)];
        if (def.scene != sceneId || def.type != "sequence" || st.solved) continue;
        const auto it = std::find(def.steps.begin(), def.steps.end(), targetId);
        if (it == def.steps.end()) continue;
        const int idx = static_cast<int>(it - def.steps.begin());
        if (idx < st.seqIndex) {
            st.seqIndex = idx;
            changed = true;
        }
    }
    return changed;
}

bool PuzzleRuntime::resetProgress(const std::string& id)
{
    State* st = findState(id);
    if (!st || st->solved) return false;
    const PuzzleDef& def = data_->puzzles()[static_cast<size_t>(st->defIndex)];
    if (def.type != "progress") return false;
    st->progress = 0.0f;
    st->seqIndex = 0;
    return true;
}

bool PuzzleRuntime::completeProgress(const std::string& id)
{
    if (!data_) return false;
    State* st = findState(id);
    if (!st || st->solved) return false;
    const PuzzleDef& def = data_->puzzles()[static_cast<size_t>(st->defIndex)];
    if (def.type != "progress") return false;
    for (const std::string& req : def.requiresPuzzles) {
        const State* rs = findState(req);
        if (!rs || !rs->solved) return false;
    }
    st->progress = 1.0f;
    solveState(*st);
    propagateChains();
    return true;
}

bool PuzzleRuntime::onInteract(const std::string& puzzleId)
{
    if (!data_) return false;
    State* st = findState(puzzleId);
    if (!st || st->solved) return false;
    const PuzzleDef& def = data_->puzzles()[static_cast<size_t>(st->defIndex)];
    if (def.type != "interact") return false;
    for (const std::string& req : def.requiresPuzzles) {
        const State* rs = findState(req);
        if (!rs || !rs->solved) return false;
    }
    solveState(*st);
    propagateChains();
    return true;
}

void PuzzleRuntime::tick(float /*dt*/)
{
    // 当前由事件驱动；保留给 M4 持续进度（水位随时间等）。
}

std::vector<PuzzleEffect> PuzzleRuntime::drainEffects()
{
    std::vector<PuzzleEffect> out;
    out.swap(effects_);
    return out;
}

std::vector<std::string> PuzzleRuntime::drainSolved()
{
    std::vector<std::string> out;
    out.swap(solvedQueue_);
    return out;
}

PuzzleRuntime::State* PuzzleRuntime::findState(const std::string& id)
{
    if (!data_) return nullptr;
    for (State& st : states_) {
        if (data_->puzzles()[static_cast<size_t>(st.defIndex)].id == id) return &st;
    }
    return nullptr;
}

const PuzzleRuntime::State* PuzzleRuntime::findState(const std::string& id) const
{
    if (!data_) return nullptr;
    for (const State& st : states_) {
        if (data_->puzzles()[static_cast<size_t>(st.defIndex)].id == id) return &st;
    }
    return nullptr;
}

bool PuzzleRuntime::isSolved(const std::string& id) const
{
    const State* st = findState(id);
    return st ? st->solved : false;
}

int PuzzleRuntime::sequenceIndex(const std::string& id) const
{
    const State* st = findState(id);
    return st ? st->seqIndex : 0;
}

int PuzzleRuntime::sequenceLength(const std::string& id) const
{
    if (!data_) return 0;
    const State* st = findState(id);
    if (!st) return 0;
    return static_cast<int>(data_->puzzles()[static_cast<size_t>(st->defIndex)].steps.size());
}

float PuzzleRuntime::progressOf(const std::string& id) const
{
    const State* st = findState(id);
    return st ? st->progress : 0.0f;
}

int PuzzleRuntime::counterOf(const std::string& id) const
{
    const State* st = findState(id);
    return st ? st->counter : 0;
}

} // namespace game

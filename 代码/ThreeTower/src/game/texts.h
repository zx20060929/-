// texts.json：字符串表 + 演出时间线（M3）。所有 UI 提示 / 字幕 / 谜题提示文本外置。
#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>
#include <vector>

#include "game/puzzle_data.h"

namespace game {

struct CinematicShotDef {
    std::string posAnchor;
    std::string lookAtAnchor;
    float moveIn = 0.0f;
    float hold = 2.0f;
    std::string textKey;
    float textDelay = 0.0f;
};

struct CinematicDef {
    std::string id;
    std::string scene;
    bool skippable = true;
    bool letterbox = true;
    std::vector<CinematicShotDef> shots;
    std::vector<PuzzleEffectDef> endEffects;   // 演出结束（或跳过后）应用的效果
};

// M6：村庄 NPC 对话（1..2 个选项；文本全部在 strings 中）与开场 / 终章字幕叙事。
struct DialogueOptionDef {
    std::string textKey;
    std::string replyKey;
};
struct DialogueDef {
    std::string id;
    std::string speakerKey;
    std::string textKey;
    std::vector<DialogueOptionDef> options;
};

// A5：情境提示（id / textKey / once 只弹一次）。
struct HintDef {
    std::string id;
    std::string textKey;
    bool once = true;
};

class TextData {
public:
    bool load(const std::filesystem::path& dataDir, std::string& error);

    bool has(const std::string& key) const;
    // 查找文本；key 不存在时返回 key 本身（便于定位缺键）。
    const std::string& get(const std::string& key) const;
    std::size_t count() const { return strings_.size(); }

    const std::vector<CinematicDef>& cinematics() const { return cinematics_; }
    const CinematicDef* findCinematic(const std::string& id) const;
    const std::vector<DialogueDef>& dialogues() const { return dialogues_; }
    const DialogueDef* findDialogue(const std::string& id) const;
    // 开场 / 终章叙事行（key 列表）；未知名称返回空。
    const std::vector<std::string>& narrative(const std::string& name) const;
    // A5：情境提示表。
    const std::vector<HintDef>& hints() const { return hints_; }
    const HintDef* findHint(const std::string& id) const;

private:
    std::unordered_map<std::string, std::string> strings_;
    std::vector<CinematicDef> cinematics_;
    std::vector<DialogueDef> dialogues_;
    std::unordered_map<std::string, std::vector<std::string>> narratives_;
    std::vector<HintDef> hints_;
};

} // namespace game

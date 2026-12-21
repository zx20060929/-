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

class TextData {
public:
    bool load(const std::filesystem::path& dataDir, std::string& error);

    bool has(const std::string& key) const;
    // 查找文本；key 不存在时返回 key 本身（便于定位缺键）。
    const std::string& get(const std::string& key) const;
    std::size_t count() const { return strings_.size(); }

    const std::vector<CinematicDef>& cinematics() const { return cinematics_; }
    const CinematicDef* findCinematic(const std::string& id) const;

private:
    std::unordered_map<std::string, std::string> strings_;
    std::vector<CinematicDef> cinematics_;
};

} // namespace game

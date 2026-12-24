// Versioned JSON save data + atomic checkpoint persistence (M1b, decision D5).
// File layout (version 2):
// {
//   "version": 2,
//   "currentScene": "outdoor" | "scene_windmill" | ...,
//   "checkpointId": "" | "ANCHOR_entry" | "ANCHOR_checkpoint_...",
//   "hpHalf": 10,
//   "progress": {
//     "solvedPuzzles": [], "orbs": [], "diaries": [], "defeatedCaptains": [], "flags": []
//   }
// }
// Version 1 saves (integer "hp" in hearts) are migrated on load: hpHalf = clamp(hp * 2, 1, 10).
#pragma once

#include <filesystem>
#include <set>
#include <string>

namespace game {

struct SaveData {
    int version = 2;
    std::string currentScene = "outdoor";
    std::string checkpointId;
    int hpHalf = 10;   // 半心单位（10 = 5 心；0.5 心伤害可精确表示）
    int tideLevel = 0;  // 潮闸堡水位 0..4（S5 注/排水阀谜题；0 = 新档/无进度）
    int tideLevelB = 0; // G5：潮闸堡副水道水位 0..4（S5 第二组注/排水阀谜题）
    std::set<std::string> solvedPuzzles;
    std::set<std::string> orbs;
    std::set<std::string> diaries;
    std::set<std::string> defeatedCaptains;
    std::set<std::string> flags;
    // C7：用户设置（随存档持久化；缺省字段兼容旧档）。
    float sensitivity = 1.0f;
    float masterVolume = 0.8f;
    float fovDeg = 45.0f;
    bool invertY = false;
};

enum class SaveLoadResult { Ok, Missing, Invalid };

SaveData defaultSave();
SaveLoadResult loadSave(const std::filesystem::path& path, SaveData& out, std::string& error);

// Writes via `<path>.tmp` + rename; creates parent directories when needed.
bool writeSaveAtomic(const std::filesystem::path& path, const SaveData& data, std::string& error);

} // namespace game

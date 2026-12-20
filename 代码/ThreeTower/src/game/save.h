// Versioned JSON save data + atomic checkpoint persistence (M1b, decision D5).
// File layout (version 1):
// {
//   "version": 1,
//   "currentScene": "outdoor" | "scene_windmill" | ...,
//   "checkpointId": "" | "ANCHOR_entry" | "ANCHOR_checkpoint_...",
//   "hp": 5,
//   "progress": {
//     "solvedPuzzles": [], "orbs": [], "diaries": [], "defeatedCaptains": [], "flags": []
//   }
// }
#pragma once

#include <filesystem>
#include <set>
#include <string>

namespace game {

struct SaveData {
    int version = 1;
    std::string currentScene = "outdoor";
    std::string checkpointId;
    int hp = 5;
    std::set<std::string> solvedPuzzles;
    std::set<std::string> orbs;
    std::set<std::string> diaries;
    std::set<std::string> defeatedCaptains;
    std::set<std::string> flags;
};

enum class SaveLoadResult { Ok, Missing, Invalid };

SaveData defaultSave();
SaveLoadResult loadSave(const std::filesystem::path& path, SaveData& out, std::string& error);

// Writes via `<path>.tmp` + rename; creates parent directories when needed.
bool writeSaveAtomic(const std::filesystem::path& path, const SaveData& data, std::string& error);

} // namespace game

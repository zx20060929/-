// Versioned JSON save data + atomic checkpoint persistence (M1b, decision D5).
// File layout (version 3):
// {
//   "version": 3,
//   "currentScene": "outdoor" | "scene_windmill" | ...,
//   "checkpointId": "" | "ANCHOR_entry" | "ANCHOR_checkpoint_...",
//   "hpHalf": 10,
//   "heartShards": 0,
//   "tideLevel": 0, "tideLevelB": 0,
//   "settings": { "sensitivity": 1, "masterVolume": 0.8, "fovDeg": 45, "invertY": false },
//   "progress": {
//     "solvedPuzzles": [], "orbs": [], "diaries": [], "defeatedCaptains": [], "flags": [],
//     "chests": []
//   }
// }
// 迁移说明：
//   v1 -> v3：整数 "hp"（整颗心）转为 hpHalf = clamp(hp * 2, 1, 10)，其余新字段取默认值。
//   v2 -> v3：直接读 hpHalf；"heartShards" 与 "progress.chests" 为可选字段，缺失即 0 / 空集。
//   加载结果一律把 version 归一为 3，因此旧档读入后下次保存即自动升级为 v3。
#pragma once

#include <filesystem>
#include <set>
#include <string>
#include <vector>

namespace game {

struct SaveData {
    int version = 4;
    std::string currentScene = "outdoor";
    std::string checkpointId;
    int hpHalf = 10;   // 半心单位（10 = 5 心；0.5 心伤害可精确表示）
    // 心之碎片「累计获得」总数 0..99。存档只存累计值，4 枚碎片 -> 1 颗额外心的兑换
    // 关系由上层 HeartShardWallet 推导（bonusHearts = heartShards / 4），避免同一进度
    // 在两处持久化而产生不一致，因此这里不再单独保存 bonusHearts。
    int heartShards = 0;
    int tideLevel = 0;  // 潮闸堡水位 0..4（S5 注/排水阀谜题；0 = 新档/无进度）
    int tideLevelB = 0; // G5：潮闸堡副水道水位 0..4（S5 第二组注/排水阀谜题）
    std::set<std::string> solvedPuzzles;
    std::set<std::string> orbs;
    std::set<std::string> diaries;
    std::set<std::string> defeatedCaptains;
    std::set<std::string> flags;
    std::set<std::string> chests; // 已开启宝箱 id（如 chest_1）；集合中存在即视为已开
    std::vector<std::string> diaryOrder; // v4：日记首次收集顺序（手记排序用；旧档缺失为空自动回退定义顺序）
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

#include "game/save.h"

#include "game/json.h"

#include <algorithm>
#include <cmath>
#include <cstdio>
#include <fstream>
#include <sstream>
#include <system_error>

#ifdef _WIN32
#ifndef NOMINMAX
#define NOMINMAX
#endif
#include <windows.h>
#endif

namespace game {

namespace {

std::string escapeJson(const std::string& s)
{
    std::string out;
    out.reserve(s.size() + 8);
    for (unsigned char c : s) {
        switch (c) {
            case '"': out += "\\\""; break;
            case '\\': out += "\\\\"; break;
            case '\b': out += "\\b"; break;
            case '\f': out += "\\f"; break;
            case '\n': out += "\\n"; break;
            case '\r': out += "\\r"; break;
            case '\t': out += "\\t"; break;
            default:
                if (c < 0x20) {
                    char buf[8];
                    std::snprintf(buf, sizeof(buf), "\\u%04x", static_cast<unsigned>(c));
                    out += buf;
                } else {
                    out.push_back(static_cast<char>(c));
                }
                break;
        }
    }
    return out;
}

void writeStringArray(std::ostringstream& os, const std::set<std::string>& items)
{
    os << "[";
    bool first = true;
    for (const std::string& s : items) {
        if (!first) os << ", ";
        first = false;
        os << "\"" << escapeJson(s) << "\"";
    }
    os << "]";
}

// 当前存档格式版本：写入端输出该版本，读取端把 v1/v2/v3 一律归一为该版本。
constexpr int kSaveVersion = 4;

// JSON 里的数字统一按 double 解析，旧档可能写成 "version": 2.0，故用容差比较而非 ==。
bool isNearInt(double value, int expected)
{
    return std::isfinite(value) && std::abs(value - static_cast<double>(expected)) <= 1.0e-6;
}

bool readStringArray(const json::Value& parent, const char* key, std::set<std::string>& out,
                     std::string& error)
{
    const json::Value* v = parent.find(key);
    if (!v) return true;
    if (!v->isArray()) {
        error = std::string("progress.") + key + " must be an array";
        return false;
    }
    out.clear();
    for (const json::Value& item : v->array) {
        if (!item.isString()) {
            error = std::string("progress.") + key + " items must be strings";
            return false;
        }
        out.insert(item.string);
    }
    return true;
}

} // namespace

SaveData defaultSave()
{
    return SaveData{};
}

SaveLoadResult loadSave(const std::filesystem::path& path, SaveData& out, std::string& error)
{
    error.clear();
    out = defaultSave();
    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) return SaveLoadResult::Missing;

    std::ifstream in(path, std::ios::binary);
    if (!in) {
        error = "cannot open save file: " + path.string();
        return SaveLoadResult::Invalid;
    }
    std::ostringstream ss;
    ss << in.rdbuf();
    if (!in.good() && !in.eof()) {
        error = "cannot read save file";
        return SaveLoadResult::Invalid;
    }

    json::Value root;
    std::string jerr;
    if (!json::parse(ss.str(), root, jerr)) {
        error = "save JSON parse error: " + jerr;
        return SaveLoadResult::Invalid;
    }
    if (!root.isObject()) {
        error = "save root must be an object";
        return SaveLoadResult::Invalid;
    }
    const json::Value* ver = root.find("version");
    if (!ver || !ver->isNumber()) {
        error = "save missing numeric version";
        return SaveLoadResult::Invalid;
    }
    // 先做有限性与范围判断，再转换整数，避免 1e300 等有限大数转 int 的未定义行为。
    // 接受 1 / 2 / 3 三档：v1 走 hp -> hpHalf 迁移，v2 走新增字段缺省迁移，统一升级为 v3。
    if (!std::isfinite(ver->number) || (!isNearInt(ver->number, 1) && !isNearInt(ver->number, 2) &&
                                        !isNearInt(ver->number, 3) && !isNearInt(ver->number, kSaveVersion))) {
        error = "unsupported save version: " + std::to_string(ver->number);
        return SaveLoadResult::Invalid;
    }
    const bool v1 = isNearInt(ver->number, 1);
    const json::Value* scene = root.find("currentScene");
    if (!scene || !scene->isString() || scene->string.empty()) {
        error = "save missing currentScene";
        return SaveLoadResult::Invalid;
    }
    const json::Value* checkpoint = root.find("checkpointId");
    if (!checkpoint || !checkpoint->isString()) {
        error = "save missing checkpointId";
        return SaveLoadResult::Invalid;
    }

    SaveData data;
    if (v1) {
        // v1 -> v3 迁移：hp 为整颗心，转为半心（1..10）。
        const json::Value* hp = root.find("hp");
        if (!hp || !hp->isNumber()) {
            error = "save missing hp";
            return SaveLoadResult::Invalid;
        }
        if (!std::isfinite(hp->number) || hp->number < 1.0 || hp->number > 99.0) {
            error = "save hp out of range";
            return SaveLoadResult::Invalid;
        }
        const int hpValue = static_cast<int>(hp->number + 0.5);
        if (std::abs(hp->number - static_cast<double>(hpValue)) > 1.0e-6) {
            error = "save hp out of range";
            return SaveLoadResult::Invalid;
        }
        data.hpHalf = std::min(std::max(hpValue * 2, 1), 10);
    } else {
        const json::Value* hpHalf = root.find("hpHalf");
        if (!hpHalf || !hpHalf->isNumber()) {
            error = "save missing hpHalf";
            return SaveLoadResult::Invalid;
        }
        if (!std::isfinite(hpHalf->number) || hpHalf->number < 1.0 || hpHalf->number > 20.0) {
            error = "save hpHalf out of range";
            return SaveLoadResult::Invalid;
        }
        const int halfValue = static_cast<int>(hpHalf->number + 0.5);
        if (std::abs(hpHalf->number - static_cast<double>(halfValue)) > 1.0e-6) {
            error = "save hpHalf out of range";
            return SaveLoadResult::Invalid;
        }
        data.hpHalf = halfValue;
    }
    // 读到的可能是 v1/v2/v3，一律归一为当前版本 3：新增字段缺失时保持默认值即完成迁移。
    data.version = kSaveVersion;
    data.currentScene = scene->string;
    data.checkpointId = checkpoint->string;
    // v3 新增：累计获得的心之碎片（可选，v1/v2 存档缺失时按 0 处理）。
    if (const json::Value* shards = root.find("heartShards")) {
        if (!shards->isNumber() || !std::isfinite(shards->number) || shards->number < 0.0 ||
            shards->number > 99.0 || std::floor(shards->number) != shards->number) {
            error = "save heartShards out of range";
            return SaveLoadResult::Invalid;
        }
        data.heartShards = static_cast<int>(shards->number);
    }
    if (const json::Value* tide = root.find("tideLevel")) {
        if (!tide->isNumber() || !std::isfinite(tide->number) || tide->number < 0.0 || tide->number > 4.0 ||
            std::floor(tide->number) != tide->number) {
            error = "save tideLevel out of range";
            return SaveLoadResult::Invalid;
        }
        data.tideLevel = static_cast<int>(tide->number);
    }
    if (const json::Value* tideB = root.find("tideLevelB")) {
        if (!tideB->isNumber() || !std::isfinite(tideB->number) || tideB->number < 0.0 ||
            tideB->number > 4.0 || std::floor(tideB->number) != tideB->number) {
            error = "save tideLevelB out of range";
            return SaveLoadResult::Invalid;
        }
        data.tideLevelB = static_cast<int>(tideB->number);
    }
    // C7：可选 settings 对象（旧档缺失时用默认值）。
    if (const json::Value* st = root.find("settings")) {
        if (!st->isObject()) {
            error = "save settings must be an object";
            return SaveLoadResult::Invalid;
        }
        auto readOptFloat = [&](const char* key, float& out, float lo, float hi) -> bool {
            const json::Value* v = st->find(key);
            if (!v) return true;
            if (!v->isNumber() || !std::isfinite(v->number) || v->number < lo || v->number > hi) {
                error = std::string("save settings.") + key + " out of range";
                return false;
            }
            out = static_cast<float>(v->number);
            return true;
        };
        if (!readOptFloat("sensitivity", data.sensitivity, 0.3f, 2.5f) ||
            !readOptFloat("masterVolume", data.masterVolume, 0.0f, 1.0f) ||
            !readOptFloat("fovDeg", data.fovDeg, 30.0f, 75.0f)) {
            return SaveLoadResult::Invalid;
        }
        if (const json::Value* inv = st->find("invertY")) {
            if (!inv->isBool()) {
                error = "save settings.invertY must be a bool";
                return SaveLoadResult::Invalid;
            }
            data.invertY = inv->boolean;
        }
    }
    const json::Value* progress = root.find("progress");
    if (progress) {
        if (!progress->isObject()) {
            error = "save progress must be an object";
            return SaveLoadResult::Invalid;
        }
        if (!readStringArray(*progress, "solvedPuzzles", data.solvedPuzzles, error) ||
            !readStringArray(*progress, "orbs", data.orbs, error) ||
            !readStringArray(*progress, "diaries", data.diaries, error) ||
            !readStringArray(*progress, "defeatedCaptains", data.defeatedCaptains, error) ||
            !readStringArray(*progress, "flags", data.flags, error) ||
            // v3 新增：已开启宝箱；v1/v2 存档没有该键时保持空集（即全部未开启）。
            !readStringArray(*progress, "chests", data.chests, error)) {
            return SaveLoadResult::Invalid;
        }
        // v4：可选 diaryOrder 数组（v1–v3 缺失保持空；非字符串元素报坏档）。
        if (const json::Value* dob = progress->find("diaryOrder")) {
            if (!dob->isArray()) {
                error = "save progress.diaryOrder must be an array";
                return SaveLoadResult::Invalid;
            }
            for (const json::Value& e : dob->array) {
                if (!e.isString()) {
                    error = "save progress.diaryOrder entries must be strings";
                    return SaveLoadResult::Invalid;
                }
                data.diaryOrder.push_back(e.string);
            }
        }
    }
    out = std::move(data);
    return SaveLoadResult::Ok;
}

bool writeSaveAtomic(const std::filesystem::path& path, const SaveData& data, std::string& error)
{
    error.clear();
    std::error_code ec;
    const std::filesystem::path parent = path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            error = "create save directory failed: " + ec.message();
            return false;
        }
    }

    std::ostringstream os;
    os << "{\n";
    // 正常写出即当前格式版本 3（与 SaveData::version 默认值、loadSave 归一结果一致）；
    // 取 max 是为了让调用方显式指定的更高版本原样落盘，自检才能构造「不受支持的版本」并验证拒绝路径。
    os << "  \"version\": " << std::max(data.version, kSaveVersion) << ",\n";
    os << "  \"currentScene\": \"" << escapeJson(data.currentScene) << "\",\n";
    os << "  \"checkpointId\": \"" << escapeJson(data.checkpointId) << "\",\n";
    os << "  \"hpHalf\": " << data.hpHalf << ",\n";
    os << "  \"heartShards\": " << std::min(std::max(data.heartShards, 0), 99) << ",\n";
    os << "  \"tideLevel\": " << std::min(std::max(data.tideLevel, 0), 4) << ",\n";
    os << "  \"tideLevelB\": " << std::min(std::max(data.tideLevelB, 0), 4) << ",\n";
    os << "  \"settings\": {\"sensitivity\": " << data.sensitivity
       << ", \"masterVolume\": " << data.masterVolume << ", \"fovDeg\": " << data.fovDeg
       << ", \"invertY\": " << (data.invertY ? "true" : "false") << "},\n";
    os << "  \"progress\": {\n";
    os << "    \"solvedPuzzles\": "; writeStringArray(os, data.solvedPuzzles); os << ",\n";
    os << "    \"orbs\": "; writeStringArray(os, data.orbs); os << ",\n";
    os << "    \"diaries\": "; writeStringArray(os, data.diaries); os << ",\n";
    os << "    \"defeatedCaptains\": "; writeStringArray(os, data.defeatedCaptains); os << ",\n";
    os << "    \"flags\": "; writeStringArray(os, data.flags); os << ",\n";
    os << "    \"diaryOrder\": "; os << "["; bool firstDo = true; for (const auto& dk : data.diaryOrder) { if (!firstDo) os << ", "; firstDo = false; os << "\"" << escapeJson(dk) << "\""; } os << "],\n";
    os << "    \"chests\": "; writeStringArray(os, data.chests); os << "\n";
    os << "  }\n";
    os << "}\n";

    std::filesystem::path tmp = path;
    tmp += L".tmp";
    {
        std::ofstream out(tmp, std::ios::binary | std::ios::trunc);
        if (!out) {
            error = "cannot open temp save file: " + tmp.string();
            return false;
        }
        const std::string text = os.str();
        out.write(text.data(), static_cast<std::streamsize>(text.size()));
        out.flush();
        if (!out) {
            error = "cannot write temp save file";
            out.close();
            std::filesystem::remove(tmp, ec);
            return false;
        }
    }

#ifdef _WIN32
    // The temp file is a sibling of the destination, so this is a same-volume replace.
    // Never delete the only valid save before the replacement has succeeded.
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD winError = GetLastError();
        std::error_code cleanupError;
        std::filesystem::remove(tmp, cleanupError);
        error = "replace temp save failed: Windows error " + std::to_string(static_cast<unsigned long>(winError));
        return false;
    }
#else
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::error_code cleanupError;
        std::filesystem::remove(tmp, cleanupError);
        error = "rename temp save failed: " + ec.message();
        return false;
    }
#endif
    return true;
}

} // namespace game

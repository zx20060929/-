#include "game/texts.h"

#include "game/json.h"

#include <cmath>

namespace game {

bool TextData::load(const std::filesystem::path& dataDir, std::string& error)
{
    error.clear();
    TextData candidate;
    json::Value root;
    if (!json::parseFile(dataDir / "texts.json", root, error)) {
        error = "texts.json: " + error;
        return false;
    }
    if (!root.isObject()) {
        error = "texts.json: root must be an object";
        return false;
    }
    const json::Value* version = root.find("schema_version");
    if (!version || !version->isNumber() || std::fabs(version->number - 1.0) > 1.0e-6) {
        error = "texts.json: schema_version must be 1";
        return false;
    }
    const json::Value* id = root.find("id");
    if (!id || !id->isString() || id->string != "texts") {
        error = "texts.json: id must be 'texts'";
        return false;
    }
    const json::Value* strings = root.find("strings");
    if (!strings || !strings->isObject()) {
        error = "texts.json: missing 'strings' object";
        return false;
    }
    for (const auto& kv : strings->object) {
        if (kv.first.empty()) {
            error = "texts.json: empty string key";
            return false;
        }
        if (!kv.second.isString()) {
            error = "texts.json: string value for '" + kv.first + "' must be a string";
            return false;
        }
        candidate.strings_[kv.first] = kv.second.string;
    }
    if (candidate.strings_.empty()) {
        error = "texts.json: 'strings' must not be empty";
        return false;
    }
    *this = std::move(candidate);
    return true;
}

bool TextData::has(const std::string& key) const
{
    return strings_.find(key) != strings_.end();
}

const std::string& TextData::get(const std::string& key) const
{
    auto it = strings_.find(key);
    if (it != strings_.end()) return it->second;
    return key;
}

} // namespace game

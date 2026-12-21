// texts.json 字符串表（M3 提前引入）：所有 UI 提示 / 字幕 / 谜题提示文本外置。
// 演出时间线（cinematics）在 M3a 演出系统步骤扩展。
#pragma once

#include <filesystem>
#include <string>
#include <unordered_map>

namespace game {

class TextData {
public:
    bool load(const std::filesystem::path& dataDir, std::string& error);

    bool has(const std::string& key) const;
    // 查找文本；key 不存在时返回 key 本身（便于定位缺键）。
    const std::string& get(const std::string& key) const;
    std::size_t count() const { return strings_.size(); }

private:
    std::unordered_map<std::string, std::string> strings_;
};

} // namespace game

// Minimal JSON DOM parser for gameplay data, terrain metadata and save files.
// Self-contained (no third-party download); UTF-8 strings pass through unchanged.
#pragma once

#include <cstddef>
#include <filesystem>
#include <string>
#include <string_view>
#include <utility>
#include <vector>

namespace game::json {

struct Value {
    enum class Type { Null, Bool, Number, String, Array, Object };

    Type type = Type::Null;
    bool boolean = false;
    double number = 0.0;
    std::string string;
    std::vector<Value> array;
    std::vector<std::pair<std::string, Value>> object;

    bool isNull() const { return type == Type::Null; }
    bool isBool() const { return type == Type::Bool; }
    bool isNumber() const { return type == Type::Number; }
    bool isString() const { return type == Type::String; }
    bool isArray() const { return type == Type::Array; }
    bool isObject() const { return type == Type::Object; }

    // Object lookup; returns nullptr when missing or when this is not an object.
    const Value* find(std::string_view key) const;

    double numberOr(double fallback) const { return isNumber() ? number : fallback; }
    std::string stringOr(std::string_view fallback = {}) const
    {
        return isString() ? string : std::string(fallback);
    }
    bool boolOr(bool fallback) const { return isBool() ? boolean : fallback; }
};

// Parses a complete JSON document. On failure `error` holds "line:col: message".
bool parse(std::string_view text, Value& out, std::string& error);
bool parseFile(const std::filesystem::path& path, Value& out, std::string& error);

} // namespace game::json

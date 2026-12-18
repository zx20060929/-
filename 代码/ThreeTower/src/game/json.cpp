#include "game/json.h"

#include <cerrno>
#include <cmath>
#include <cstdlib>
#include <fstream>
#include <limits>
#include <string>

namespace game::json {

const Value* Value::find(std::string_view key) const
{
    if (type != Type::Object) return nullptr;
    for (const auto& kv : object)
        if (kv.first == key) return &kv.second;
    return nullptr;
}

namespace {

constexpr int kMaxDepth = 64;

class Parser {
public:
    explicit Parser(std::string_view text) : text_(text) {}

    bool parseDocument(Value& out, std::string& error)
    {
        skipBom();
        skipWhitespace();
        if (!parseValue(out, 0)) { error = describe(); return false; }
        skipWhitespace();
        if (pos_ != text_.size()) {
            fail("unexpected trailing characters");
            error = describe();
            return false;
        }
        return true;
    }

private:
    std::string_view text_;
    std::size_t pos_ = 0;
    std::string error_;

    void fail(const char* message)
    {
        if (!error_.empty()) return;
        std::size_t line = 1, col = 1;
        for (std::size_t i = 0; i < pos_ && i < text_.size(); ++i) {
            if (text_[i] == '\n') { ++line; col = 1; } else { ++col; }
        }
        error_ = std::to_string(line) + ":" + std::to_string(col) + ": " + message;
    }

    std::string describe() const { return error_.empty() ? std::string("invalid JSON") : error_; }

    void skipBom()
    {
        if (text_.size() >= 3 && static_cast<unsigned char>(text_[0]) == 0xEF &&
            static_cast<unsigned char>(text_[1]) == 0xBB && static_cast<unsigned char>(text_[2]) == 0xBF)
            pos_ = 3;
    }

    void skipWhitespace()
    {
        while (pos_ < text_.size()) {
            char c = text_[pos_];
            if (c == ' ' || c == '\t' || c == '\n' || c == '\r') ++pos_;
            else break;
        }
    }

    bool consume(char expected)
    {
        if (pos_ < text_.size() && text_[pos_] == expected) { ++pos_; return true; }
        return false;
    }

    bool parseValue(Value& out, int depth)
    {
        if (depth > kMaxDepth) { fail("nesting too deep"); return false; }
        skipWhitespace();
        if (pos_ >= text_.size()) { fail("unexpected end of input"); return false; }
        char c = text_[pos_];
        switch (c) {
            case '{': return parseObject(out, depth);
            case '[': return parseArray(out, depth);
            case '"':
                out = Value{};
                out.type = Value::Type::String;
                return parseString(out.string);
            case 't':
                if (text_.substr(pos_, 4) == "true") { pos_ += 4; out = Value{}; out.type = Value::Type::Bool; out.boolean = true; return true; }
                fail("invalid literal"); return false;
            case 'f':
                if (text_.substr(pos_, 5) == "false") { pos_ += 5; out = Value{}; out.type = Value::Type::Bool; out.boolean = false; return true; }
                fail("invalid literal"); return false;
            case 'n':
                if (text_.substr(pos_, 4) == "null") { pos_ += 4; out = Value{}; out.type = Value::Type::Null; return true; }
                fail("invalid literal"); return false;
            default:
                if (c == '-' || (c >= '0' && c <= '9')) return parseNumber(out);
                fail("unexpected character");
                return false;
        }
    }

    bool parseObject(Value& out, int depth)
    {
        out = Value{};
        out.type = Value::Type::Object;
        ++pos_; // '{'
        skipWhitespace();
        if (consume('}')) return true;
        for (;;) {
            skipWhitespace();
            if (pos_ >= text_.size() || text_[pos_] != '"') { fail("expected object key"); return false; }
            std::string key;
            if (!parseString(key)) return false;
            skipWhitespace();
            if (!consume(':')) { fail("expected ':' after object key"); return false; }
            Value value;
            if (!parseValue(value, depth + 1)) return false;
            out.object.emplace_back(std::move(key), std::move(value));
            skipWhitespace();
            if (consume(',')) continue;
            if (consume('}')) return true;
            fail("expected ',' or '}' in object");
            return false;
        }
    }

    bool parseArray(Value& out, int depth)
    {
        out = Value{};
        out.type = Value::Type::Array;
        ++pos_; // '['
        skipWhitespace();
        if (consume(']')) return true;
        for (;;) {
            Value value;
            if (!parseValue(value, depth + 1)) return false;
            out.array.push_back(std::move(value));
            skipWhitespace();
            if (consume(',')) continue;
            if (consume(']')) return true;
            fail("expected ',' or ']' in array");
            return false;
        }
    }

    static int hexValue(char c)
    {
        if (c >= '0' && c <= '9') return c - '0';
        if (c >= 'a' && c <= 'f') return c - 'a' + 10;
        if (c >= 'A' && c <= 'F') return c - 'A' + 10;
        return -1;
    }

    bool parseHex4(unsigned& out)
    {
        if (pos_ + 4 > text_.size()) { fail("truncated \\u escape"); return false; }
        unsigned v = 0;
        for (int i = 0; i < 4; ++i) {
            int h = hexValue(text_[pos_ + static_cast<std::size_t>(i)]);
            if (h < 0) { fail("invalid \\u escape"); return false; }
            v = (v << 4) | static_cast<unsigned>(h);
        }
        pos_ += 4;
        out = v;
        return true;
    }

    static void appendUtf8(std::string& out, unsigned cp)
    {
        if (cp <= 0x7F) {
            out.push_back(static_cast<char>(cp));
        } else if (cp <= 0x7FF) {
            out.push_back(static_cast<char>(0xC0 | (cp >> 6)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else if (cp <= 0xFFFF) {
            out.push_back(static_cast<char>(0xE0 | (cp >> 12)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        } else {
            out.push_back(static_cast<char>(0xF0 | (cp >> 18)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 12) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | ((cp >> 6) & 0x3F)));
            out.push_back(static_cast<char>(0x80 | (cp & 0x3F)));
        }
    }

    bool parseString(std::string& out)
    {
        if (pos_ >= text_.size() || text_[pos_] != '"') { fail("expected string"); return false; }
        ++pos_; // opening quote
        out.clear();
        while (pos_ < text_.size()) {
            unsigned char c = static_cast<unsigned char>(text_[pos_++]);
            if (c == '"') return true;
            if (c < 0x20) { fail("control character in string"); return false; }
            if (c != '\\') { out.push_back(static_cast<char>(c)); continue; }
            if (pos_ >= text_.size()) { fail("truncated escape"); return false; }
            char esc = text_[pos_++];
            switch (esc) {
                case '"': out.push_back('"'); break;
                case '\\': out.push_back('\\'); break;
                case '/': out.push_back('/'); break;
                case 'b': out.push_back('\b'); break;
                case 'f': out.push_back('\f'); break;
                case 'n': out.push_back('\n'); break;
                case 'r': out.push_back('\r'); break;
                case 't': out.push_back('\t'); break;
                case 'u': {
                    unsigned cp = 0;
                    if (!parseHex4(cp)) return false;
                    if (cp >= 0xD800 && cp <= 0xDBFF) {
                        if (pos_ + 2 > text_.size() || text_[pos_] != '\\' || text_[pos_ + 1] != 'u') {
                            fail("missing low surrogate");
                            return false;
                        }
                        pos_ += 2;
                        unsigned low = 0;
                        if (!parseHex4(low)) return false;
                        if (low < 0xDC00 || low > 0xDFFF) { fail("invalid low surrogate"); return false; }
                        cp = 0x10000 + ((cp - 0xD800) << 10) + (low - 0xDC00);
                    } else if (cp >= 0xDC00 && cp <= 0xDFFF) {
                        fail("unexpected low surrogate");
                        return false;
                    }
                    appendUtf8(out, cp);
                    break;
                }
                default: fail("invalid escape"); return false;
            }
        }
        fail("unterminated string");
        return false;
    }

    bool parseNumber(Value& out)
    {
        const std::size_t start = pos_;
        if (pos_ < text_.size() && text_[pos_] == '-') ++pos_;
        if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') { fail("invalid number"); return false; }
        if (text_[pos_] == '0') {
            ++pos_;
        } else {
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        if (pos_ < text_.size() && text_[pos_] == '.') {
            ++pos_;
            if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') { fail("invalid number fraction"); return false; }
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        if (pos_ < text_.size() && (text_[pos_] == 'e' || text_[pos_] == 'E')) {
            ++pos_;
            if (pos_ < text_.size() && (text_[pos_] == '+' || text_[pos_] == '-')) ++pos_;
            if (pos_ >= text_.size() || text_[pos_] < '0' || text_[pos_] > '9') { fail("invalid number exponent"); return false; }
            while (pos_ < text_.size() && text_[pos_] >= '0' && text_[pos_] <= '9') ++pos_;
        }
        const std::string token(text_.substr(start, pos_ - start));
        errno = 0;
        char* end = nullptr;
        const double v = std::strtod(token.c_str(), &end);
        if (end != token.c_str() + token.size() || !std::isfinite(v)) { fail("number out of range"); return false; }
        out = Value{};
        out.type = Value::Type::Number;
        out.number = v;
        return true;
    }
};

} // namespace

bool parse(std::string_view text, Value& out, std::string& error)
{
    error.clear();
    Parser parser(text);
    return parser.parseDocument(out, error);
}

bool parseFile(const std::filesystem::path& path, Value& out, std::string& error)
{
    error.clear();
    std::ifstream in(path, std::ios::binary);
    if (!in) { error = "cannot open file: " + path.filename().string(); return false; }
    in.seekg(0, std::ios::end);
    const std::streamoff size = in.tellg();
    if (size < 0) { error = "cannot read file: " + path.filename().string(); return false; }
    if (static_cast<unsigned long long>(size) > 8ull * 1024ull * 1024ull) {
        error = "file too large (>8MB): " + path.filename().string();
        return false;
    }
    in.seekg(0, std::ios::beg);
    std::string text(static_cast<std::size_t>(size), '\0');
    if (size > 0 && !in.read(&text[0], size)) { error = "read failed: " + path.filename().string(); return false; }
    if (!parse(text, out, error)) {
        error = path.filename().string() + ": " + error;
        return false;
    }
    return true;
}

} // namespace game::json

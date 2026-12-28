#include "game/settings.h"

#include "game/json.h"

#include <algorithm>
#include <cmath>
#include <fstream>
#include <iomanip>
#include <limits>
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

float clampFiniteOrDefault(float value, float lo, float hi, float fallback)
{
    if (!std::isfinite(value)) return fallback;
    return std::clamp(value, lo, hi);
}

void assignClampedFloat(const json::Value& root, const char* key, float lo, float hi, float& field)
{
    const json::Value* v = root.find(key);
    if (!v || !v->isNumber() || !std::isfinite(v->number)) return;
    // 先在 double 域夹紧再转 float，避免 1e300 之类有限大数转成 float 溢出成 Inf。
    field = static_cast<float>(std::clamp(v->number, static_cast<double>(lo), static_cast<double>(hi)));
}

void assignInt(const json::Value& root, const char* key, double lo, double hi, int& field)
{
    const json::Value* v = root.find(key);
    if (!v || !v->isNumber() || !std::isfinite(v->number)) return;
    field = static_cast<int>(std::lround(std::clamp(v->number, lo, hi)));
}

void assignBool(const json::Value& root, const char* key, bool& field)
{
    const json::Value* v = root.find(key);
    if (!v || !v->isBool()) return;
    field = v->boolean;
}

std::string settingsToJson(const GameSettings& s)
{
    std::ostringstream os;
    os << std::setprecision(std::numeric_limits<float>::max_digits10);
    os << "{\n";
    os << "  \"sensitivity\": " << s.sensitivity << ",\n";
    os << "  \"masterVolume\": " << s.masterVolume << ",\n";
    os << "  \"musicVolume\": " << s.musicVolume << ",\n";
    os << "  \"sfxVolume\": " << s.sfxVolume << ",\n";
    os << "  \"ambienceVolume\": " << s.ambienceVolume << ",\n";
    os << "  \"fovDeg\": " << s.fovDeg << ",\n";
    os << "  \"invertY\": " << (s.invertY ? "true" : "false") << ",\n";
    os << "  \"quality\": " << s.quality << ",\n";
    os << "  \"resolutionIndex\": " << s.resolutionIndex << ",\n";
    os << "  \"fullscreen\": " << (s.fullscreen ? "true" : "false") << ",\n";
    os << "  \"disableShake\": " << (s.disableShake ? "true" : "false") << ",\n";
    os << "  \"disableFlashAndCamMotion\": " << (s.disableFlashAndCamMotion ? "true" : "false") << ",\n";
    os << "  \"showFps\": " << (s.showFps ? "true" : "false") << ",\n";
    os << "  \"puzzleHints\": " << (s.puzzleHints ? "true" : "false") << ",\n";
    os << "  \"showBottomHints\": " << (s.showBottomHints ? "true" : "false") << ",\n";
    os << "  \"showCompass\": " << (s.showCompass ? "true" : "false") << "\n";
    os << "}\n";
    return os.str();
}

bool sameSettings(const GameSettings& a, const GameSettings& b)
{
    auto nearVal = [](float x, float y) { return std::abs(x - y) <= 1.0e-5f; };
    return nearVal(a.sensitivity, b.sensitivity) &&
           nearVal(a.masterVolume, b.masterVolume) &&
           nearVal(a.musicVolume, b.musicVolume) &&
           nearVal(a.sfxVolume, b.sfxVolume) &&
           nearVal(a.ambienceVolume, b.ambienceVolume) &&
           nearVal(a.fovDeg, b.fovDeg) &&
           a.invertY == b.invertY &&
           a.quality == b.quality &&
           a.resolutionIndex == b.resolutionIndex &&
           a.fullscreen == b.fullscreen &&
           a.disableShake == b.disableShake &&
           a.disableFlashAndCamMotion == b.disableFlashAndCamMotion &&
           a.showFps == b.showFps &&
           a.puzzleHints == b.puzzleHints &&
           a.showBottomHints == b.showBottomHints &&
           a.showCompass == b.showCompass;
}

float nonNegativeFinite(float v)
{
    return (std::isfinite(v) && v > 0.0f) ? v : 0.0f;
}

bool writeTextFile(const std::filesystem::path& path, const std::string& text)
{
    std::ofstream out(path, std::ios::binary | std::ios::trunc);
    if (!out) return false;
    out.write(text.data(), static_cast<std::streamsize>(text.size()));
    out.flush();
    return static_cast<bool>(out);
}

} // namespace

void GameSettings::clampAll()
{
    const GameSettings def = defaultSettings();
    sensitivity = clampFiniteOrDefault(sensitivity, 0.3f, 2.5f, def.sensitivity);
    masterVolume = clampFiniteOrDefault(masterVolume, 0.0f, 1.0f, def.masterVolume);
    musicVolume = clampFiniteOrDefault(musicVolume, 0.0f, 1.0f, def.musicVolume);
    sfxVolume = clampFiniteOrDefault(sfxVolume, 0.0f, 1.0f, def.sfxVolume);
    ambienceVolume = clampFiniteOrDefault(ambienceVolume, 0.0f, 1.0f, def.ambienceVolume);
    fovDeg = clampFiniteOrDefault(fovDeg, 35.0f, 65.0f, def.fovDeg);
    quality = std::clamp(quality, 0, 2);
    resolutionIndex = std::clamp(resolutionIndex, 0, 2);
}

GameSettings defaultSettings()
{
    return GameSettings{};
}

bool loadSettings(const std::filesystem::path& path, GameSettings& out, std::string& error)
{
    out = defaultSettings();
    error.clear();

    std::error_code ec;
    if (!std::filesystem::exists(path, ec)) {
        // 首次运行无设置文件属于正常情况：返回 false、out 默认、error 留空。
        return false;
    }

    json::Value root;
    std::string jerr;
    if (!json::parseFile(path, root, jerr)) {
        error = "settings JSON parse error: " + jerr;
        return false;
    }
    if (!root.isObject()) {
        error = "settings root must be an object";
        return false;
    }

    GameSettings data = defaultSettings();
    assignClampedFloat(root, "sensitivity", 0.3, 2.5, data.sensitivity);
    assignClampedFloat(root, "masterVolume", 0.0, 1.0, data.masterVolume);
    assignClampedFloat(root, "musicVolume", 0.0, 1.0, data.musicVolume);
    assignClampedFloat(root, "sfxVolume", 0.0, 1.0, data.sfxVolume);
    assignClampedFloat(root, "ambienceVolume", 0.0, 1.0, data.ambienceVolume);
    assignClampedFloat(root, "fovDeg", 35.0, 65.0, data.fovDeg);
    assignBool(root, "invertY", data.invertY);
    assignInt(root, "quality", 0.0, 2.0, data.quality);
    assignInt(root, "resolutionIndex", 0.0, 2.0, data.resolutionIndex);
    assignBool(root, "fullscreen", data.fullscreen);
    assignBool(root, "disableShake", data.disableShake);
    assignBool(root, "disableFlashAndCamMotion", data.disableFlashAndCamMotion);
    assignBool(root, "showFps", data.showFps);
    assignBool(root, "puzzleHints", data.puzzleHints);
    assignBool(root, "showBottomHints", data.showBottomHints);
    assignBool(root, "showCompass", data.showCompass);
    data.clampAll();

    out = data;
    return true;
}

bool saveSettingsAtomic(const std::filesystem::path& path, GameSettings data, std::string& error)
{
    error.clear();
    data.clampAll();

    std::error_code ec;
    const std::filesystem::path parent = path.parent_path();
    if (!parent.empty()) {
        std::filesystem::create_directories(parent, ec);
        if (ec) {
            error = "create settings directory failed: " + ec.message();
            return false;
        }
    }

    std::filesystem::path tmp = path;
    tmp += L".tmp";
    const std::string text = settingsToJson(data);
    if (!writeTextFile(tmp, text)) {
        std::filesystem::remove(tmp, ec);
        error = "cannot write temp settings file: " + tmp.string();
        return false;
    }

#ifdef _WIN32
    // 同目录临时文件，保证同卷原子替换；绝不先删除唯一有效目标文件。
    if (!MoveFileExW(tmp.c_str(), path.c_str(), MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)) {
        const DWORD winError = GetLastError();
        std::error_code cleanupError;
        std::filesystem::remove(tmp, cleanupError);
        error = "replace temp settings failed: Windows error " +
                std::to_string(static_cast<unsigned long>(winError));
        return false;
    }
#else
    std::filesystem::rename(tmp, path, ec);
    if (ec) {
        std::error_code cleanupError;
        std::filesystem::remove(tmp, cleanupError);
        error = "rename temp settings failed: " + ec.message();
        return false;
    }
#endif
    return true;
}

void SettingsDebounce::markDirty(float delaySeconds)
{
    dirty_ = true;
    timer_ = (std::isfinite(delaySeconds) && delaySeconds > 0.0f) ? delaySeconds : 0.0f;
}

bool SettingsDebounce::tick(float dt)
{
    if (!dirty_) return false;
    timer_ -= dt;
    if (timer_ <= 0.0f) {
        dirty_ = false;
        timer_ = 0.0f;
        return true;
    }
    return false;
}

float computeBusGain(float master, float busVolume, float localAttenuation, float duck)
{
    return nonNegativeFinite(master) * nonNegativeFinite(busVolume) *
           nonNegativeFinite(localAttenuation) * nonNegativeFinite(duck);
}

bool gamepadEnabledDefault()
{
    return false;
}

void runSettingsSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check)
{
    constexpr const char* kGroup = "EXP/UIAudioSave";
    const std::filesystem::path dir =
        std::filesystem::temp_directory_path() / "threetower_exp_settings_selftest";
    std::error_code ec;
    std::filesystem::remove_all(dir, ec);
    std::filesystem::create_directories(dir, ec);
    const std::filesystem::path file = dir / "settings.json";
    std::string err;

    // 1. 默认设置全部在合法范围内且 clampAll 不改动默认值。
    {
        GameSettings d = defaultSettings();
        const GameSettings before = d;
        d.clampAll();
        check(sameSettings(d, before) && d.sensitivity == 1.0f && d.quality == 2 && d.resolutionIndex == 0,
              kGroup, "settings: defaults valid and clamp-stable");
    }

    // 2. 文件不存在：返回 false、out 为默认、error 留空。
    {
        GameSettings out;
        out.masterVolume = 0.1f;
        const bool ok = loadSettings(dir / "missing.json", out, err);
        check(!ok && err.empty() && sameSettings(out, defaultSettings()), kGroup,
              "settings: missing file returns false with default out and empty error");
    }

    // 3. 写盘重读一致（覆盖全部 16 个字段）。
    GameSettings custom;
    custom.sensitivity = 1.75f;
    custom.masterVolume = 0.55f;
    custom.musicVolume = 0.35f;
    custom.sfxVolume = 0.65f;
    custom.ambienceVolume = 0.45f;
    custom.fovDeg = 52.5f;
    custom.invertY = true;
    custom.quality = 1;
    custom.resolutionIndex = 2;
    custom.fullscreen = true;
    custom.disableShake = true;
    custom.disableFlashAndCamMotion = true;
    custom.showFps = true;
    custom.puzzleHints = false;
    custom.showBottomHints = false;
    custom.showCompass = false;
    {
        const bool saved = saveSettingsAtomic(file, custom, err);
        GameSettings loaded;
        const bool loadedOk = saved && loadSettings(file, loaded, err);
        check(loadedOk && err.empty() && sameSettings(loaded, custom), kGroup,
              "settings: atomic save and reload round-trip all fields");
    }

    // 4. 二次保存原子替换旧文件成功，且无 .tmp 残留。
    {
        GameSettings second = custom;
        second.sensitivity = 0.8f;
        second.quality = 0;
        const bool saved = saveSettingsAtomic(file, second, err);
        GameSettings loaded;
        const bool loadedOk = saved && loadSettings(file, loaded, err);
        const bool tmpGone = !std::filesystem::exists(file.string() + ".tmp", ec) &&
                             !std::filesystem::exists(std::filesystem::path(file.wstring() + L".tmp"), ec);
        check(loadedOk && sameSettings(loaded, second) && tmpGone, kGroup,
              "settings: atomic replace overwrites and leaves no .tmp residue");
    }

    // 5. 越界数值夹紧到合法范围。
    {
        const std::string json =
            "{\"sensitivity\":99,\"masterVolume\":-3,\"musicVolume\":4,\"sfxVolume\":-0.5,"
            "\"ambienceVolume\":2,\"fovDeg\":10,\"quality\":9,\"resolutionIndex\":-4}";
        std::filesystem::path p = dir / "out_of_range.json";
        std::ofstream(p, std::ios::binary) << json;
        GameSettings out;
        const bool ok = loadSettings(p, out, err);
        check(ok && out.sensitivity == 2.5f && out.masterVolume == 0.0f && out.musicVolume == 1.0f &&
              out.sfxVolume == 0.0f && out.ambienceVolume == 1.0f && out.fovDeg == 35.0f &&
              out.quality == 2 && out.resolutionIndex == 0,
              kGroup, "settings: out-of-range numeric values clamp to legal bounds");
    }

    // 6. NaN/Inf 先回默认再夹紧。
    {
        GameSettings s;
        s.sensitivity = std::numeric_limits<float>::quiet_NaN();
        s.masterVolume = std::numeric_limits<float>::infinity();
        s.fovDeg = -std::numeric_limits<float>::infinity();
        s.clampAll();
        check(s.sensitivity == defaultSettings().sensitivity &&
              s.masterVolume == defaultSettings().masterVolume &&
              s.fovDeg == defaultSettings().fovDeg,
              kGroup, "settings: NaN and Inf revert to defaults in clampAll");
    }

    // 7. 类型不对用默认、缺字段用默认补齐。
    {
        std::filesystem::path p = dir / "partial_wrong_type.json";
        std::ofstream(p, std::ios::binary)
            << "{\"sensitivity\":\"fast\",\"invertY\":1,\"quality\":\"high\",\"fovDeg\":50}";
        GameSettings out;
        const bool ok = loadSettings(p, out, err);
        const GameSettings def = defaultSettings();
        check(ok && out.sensitivity == def.sensitivity && out.invertY == def.invertY &&
              out.quality == def.quality && out.fovDeg == 50.0f &&
              out.musicVolume == def.musicVolume && out.showCompass == def.showCompass,
              kGroup, "settings: wrong-type and missing fields fall back to defaults");
    }

    // 8. 坏 JSON 返回 false、填 error 且 out 重置为默认。
    {
        std::filesystem::path p = dir / "broken.json";
        std::ofstream(p, std::ios::binary) << "{\"sensitivity\": 1.5, ";
        GameSettings out = custom;
        const bool ok = loadSettings(p, out, err);
        check(!ok && !err.empty() && sameSettings(out, defaultSettings()), kGroup,
              "settings: malformed JSON returns false with error and default out");
    }

    // 9. 非 object 根节点返回 false。
    {
        std::filesystem::path p = dir / "array_root.json";
        std::ofstream(p, std::ios::binary) << "[1,2,3]";
        GameSettings out = custom;
        const bool ok = loadSettings(p, out, err);
        check(!ok && !err.empty() && sameSettings(out, defaultSettings()), kGroup,
              "settings: non-object root returns false and resets out to default");
    }

    // 10. 保存前自动 clampAll（写盘内容已被夹紧）。
    {
        GameSettings wild = custom;
        wild.sensitivity = 100.0f;
        wild.quality = 42;
        const bool saved = saveSettingsAtomic(dir / "clamped_save.json", wild, err);
        GameSettings loaded;
        const bool ok = saved && loadSettings(dir / "clamped_save.json", loaded, err);
        check(ok && loaded.sensitivity == 2.5f && loaded.quality == 2, kGroup,
              "settings: saveSettingsAtomic clamps before writing");
    }

    // 11. 0.4s 防抖只触发一次。
    {
        SettingsDebounce deb;
        deb.markDirty(0.4f);
        const bool t1 = deb.tick(0.2f);
        const bool t2 = deb.tick(0.15f);
        const bool t3 = deb.tick(0.06f);   // 累计 0.41s -> 触发
        const bool stillDirty = deb.dirty();
        const bool t4 = deb.tick(0.5f);    // 已清 dirty -> 不再触发
        check(!t1 && !t2 && t3 && !stillDirty && !t4 && !deb.dirty(), kGroup,
              "settings: 0.4s debounce fires exactly once after countdown");
    }

    // 12. 重复 markDirty 重置倒计时；clear 立即取消。
    {
        SettingsDebounce deb;
        deb.markDirty(0.4f);
        deb.tick(0.3f);
        deb.markDirty(0.4f);
        const bool early = deb.tick(0.2f);
        const bool fired = deb.tick(0.21f);
        deb.markDirty(0.4f);
        deb.clear();
        const bool afterClear = deb.tick(1.0f);
        check(!early && fired && !afterClear && !deb.dirty(), kGroup,
              "settings: debounce re-mark resets timer and clear cancels");
    }

    // 13. 四路音量独立：music=0 时 music 总线为 0 而 sfx 不变；master=0 全 0。
    {
        const float master = 0.8f;
        const float music = computeBusGain(master, 0.0f, 1.0f, 1.0f);
        const float sfx = computeBusGain(master, 0.9f, 1.0f, 1.0f);
        const float masterZeroMusic = computeBusGain(0.0f, 0.8f, 1.0f, 1.0f);
        const float masterZeroSfx = computeBusGain(0.0f, 0.9f, 1.0f, 0.65f);
        check(music == 0.0f && std::abs(sfx - 0.72f) < 1.0e-6f &&
              masterZeroMusic == 0.0f && masterZeroSfx == 0.0f &&
              computeBusGain(0.8f, 0.5f, 1.0f, 0.65f) < computeBusGain(0.8f, 0.5f, 1.0f, 1.0f),
              kGroup, "settings: four volume buses independent and master zero mutes all");
    }

    // 14. 负增益分量按 0 处理。
    check(computeBusGain(-0.5f, 1.0f) == 0.0f && computeBusGain(1.0f, 0.5f, 1.0f, -2.0f) == 0.0f,
          kGroup, "settings: negative bus/duck factors clamp to zero");

    // 15. 手柄默认关闭。
    check(!gamepadEnabledDefault(), kGroup, "settings: gamepad disabled by default");

    std::filesystem::remove_all(dir, ec);
}

} // namespace game

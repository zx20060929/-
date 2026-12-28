// 全局设置持久化（saves/settings.json）与四路音量总线纯计算。
// 规格：docs/游玩体验优化方案.md §4、§12.4、§13.1。与存档解耦：新游戏/覆盖存档不影响全局设置。
#pragma once

#include <filesystem>
#include <functional>
#include <string>

namespace game {

enum class QualityPreset : int { Low = 0, Medium = 1, High = 2 };

struct GameSettings {
    float sensitivity = 1.0f;          // 0.3..2.5
    float masterVolume = 0.8f;         // 0..1
    float musicVolume = 0.8f;          // 0..1
    float sfxVolume = 0.9f;            // 0..1
    float ambienceVolume = 0.7f;       // 0..1
    float fovDeg = 45.0f;              // 35..65
    bool invertY = false;
    int quality = 2;                   // 0 低 / 1 中 / 2 高（QualityPreset）
    int resolutionIndex = 0;           // 0=1280x720, 1=1600x900, 2=1920x1080
    bool fullscreen = false;           // 无边框全屏（F11 切换）
    bool disableShake = false;
    bool disableFlashAndCamMotion = false;
    bool showFps = false;
    bool puzzleHints = true;
    bool showBottomHints = true;
    bool showCompass = true;

    void clampAll();                   // 把所有数值夹紧到合法范围（quality 0..2 等）
};

GameSettings defaultSettings();
bool loadSettings(const std::filesystem::path& path, GameSettings& out, std::string& error);
// 原子写（同目录 .tmp + MoveFileExW / rename）。写盘前自动 clampAll。
bool saveSettingsAtomic(const std::filesystem::path& path, GameSettings data, std::string& error);

// 0.4s 防抖控制器：UI 修改后调 markDirty()；tick(dt) 返回 true 表示到达防抖时间应落盘。
class SettingsDebounce {
public:
    void markDirty(float delaySeconds = 0.4f);
    bool dirty() const { return dirty_; }
    bool tick(float dt);               // dirty 且倒计时归零时清 dirty 并返回 true
    void clear() { dirty_ = false; timer_ = 0.0f; }

private:
    bool dirty_ = false;
    float timer_ = 0.0f;
};

// 四路音量纯计算：最终总线增益 = master × bus；duck 为额外压低系数（暂停 0.32 / 手记 0.65 / 环境音 0.45 等）。
float computeBusGain(float master, float busVolume, float localAttenuation = 1.0f, float duck = 1.0f);

// 手柄默认关闭开关（--gamepad 显式开启；由 main/session 读取）。
bool gamepadEnabledDefault();

void runSettingsSelfTests(const std::function<void(bool, const std::string&, const std::string&)>& check);

} // namespace game

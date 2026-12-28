// game/hud.h
#pragma once

#include <string>
#include <vector>

#include <glm/glm.hpp>

#include "game/magic.h"

namespace game {

// 世界坐标飘字（伤害数字 / 破盾 / 水湿 / 灼烧提示），屏幕像素坐标由会话投影后填入。
struct HudFloatText {
    glm::vec2 pos{0.0f};
    std::string text;
    glm::vec4 color{1.0f, 0.95f, 0.85f, 1.0f};
    float alpha = 1.0f;
    float scale = 1.0f;
    bool big = false;
};

// 杂兵头顶血条（世界坐标屏幕投影后）。
struct HudEnemyBar {
    glm::vec2 pos{0.0f};
    std::string name;
    float frac = 1.0f;
    bool hitsMode = false;      // Shade：显示剩余命中次数
    int hitsCur = 0;
    int hitsMax = 1;
    bool staggered = false;
    bool wet = false;
    bool burning = false;
    float alpha = 1.0f;
};

// Boss / 队长顶部血条 + 阶段提示。
struct HudBossBar {
    bool visible = false;
    std::string name;
    float frac = 1.0f;
    std::string phaseText;
    bool shieldPhase = false;
    bool staggered = false;
    bool wet = false;
    bool burning = false;
};

// A4：罗盘标记（方位角相对相机：0 = 正前，+ = 右）。
struct HudCompassMarker {
    float bearingDeg = 0.0f;
    float distance = 0.0f;
    glm::vec3 color{1.0f, 1.0f, 1.0f};
    std::string label;
    bool primary = false;
};

// A6：世界空间标记（NPC 名牌 / 地面光圈，屏幕投影后）。
struct HudWorldMarker {
    glm::vec2 screenPos{0.0f};   // 名牌锚点（头顶）
    glm::vec2 feetPos{0.0f};     // 地面光圈中心（脚底）
    std::string label;
    float distance = 0.0f;
    bool visible = false;
};

// A3：准星状态（纯逻辑计算，自检可断言）。
struct CrosshairState {
    bool visible = false;
    glm::vec3 color{1.0f, 1.0f, 1.0f};   // 当前元素色（sRGB 0..1）
    float cooldownFrac = 0.0f;           // 冷却剩余比例 0..1（0 = 就绪）
    float chargeFrac = 0.0f;             // 蓄力进度 0..1（仅 Charging）
    bool charging = false;
    bool channeling = false;
};

// HUD 快照：会话每帧构造，纯数据；drawHud 只读快照 + 写回暂停菜单交互（非 const）。
struct HudSnapshot {
    int hpHalf = 10;                 // 当前半心（10 = 5 心）
    int maxHpHalf = 10;
    // G8：心之碎片槽（生命旁 4 枚菱形，满 4 自动 +1 心）、底部机制进度条、Q 锁定标记
    int heartShards = 0;                  // 未兑换碎片数 0..3
    int heartShardSlots = 4;              // 兑换所需碎片数
    std::string mechanicProgress;         // 底部机制进度文字（空 = 不显示）
    float mechanicProgressFrac = -1.0f;   // 0..1 画进度条；<0 只显示文字
    float chargedCooldownFrac[3] = {0.0f, 0.0f, 0.0f}; // 三元素各自右键场 CD 剩余比例 0..1
    float dodgeCooldownFrac = 0.0f;                     // 左 Ctrl 闪避 CD 剩余比例 0..1（0 就绪）
    bool lampBarVisible = false;                        // 灰烬守卫守灯窄金条与文字
    std::string lampText;
    float lampHoldFrac = -1.0f;
    bool handbookModal = false;                         // 旅行手记打开：隐藏常规浮动 HUD
    bool lockVisible = false;             // Q 锁定标记在屏内
    glm::vec2 lockScreen{0.0f};
    float lockDistance = 0.0f;
    std::string lockName;
    float hurtFlash = 0.0f;          // 受击红边剩余时间（>0 时显示红边，0.25s 满强度）
    Element element = Element::Wind; // 当前选中元素
    bool hasOrb[3] = {false, false, false};   // 风/水/火宝珠（强化解锁）
    float cooldown = 0.0f;           // 剩余冷却（秒）
    float cooldownTotal = 0.0f;      // 本次冷却总时长（0 = 不显示冷却环）
    int castPhase = 0;               // 0 Idle / 1 Charging / 2 Channeling（对应 CastPhase）
    float chargeTime = 0.0f;         // 蓄力已用时间
    float chargeThreshold = 1.2f;    // 蓄力阈值（1.2s）
    float channelTime = 0.0f;        // 通道剩余时间
    float channelDuration = 2.5f;    // 通道总时长
    std::string sceneName;           // 场景中文名
    std::string checkpoint;          // 检查点 id（可空）
    std::string notice;              // 6s 通知文本（可空）
    std::string toast;               // 顶部 toast 文本（可空）
    std::string prompt;              // M3: E 交互提示（空 = 不显示）
    std::string sequenceProgress;    // M3: 序列谜题进度（如 “风铃之门 1 / 3”）
    std::string subtitle;            // M3: 演出字幕（空 = 不显示）
    bool letterbox = false;          // M3: 演出黑边
    std::string diaryTitle;          // M3: 日记纸张弹窗标题
    std::string diaryText;           // M3: 日记正文（非空 = 显示弹窗）
    bool paused = false;
    float fadeAlpha = 0.0f;          // 渐黑遮罩 alpha 0..1
    glm::vec3 pos{0.0f};             // 玩家位置
    float speed = 0.0f;
    bool grounded = true;

    // ---- PT-07 / 战斗手感新增 ----
    bool showDebugHud = false;       // F3 调试面板（正式游玩默认隐藏）
    std::string objective;           // M6: 当前目标提示（左上角）
    bool storyMode = false;          // M6: 开场 / 终章字幕模式（隐藏目标与提示）
    bool cinematic = false;          // M3: Boss 登场等演出模式（隐藏 gameplay HUD）
    // M6 主菜单（标题画面；继续游戏需有存档）
    bool titleMenu = false;
    std::string titleText;
    std::string titleSubtitle;
    bool titleCanContinue = false;
    std::string titleNewLabel;
    std::string titleContinueLabel;
    std::string titleNoSave;
    std::string titleHint;
    bool menuNew = false;
    bool menuContinue = false;
    // M6 村庄 NPC 对话（选项 1..2；选择后显示 reply）
    bool dialogueOpen = false;
    std::string dialogueSpeaker;
    std::string dialogueText;
    std::vector<std::string> dialogueOptions;
    std::string dialogueReply;
    // P2：Tab 元素轮盘（打开时只绘制轮盘 UI）
    bool wheelOpen = false;
    bool showCrosshair = false;      // A3：屏幕中心准星（标题/轮盘/暂停/叙事/对话/渐黑时隐藏）
    bool compassVisible = false;     // A4：顶部罗盘条（仅外景正常游玩）
    std::vector<HudCompassMarker> compassMarkers;
    std::vector<HudWorldMarker> worldMarkers;   // A6：NPC 可见标记
    float flashAlpha = 0.0f;         // 全屏闪光强度 0..1
    glm::vec3 flashColor{1.0f, 1.0f, 1.0f};
    bool showControlsHint = true;    // 底部操作提示（开场一段时间后淡出）
    float controlsHintAlpha = 1.0f;
    std::vector<HudFloatText> floatTexts;
    std::vector<HudEnemyBar> enemyBars;
    HudBossBar bossBar;

    // 暂停菜单：会话填入当前设置，drawHud 修改后由会话读回。
    std::string pauseInfo;
    float mouseSensitivity = 1.0f;
    float masterVolume = 0.8f;
    bool pauseResume = false;
    bool pauseRespawn = false;
    bool pauseQuit = false;
    bool pauseTitle = false;         // C7：返回标题
    float fovDeg = 45.0f;            // C7：FOV 设置（30..75）
    bool invertY = false;            // C7：反转 Y 轴
    float musicVolume = 0.8f;
    float sfxVolume = 0.9f;
    float ambienceVolume = 0.7f;
    int quality = 2;
    bool fullscreen = false;
    bool disableShake = false;
    bool disableFlashCam = false;
    bool showFps = false;
    // G8：暂停菜单开关（H 主动谜题提示 / 底部操作提示）与手柄连接状态显示
    bool puzzleHintEnabled = true;
    bool controlsHintEnabled = true;
    bool gamepadConnected = false;
    bool compassEnabled = true;      // G8：右上简易指南针开关
    bool invincible = false;         // G10（F1）：调试无敌 ON 小字提示
    // D5：死亡演出
    bool deathScreen = false;
    std::string deathTitle;
    std::string deathText;
    // D6：终章摘要
    bool endingSummary = false;
    std::string endingTitle;
    std::string endingStats;
    std::string endingReturnLabel;
    bool endingReturnTitle = false;
    bool endingStayRoam = false;         // §11.4「留下来继续看看」（默认高亮）
    std::string endingStayLabel;
};

// A3：由 HudSnapshot 计算准星状态（颜色随元素、冷却比例、蓄力进度；纯函数，自检可断言）。
CrosshairState computeCrosshair(const HudSnapshot& snap);

// 叙事 / Boss 演出 / 黑边字幕期间是否隐藏全部 gameplay HUD（保留字幕、调试与模态面板）。
bool gameplayHudSuppressed(const HudSnapshot& snap);

// A4：相机 yaw 与玩家/目标 XY → 目标相对相机前方的方位角（度；0 = 正前，+ = 右，(-180,180]）。
// 相机前向 f = (-cos yaw, -sin yaw)，屏幕右向 right = (-sin yaw, cos yaw)。
float compassBearingDeg(float camYaw, const glm::vec2& playerPos, const glm::vec2& targetPos);
// A4：世界方向 8 向索引：0=N,1=NE,2=E,3=SE,4=S,5=SW,6=W,7=NW。
int compassDirectionIndex(float dx, float dy);
// A6：世界坐标投影到屏幕像素（返回是否在相机前方且 NDC 在范围内）。
bool projectWorldToScreen(const glm::mat4& viewProj, const glm::vec3& world, const glm::vec2& displaySize,
                          glm::vec2& outScreen, float& outDepth);

// 用 ImGui 绘制全部 HUD（须在 ImGui::NewFrame() 之后、ImGui::Render() 之前调用）。
// 内容：渐黑遮罩 / 全屏闪光 / 受击红边 / 生命心 / 元素宝珠 + 冷却环 / 蓄力通道条 /
// Boss 血条 / 敌人头顶血条 / 伤害飘字 / 交互提示 / 序列进度 / 日记弹窗 / 字幕黑边 /
// toast / 操作提示（可淡出）/ F3 调试面板（默认隐藏）/ 暂停菜单（继续 / 回到检查点 / 设置 / 退出）。
void drawHud(HudSnapshot& snap);

} // namespace game

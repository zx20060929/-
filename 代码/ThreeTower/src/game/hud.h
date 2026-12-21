// game/hud.h
#pragma once

#include <string>

#include <glm/glm.hpp>

#include "game/magic.h"

namespace game {

// M2 HUD 快照：会话每帧构造，纯数据；drawHud 只读快照 + ImGui，不依赖 Scene/GLFW。
struct HudSnapshot {
    int hpHalf = 10;                 // 当前半心（10 = 5 心）
    int maxHpHalf = 10;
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
};

// 用 ImGui 绘制全部 HUD（须在 ImGui::NewFrame 之后、ImGui::Render 之前调用）。
// 内容：
// 1. 渐黑遮罩（fadeAlpha > 0.001 时全屏黑）
// 2. 受击红边（hurtFlash > 0 时四边红色渐晕/半透明红框，强度随 hurtFlash/0.25）
// 3. 生命心：左下角（或左上角）5 颗心，支持半心（hpHalf 奇数时最后一颗半红半灰），
//    红心 #E24B4B 实心 + 深色描边，空心上灰色 #555 底 + 描边；用 ImDrawList 画（心形可用两圆+三角/多边形或 AddCircleFilled 组合）
// 4. 元素与宝珠：三系小圆点/标签（风 #2E9C8B / 水 #3B7FC4 / 火 #D9742B 线性化前的 sRGB 色），
//    当前元素高亮外环；未解锁宝珠的元素变暗（alpha 降低）+ 小锁/暗点提示；已解锁显示亮色
// 5. 施法冷却环：元素指示旁一个圆环（背景灰环 + 进度弧 = 1 - cooldown/cooldownTotal；cooldownTotal<=0 时不画）
// 6. 蓄力条（castPhase==1）：水平条，进度 = min(chargeTime/chargeThreshold, 1)，满时变亮/闪色；
//    通道条（castPhase==2）：进度 = channelTime/channelDuration，剩余时间条
// 7. 左上角小信息面板（保留现有文本信息，中文）：标题"三塔之村 · M2 战斗原型"、场景名、位置/着地状态、速度、检查点、notice
// 8. 顶部居中 toast（toast 非空时，半透明黑底白字）
// 9. 暂停遮罩（paused 时居中"已暂停 / Esc 继续 · 关闭窗口退出"）
// 10. 底部居中操作提示一行（小字半透明）："WASD 移动 · 空格 跳跃 · Shift 翻滚 · 鼠标 左键施法 / 右键蓄力 · 1/2/3 元素 · F2 调试宝珠 · Esc 暂停"
// 11. M3: E 交互提示（prompt）/ 右上角序列进度 / 居中纸张弹窗日记 / 演出字幕与黑边
void drawHud(const HudSnapshot& snap);

} // namespace game

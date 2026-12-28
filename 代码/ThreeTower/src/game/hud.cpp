// M2 HUD 绘制模块：只读 HudSnapshot，全部用 ImDrawList / ImGui 绘制。
// 不依赖 Scene / GLFW / GL；调用时机为 ImGui::NewFrame() 之后、ImGui::Render() 之前。
#include "game/hud.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>
#include <string_view>

#include "imgui.h"

namespace game {

namespace {

// 颜色按 sRGB 十六进制直接给出（HUD 直接输出到 sRGB 帧缓冲）。
constexpr ImU32 kColText = IM_COL32(240, 240, 240, 255);
constexpr ImU32 kColTextDim = IM_COL32(240, 240, 240, 150);
constexpr ImU32 kColHeart = IM_COL32(226, 75, 75, 255);
constexpr ImU32 kColHeartEmpty = IM_COL32(85, 85, 85, 235);
constexpr ImU32 kColOutline = IM_COL32(18, 16, 20, 235);
constexpr ImU32 kColGray = IM_COL32(90, 90, 90, 255);
constexpr ImU32 kElementColors[3] = {
    IM_COL32(46, 156, 139, 255),   // 风 #2E9C8B
    IM_COL32(59, 127, 196, 255),   // 水 #3B7FC4
    IM_COL32(217, 116, 43, 255),   // 火 #D9742B
};

constexpr float kPi = 3.14159265359f;
constexpr float kTwoPi = 6.28318530718f;

ImU32 withAlpha(ImU32 color, int alpha)
{
    const ImU32 clamped = static_cast<ImU32>(std::clamp(alpha, 0, 255));
    return (color & ~IM_COL32_A_MASK) | (clamped << IM_COL32_A_SHIFT);
}

ImVec2 calcTextSize(ImFont* font, float fontSize, const char* text)
{
    return font->CalcTextSizeA(fontSize, FLT_MAX, 0.0f, text);
}

void drawTextAt(ImDrawList* dl, ImFont* font, float fontSize, ImVec2 pos, ImU32 color, const char* text)
{
    dl->AddText(font, fontSize, ImVec2(std::round(pos.x), std::round(pos.y)), color, text);
}

void drawTextCentered(ImDrawList* dl, ImFont* font, float fontSize, ImVec2 center, ImU32 color,
                      const char* text)
{
    const ImVec2 size = calcTextSize(font, fontSize, text);
    drawTextAt(dl, font, fontSize, ImVec2(center.x - size.x * 0.5f, center.y - size.y * 0.5f), color, text);
}

bool objectiveVisible(const HudSnapshot& snap)
{
    return !snap.objective.empty() && !snap.paused && !snap.storyMode && !snap.dialogueOpen &&
           !snap.titleMenu && snap.fadeAlpha <= 0.02f;
}

// 顶部元素按实际可见内容纵向排布，避免目标条 / 罗盘 / Boss 条 / toast 两两覆盖。
struct HudTopLayout {
    float bossY = 26.0f;
    float toastY = 84.0f;
};

HudTopLayout computeTopLayout(const HudSnapshot& snap, ImFont* font)
{
    HudTopLayout layout;
    float objectiveBottom = 0.0f;
    if (objectiveVisible(snap)) {
        const ImVec2 os = calcTextSize(font, 15.0f, snap.objective.c_str());
        objectiveBottom = 16.0f + os.y + 14.0f;
    }
    const bool compass = snap.compassVisible && !snap.compassMarkers.empty();
    const float compassBottom = compass ? 64.0f + 38.0f + 2.0f + calcTextSize(font, 11.0f, "0").y
                                        : 0.0f;
    if (snap.bossBar.visible) {
        if (objectiveBottom > 0.0f) layout.bossY = std::max(layout.bossY, objectiveBottom + 32.0f);
        if (compass) layout.bossY = std::max(layout.bossY, compassBottom + 32.0f);
        float bossBottom = layout.bossY + 12.0f;
        if (!snap.bossBar.phaseText.empty())
            bossBottom += 5.0f + calcTextSize(font, 13.0f, snap.bossBar.phaseText.c_str()).y;
        layout.toastY = std::max(layout.toastY, bossBottom + 12.0f);
    }
    if (compass) layout.toastY = std::max(layout.toastY, compassBottom + 14.0f);
    return layout;
}

// 1. 渐黑遮罩
void drawFadeOverlay(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds)
{
    const float alpha = std::clamp(snap.fadeAlpha, 0.0f, 1.0f);
    if (alpha <= 0.001f) return;
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ds,
                      IM_COL32(0, 0, 0, static_cast<int>(std::round(alpha * 255.0f))));
}

// 1b. 全屏闪光（命中 / 施法 / 拾取的大反馈；颜色按 sRGB 近似输出）
void drawFlashOverlay(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds)
{
    const float a = std::clamp(snap.flashAlpha, 0.0f, 1.0f);
    if (a <= 0.002f) return;
    const float r = std::clamp(snap.flashColor.r, 0.0f, 1.0f);
    const float g = std::clamp(snap.flashColor.g, 0.0f, 1.0f);
    const float b = std::clamp(snap.flashColor.b, 0.0f, 1.0f);
    const int ia = static_cast<int>(std::round(a * 255.0f));
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ds, IM_COL32(static_cast<int>(r * 255.0f),
                                                        static_cast<int>(g * 255.0f),
                                                        static_cast<int>(b * 255.0f), ia));
}

// 2. 受击红边：四边红色渐晕，强度随 hurtFlash / 0.25 变化
void drawHurtOverlay(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds)
{
    if (snap.hurtFlash <= 0.0f) return;
    const float intensity = std::clamp(snap.hurtFlash / 0.25f, 0.0f, 1.0f);
    const int alpha = static_cast<int>(std::round(intensity * 150.0f));
    if (alpha <= 0) return;

    const float thickness = std::clamp(std::min(ds.x, ds.y) * 0.13f, 44.0f, 140.0f);
    const ImU32 edge = IM_COL32(220, 32, 32, alpha);
    const ImU32 clear = IM_COL32(220, 32, 32, 0);

    // 上边（外沿到内沿渐隐）
    dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(ds.x, thickness), edge, edge, clear, clear);
    // 下边
    dl->AddRectFilledMultiColor(ImVec2(0.0f, ds.y - thickness), ImVec2(ds.x, ds.y), clear, clear, edge, edge);
    // 左边
    dl->AddRectFilledMultiColor(ImVec2(0.0f, 0.0f), ImVec2(thickness, ds.y), edge, clear, clear, edge);
    // 右边
    dl->AddRectFilledMultiColor(ImVec2(ds.x - thickness, 0.0f), ImVec2(ds.x, ds.y), clear, edge, edge, clear);
}

// 3. 生命心：参数方程心形多边形（顺时针，凹多边形填充 + 闭合描边）
constexpr int kHeartSegments = 48;

void drawHeart(ImDrawList* dl, ImVec2 center, float halfWidth, int heartHp)
{
    ImVec2 points[kHeartSegments];
    for (int i = 0; i < kHeartSegments; ++i) {
        const float t = kTwoPi * static_cast<float>(i) / static_cast<float>(kHeartSegments);
        const float s = std::sin(t);
        const float c = std::cos(t);
        // 经典心形参数方程。屏幕坐标 y 向下：rawY 为负在上方（顶部凹口与两瓣），为正在下方（尖端）。
        const float x = 16.0f * s * s * s;
        const float rawY =
            -(13.0f * c - 5.0f * std::cos(2.0f * t) - 2.0f * std::cos(3.0f * t) - std::cos(4.0f * t));
        points[i] = ImVec2(center.x + (x / 16.0f) * halfWidth,
                           center.y + ((rawY - 2.5f) / 16.0f) * halfWidth);
    }

    if (heartHp <= 0) {
        dl->AddConcavePolyFilled(points, kHeartSegments, kColHeartEmpty);
    } else if (heartHp >= 2) {
        dl->AddConcavePolyFilled(points, kHeartSegments, kColHeart);
    } else {
        // 半心：先铺灰底，再裁剪左半区域叠画红心（左红右灰）。
        dl->AddConcavePolyFilled(points, kHeartSegments, kColHeartEmpty);
        const float clipExtent = halfWidth * 1.25f;
        dl->PushClipRect(ImVec2(center.x - clipExtent, center.y - clipExtent),
                         ImVec2(center.x, center.y + clipExtent), false);
        dl->AddConcavePolyFilled(points, kHeartSegments, kColHeart);
        dl->PopClipRect();
    }
    dl->AddPolyline(points, kHeartSegments, kColOutline, ImDrawFlags_Closed, 2.0f);
}

void drawHearts(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds)
{
    const int maxHp = std::max(0, snap.maxHpHalf);
    const int hp = std::clamp(snap.hpHalf, 0, maxHp);
    const int heartCount = (maxHp + 1) / 2; // maxHpHalf = 10 -> 5 颗心
    const float halfWidth = 13.0f;
    const float spacing = 36.0f;
    const float centerY = ds.y - 52.0f;
    const float firstX = 26.0f + halfWidth;

    for (int i = 0; i < heartCount; ++i) {
        const int heartHp = std::clamp(hp - i * 2, 0, 2); // 2 满心 / 1 半心 / 0 空心
        drawHeart(dl, ImVec2(firstX + spacing * static_cast<float>(i), centerY), halfWidth, heartHp);
    }

    // G8：心之碎片进度（生命下方 4 枚菱形，攒满自动 +1 心）
    const int slots = std::max(1, snap.heartShardSlots);
    const int filled = std::clamp(snap.heartShards, 0, slots);
    const float dy = centerY + halfWidth * 2.0f + 12.0f;
    const float r = 5.4f;
    for (int i = 0; i < slots; ++i) {
        const ImVec2 c(firstX + 18.0f * static_cast<float>(i), dy);
        const bool on = i < filled;
        const ImVec2 dia[4] = {ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r),
                               ImVec2(c.x - r, c.y)};
        dl->AddConvexPolyFilled(dia, 4, on ? IM_COL32(255, 214, 96, 235) : IM_COL32(40, 36, 30, 190));
        dl->AddPolyline(dia, 4, on ? IM_COL32(255, 246, 200, 230) : IM_COL32(210, 200, 180, 110),
                        ImDrawFlags_Closed, 1.1f);
    }
}

// 4/5. 元素与宝珠 + 冷却环
void drawLockBadge(ImDrawList* dl, ImVec2 center)
{
    const float radius = 7.0f;
    dl->AddCircleFilled(center, radius, IM_COL32(16, 16, 20, 235), 20);
    dl->AddCircle(center, radius, IM_COL32(240, 240, 240, 170), 20, 1.2f);
    // 锁身
    dl->AddRectFilled(ImVec2(center.x - 3.2f, center.y - 0.5f), ImVec2(center.x + 3.2f, center.y + 4.2f),
                      IM_COL32(232, 232, 236, 240), 1.0f);
    // 锁梁（上半圆弧：π -> 2π 经过 3π/2 即屏幕上方）
    dl->PathArcTo(ImVec2(center.x, center.y - 0.5f), 2.4f, kPi, kTwoPi, 8);
    dl->PathStroke(IM_COL32(232, 232, 236, 240), 0, 1.4f);
}

void drawCooldownRing(ImDrawList* dl, ImVec2 center, float radius, float cooldown, float cooldownTotal,
                      ImU32 arcColor, ImFont* font)
{
    if (cooldownTotal <= 0.0f) return;

    // 进度 = 1 - 剩余冷却 / 总冷却；从 12 点方向起顺时针增长。
    const float progress = 1.0f - std::clamp(cooldown / cooldownTotal, 0.0f, 1.0f);
    dl->AddCircle(center, radius, withAlpha(kColGray, 165), 40, 4.0f);
    if (progress >= 0.999f) {
        dl->AddCircle(center, radius, arcColor, 40, 4.0f);
    } else if (progress > 0.001f) {
        constexpr float kStartAngle = -0.5f * kPi; // 12 点方向
        dl->PathArcTo(center, radius, kStartAngle, kStartAngle + kTwoPi * progress, 40);
        dl->PathStroke(arcColor, 0, 4.0f);
    }

    if (cooldown > 0.0f) {
        char text[16];
        std::snprintf(text, sizeof(text), "%.1f", static_cast<double>(cooldown));
        drawTextCentered(dl, font, 12.0f, ImVec2(center.x, center.y - 0.5f),
                         IM_COL32(240, 240, 240, 220), text);
    }
}

void drawElementCluster(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font, int currentIdx)
{
    constexpr int kElementCount = 3;
    const char* const kLabels[kElementCount] = {"风", "水", "火"};
    const float iconRadius = 15.0f;
    const float spacing = 58.0f;
    const float cx = ds.x * 0.5f;
    const float iconY = ds.y - 98.0f;
    const bool showCooldown = snap.cooldownTotal > 0.0f;
    // 冷却环显示时三系图标整体左移 28px，使「三系图标 + 冷却环」组合视觉居中。
    const float iconCenterX = cx - (showCooldown ? 28.0f : 0.0f);

    for (int i = 0; i < kElementCount; ++i) {
        const bool hasOrb = snap.hasOrb[i];
        const bool isCurrent = (i == currentIdx);
        const ImVec2 center(iconCenterX + static_cast<float>(i - 1) * spacing, iconY);

        if (isCurrent) {
            dl->AddCircle(center, 24.0f, withAlpha(kElementColors[i], hasOrb ? 80 : 45), 40, 2.0f);
            dl->AddCircle(center, 21.0f, IM_COL32(245, 245, 245, hasOrb ? 240 : 190), 40, 2.5f);
        }

        if (hasOrb) {
            dl->AddCircleFilled(center, iconRadius, kElementColors[i], 36);
            // 左上高光，增强宝珠质感
            dl->AddCircleFilled(ImVec2(center.x - 4.5f, center.y - 5.0f), 4.2f, IM_COL32(255, 255, 255, 52), 16);
        } else {
            // 未解锁：深色底 + 低 alpha 元素色
            dl->AddCircleFilled(center, iconRadius, IM_COL32(18, 18, 22, 135), 36);
            dl->AddCircleFilled(center, iconRadius - 0.5f, withAlpha(kElementColors[i], 78), 36);
        }
        dl->AddCircle(center, iconRadius, withAlpha(kColOutline, hasOrb ? 235 : 165), 36, 2.0f);

        drawTextCentered(dl, font, 15.0f, ImVec2(center.x, center.y - 0.5f),
                         IM_COL32(246, 246, 246, hasOrb ? 245 : 135), kLabels[i]);
        // P2：元素不再有常驻 1/2/3 快捷切换提示（Tab 轮盘内才显示 1–4 编号）。

        if (!hasOrb) drawLockBadge(dl, ImVec2(center.x + 10.0f, center.y + 10.0f));
    }

    if (showCooldown) {
        // 图标间距 58 + 图标外环(约 22) 到冷却环(外沿约 19) 的间隔 18 -> 偏移 59
        const float cooldownX = iconCenterX + spacing + 59.0f;
        drawCooldownRing(dl, ImVec2(cooldownX, iconY), 17.0f, snap.cooldown, snap.cooldownTotal,
                         kElementColors[currentIdx], font);
    }
}

// 6. 蓄力条 / 通道条
void drawCastBar(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font, ImU32 elementColor)
{
    if (snap.castPhase != 1 && snap.castPhase != 2) return;

    const float cx = ds.x * 0.5f;
    const float barWidth = 260.0f;
    const float barHeight = 12.0f;
    const ImVec2 barMin(cx - barWidth * 0.5f, ds.y - 142.0f);
    const ImVec2 barMax(cx + barWidth * 0.5f, barMin.y + barHeight);

    float progress = 0.0f;
    ImU32 fillColor = elementColor;
    const char* label = "蓄力";
    char statusBuf[48] = {};
    const char* status = statusBuf;
    bool full = false;

    if (snap.castPhase == 1) {
        const float threshold = snap.chargeThreshold > 1.0e-4f ? snap.chargeThreshold : 1.2f;
        full = snap.chargeTime >= threshold;
        progress = full ? 1.0f : std::clamp(snap.chargeTime / threshold, 0.0f, 1.0f);
        fillColor = full ? IM_COL32(255, 232, 140, 255) : elementColor;
        label = "蓄力";
        if (full) {
            status = "已满";
        } else {
            const int percent = static_cast<int>(std::lround(progress * 100.0f));
            std::snprintf(statusBuf, sizeof(statusBuf), "%d%%", percent);
        }
    } else {
        // 持续强化喷射条：满格脉动显示激活，松开后转入冷却环。
        progress = 1.0f;
        fillColor = elementColor;
        label = "强化喷射";
        std::snprintf(statusBuf, sizeof(statusBuf), "已持续 %.1f s（松开结束）",
                      static_cast<double>(std::max(0.0f, snap.channelTime)));
    }

    // 条上方左右文字：左为名称，右为百分比 / 剩余秒数。
    constexpr float kLabelFontSize = 14.0f;
    constexpr float kStatusFontSize = 13.0f;
    const float textBottom = barMin.y - 8.0f;
    const ImVec2 labelSize = calcTextSize(font, kLabelFontSize, label);
    const ImVec2 statusSize = calcTextSize(font, kStatusFontSize, status);
    const ImU32 statusColor = full ? IM_COL32(255, 236, 160, 255) : IM_COL32(240, 240, 240, 200);
    drawTextAt(dl, font, kLabelFontSize, ImVec2(barMin.x, textBottom - labelSize.y),
               IM_COL32(240, 240, 240, 230), label);
    drawTextAt(dl, font, kStatusFontSize, ImVec2(barMax.x - statusSize.x, textBottom - statusSize.y),
               statusColor, status);

    const ImVec2 shadowMin(barMin.x - 2.0f, barMin.y - 2.0f);
    const ImVec2 shadowMax(barMax.x + 2.0f, barMax.y + 2.0f);
    dl->AddRectFilled(shadowMin, shadowMax, IM_COL32(0, 0, 0, 150), 7.0f);
    dl->AddRectFilled(barMin, barMax, IM_COL32(46, 46, 52, 220), 5.0f);

    const ImVec2 innerMin(barMin.x + 2.0f, barMin.y + 2.0f);
    const ImVec2 innerMax(barMax.x - 2.0f, barMax.y - 2.0f);
    const float fillWidth = (innerMax.x - innerMin.x) * progress;
    if (fillWidth > 0.5f) {
        dl->AddRectFilled(innerMin, ImVec2(innerMin.x + fillWidth, innerMax.y), fillColor, 3.0f);
    }

    if (full) {
        // 满蓄力：暖色亮边 + 呼吸闪烁
        const float pulse = 0.5f + 0.5f * std::sin(static_cast<float>(ImGui::GetTime()) * 12.0f);
        const int glowAlpha = 90 + static_cast<int>(std::round(pulse * 110.0f));
        dl->AddRect(shadowMin, shadowMax, IM_COL32(255, 236, 160, glowAlpha), 7.0f, 0, 2.0f);
        dl->AddRect(barMin, barMax, IM_COL32(255, 240, 180, 220), 5.0f, 0, 1.5f);
    } else {
        dl->AddRect(barMin, barMax, IM_COL32(240, 240, 240, 50), 5.0f, 0, 1.0f);
    }
}

// 7. 左上角调试信息面板（PT-07：默认隐藏，F3 开关）
void drawInfoPanel(const HudSnapshot& snap)
{
    if (!snap.showDebugHud) return;
    const ImGuiWindowFlags windowFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

    ImGui::SetNextWindowPos(ImVec2(16.0f, 56.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::Begin("##hudinfo", nullptr, windowFlags);

    const char* sceneText = snap.sceneName.empty() ? "未知" : snap.sceneName.c_str();
    const int maxHp = std::max(0, snap.maxHpHalf);
    const int hp = std::clamp(snap.hpHalf, 0, maxHp);

    ImGui::TextUnformatted("三塔之村 · 调试信息（F3 隐藏）");
    ImGui::Text("场景：%s", sceneText);
    ImGui::Text("位置 (%.2f, %.2f, %.2f)  %s", static_cast<double>(snap.pos.x),
                static_cast<double>(snap.pos.y), static_cast<double>(snap.pos.z),
                snap.grounded ? "着地" : "空中");
    ImGui::Text("速度 %.1f m/s  生命 %d.%d / %d 心", static_cast<double>(snap.speed), hp / 2,
                (hp % 2) * 5, maxHp / 2);
    if (!snap.checkpoint.empty()) ImGui::Text("检查点：%s", snap.checkpoint.c_str());
    if (!snap.notice.empty()) ImGui::TextUnformatted(snap.notice.c_str());
    ImGui::End();
}

// 8. 顶部居中 toast
void drawToast(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font, float y)
{
    if (snap.toast.empty()) return;

    constexpr float kFontSize = 17.0f;
    const ImVec2 textSize = calcTextSize(font, kFontSize, snap.toast.c_str());
    const float padX = 16.0f;
    const float padY = 8.0f;
    const float x = (ds.x - textSize.x) * 0.5f;
    const ImVec2 boxMin(x - padX, y - padY);
    const ImVec2 boxMax(x + textSize.x + padX, y + textSize.y + padY);

    dl->AddRectFilled(boxMin, boxMax, IM_COL32(0, 0, 0, 150), 8.0f);
    dl->AddRect(boxMin, boxMax, IM_COL32(255, 255, 255, 35), 8.0f, 0, 1.0f);
    drawTextAt(dl, font, kFontSize, ImVec2(x, y), kColText, snap.toast.c_str());
}

// 10. 底部居中操作提示（PT-07：去掉调试键；开场一段时间后由会话淡出；M6 H 开关）
void drawControlsHint(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (!snap.showControlsHint || snap.paused || snap.storyMode || snap.dialogueOpen ||
        snap.fadeAlpha > 0.02f)
        return;
    const float alpha = std::clamp(snap.controlsHintAlpha, 0.0f, 1.0f);
    if (alpha <= 0.01f) return;
    static const char* const kHint =
        "WASD 移动 · 空格 跳跃 · Shift 冲刺 · 左键基础魔法 · 右键按住蓄力强化魔法（松开结束） · 1/2/3或滚轮切元素 · Tab 轮盘 · E 交互 · Esc 暂停";

    float fontSize = 14.0f;
    ImVec2 size = calcTextSize(font, fontSize, kHint);
    const float maxWidth = ds.x - 32.0f;
    if (maxWidth > 0.0f && size.x > maxWidth) {
        // 窄窗口时自动缩小字号，保证整行仍居中完整显示。
        fontSize = std::max(9.0f, fontSize * maxWidth / size.x);
        size = calcTextSize(font, fontSize, kHint);
    }
    drawTextAt(dl, font, fontSize, ImVec2((ds.x - size.x) * 0.5f, ds.y - 30.0f),
               withAlpha(IM_COL32(235, 235, 235, 170), static_cast<int>(alpha * 170.0f)), kHint);
}

// 9. 暂停菜单（PT-07）：正式可交互菜单——继续 / 回到最近检查点 / 设置 / 退出。
void drawPauseMenu(HudSnapshot& snap, ImVec2 ds, ImFont* /*font*/)
{
    if (!snap.paused) return;
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (dl) dl->AddRectFilled(ImVec2(0.0f, 0.0f), ds, IM_COL32(6, 8, 12, 168));

    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.94f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(30.0f, 24.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(12.0f, 9.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f, 10.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 6.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.055f, 0.065f, 0.085f, 0.94f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.95f, 0.95f, 0.95f, 0.16f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.16f, 0.22f, 0.30f, 0.95f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.36f, 0.48f, 0.98f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.30f, 0.42f, 1.0f));

    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoSavedSettings |
                                   ImGuiWindowFlags_AlwaysAutoResize | ImGuiWindowFlags_NoNav;
    ImGui::Begin("##pausemenu", nullptr, flags);

    const float width = 380.0f;
    ImGui::SetCursorPosX((width - ImGui::CalcTextSize("已暂停").x * 1.5f) * 0.5f + 6.0f);
    ImGui::SetWindowFontScale(1.5f);
    ImGui::TextUnformatted("已暂停");
    ImGui::SetWindowFontScale(1.0f);
    if (!snap.pauseInfo.empty()) {
        const float tw = ImGui::CalcTextSize(snap.pauseInfo.c_str()).x;
        if (tw < width) ImGui::SetCursorPosX((width - tw) * 0.5f);
        ImGui::TextDisabled("%s", snap.pauseInfo.c_str());
    }
    ImGui::Dummy(ImVec2(0.0f, 2.0f));

    if (ImGui::Button("继续游戏", ImVec2(-1.0f, 40.0f))) snap.pauseResume = true;
    if (ImGui::Button("回到最近检查点", ImVec2(-1.0f, 36.0f))) snap.pauseRespawn = true;
    if (ImGui::Button("返回标题", ImVec2(-1.0f, 36.0f))) snap.pauseTitle = true;
    if (ImGui::Button("退出游戏", ImVec2(-1.0f, 36.0f))) snap.pauseQuit = true;

    ImGui::Spacing();
    ImGui::SeparatorText("设置（自动保存到 settings.json）");
    ImGui::BeginChild("##pause_settings_scroll", ImVec2(-1.0f, 215.0f), ImGuiChildFlags_Borders);
    ImGui::SetNextItemWidth(200.0f);
    ImGui::SliderFloat("鼠标灵敏度", &snap.mouseSensitivity, 0.3f, 2.5f, "%.2f");
    ImGui::SetNextItemWidth(200.0f);
    ImGui::SliderFloat("主音量", &snap.masterVolume, 0.0f, 1.0f, "%.2f");
    ImGui::SetNextItemWidth(200.0f);
    ImGui::SliderFloat("配乐音量", &snap.musicVolume, 0.0f, 1.0f, "%.2f");
    ImGui::SetNextItemWidth(200.0f);
    ImGui::SliderFloat("音效音量", &snap.sfxVolume, 0.0f, 1.0f, "%.2f");
    ImGui::SetNextItemWidth(200.0f);
    ImGui::SliderFloat("环境音音量", &snap.ambienceVolume, 0.0f, 1.0f, "%.2f");
    ImGui::SetNextItemWidth(200.0f);
    ImGui::SliderFloat("视野 FOV", &snap.fovDeg, 30.0f, 75.0f, "%.0f");
    ImGui::Checkbox("反转 Y 轴", &snap.invertY);
    ImGui::Checkbox("全屏（F11）", &snap.fullscreen);
    ImGui::TextUnformatted("画质档位：");
    ImGui::SameLine();
    ImGui::RadioButton("低", &snap.quality, 0);
    ImGui::SameLine();
    ImGui::RadioButton("中", &snap.quality, 1);
    ImGui::SameLine();
    ImGui::RadioButton("高", &snap.quality, 2);
    ImGui::Checkbox("关闭屏幕震动", &snap.disableShake);
    ImGui::Checkbox("关闭闪屏与镜头动态", &snap.disableFlashCam);
    ImGui::Checkbox("显示 FPS 小字", &snap.showFps);
    ImGui::Checkbox("谜题提示（H 键）", &snap.puzzleHintEnabled);
    ImGui::Checkbox("底部操作提示", &snap.controlsHintEnabled);
    ImGui::Checkbox("指南针（右上角）", &snap.compassEnabled);
    ImGui::EndChild();


    ImGui::Spacing();
    if (ImGui::CollapsingHeader("按键说明")) {
        // 固定高度子区域滚动，避免长列表把暂停窗口标题顶出屏幕。
        ImGui::BeginChild("##keyhelp", ImVec2(-1.0f, 150.0f), ImGuiChildFlags_Borders);
        ImGui::BulletText("W A S D：移动");
        ImGui::BulletText("空格：跳跃");
        ImGui::BulletText("Shift：冲刺（按住加速奔跑，跳跃可躲冲击波）");
        ImGui::BulletText("鼠标左键：释放基础元素魔法（可按住连发，受冷却限制）");
        ImGui::BulletText("鼠标左键：释放当前元素基础魔法（按住按冷却连发，切元素不清冷却）");
        ImGui::BulletText("左 Ctrl：短无敌闪避（0.35s 位移 4.5m，空中每次离地限一次）");
        ImGui::BulletText("1/2/3：直切风/水/火；Tab：开关元素轮盘（轮盘内 1/2/3 选，4 或 Esc 取消）");
        ImGui::BulletText("鼠标滚轮：缩放镜头距离（3–12m，不再切换元素）");
        ImGui::BulletText("Q 或鼠标中键：循环锁定敌人 / 越过最后一个解锁；鼠标移动不解除锁定");
        ImGui::BulletText("F：外景唤出/收起骑帚（Space 升、C 降、Shift 加速，骑帚左键可发弹）");
        ImGui::BulletText("G：牵星线模式（白名单箱/桶左键抓放、滚轮远近；M/J：旅行手记/地图）");
        ImGui::BulletText("E：对话 / 宝珠 / 日记 / 宝箱 / 净化光门；H：当前目标谜题提示");
        ImGui::BulletText("F6：截图；F11：窗口/全屏切换；Esc：逐层关闭弹窗或暂停（不含作弊调试键）");
        ImGui::EndChild();
    }

    ImGui::Spacing();
    const char* footer = "Esc 继续游戏";
    const float fw = ImGui::CalcTextSize(footer).x;
    ImGui::SetCursorPosX((width - fw) * 0.5f);
    ImGui::TextDisabled("%s", footer);

    ImGui::End();
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(4);
}

// 12. 伤害数字 / 状态飘字
void drawFloatTexts(ImDrawList* dl, const HudSnapshot& snap, ImFont* font)
{
    if (snap.floatTexts.empty()) return;
    for (const HudFloatText& t : snap.floatTexts) {
        const float alpha = std::clamp(t.alpha, 0.0f, 1.0f);
        if (alpha <= 0.01f || t.text.empty()) continue;
        const float size = (t.big ? 34.0f : 23.0f) * std::clamp(t.scale, 0.5f, 2.0f);
        const ImVec2 sz = calcTextSize(font, size, t.text.c_str());
        const float x = t.pos.x - sz.x * 0.5f;
        const float y = t.pos.y - sz.y * 0.5f;
        const int a = static_cast<int>(alpha * 255.0f);
        const ImU32 col = IM_COL32(static_cast<int>(std::clamp(t.color.r, 0.0f, 1.0f) * 255.0f),
                                   static_cast<int>(std::clamp(t.color.g, 0.0f, 1.0f) * 255.0f),
                                   static_cast<int>(std::clamp(t.color.b, 0.0f, 1.0f) * 255.0f), a);
        const ImU32 outline = IM_COL32(10, 8, 8, static_cast<int>(alpha * 220.0f));
        // 描边（四向偏移）+ 主体
        drawTextAt(dl, font, size, ImVec2(x - 1.5f, y), outline, t.text.c_str());
        drawTextAt(dl, font, size, ImVec2(x + 1.5f, y), outline, t.text.c_str());
        drawTextAt(dl, font, size, ImVec2(x, y - 1.5f), outline, t.text.c_str());
        drawTextAt(dl, font, size, ImVec2(x, y + 1.5f), outline, t.text.c_str());
        drawTextAt(dl, font, size, ImVec2(x, y), col, t.text.c_str());
    }
}

// 13. 敌人头顶血条（杂兵 / 队长）
void drawEnemyBars(ImDrawList* dl, const HudSnapshot& snap, ImFont* font)
{
    for (const HudEnemyBar& b : snap.enemyBars) {
        const float alpha = std::clamp(b.alpha, 0.0f, 1.0f);
        if (alpha <= 0.02f) continue;
        const float w = 62.0f;
        const float h = 7.0f;
        const ImVec2 p(std::round(b.pos.x - w * 0.5f), std::round(b.pos.y));
        if (!b.name.empty()) {
            constexpr float kNameSize = 12.0f;
            const ImVec2 ns = calcTextSize(font, kNameSize, b.name.c_str());
            drawTextAt(dl, font, kNameSize, ImVec2(std::round(b.pos.x - ns.x * 0.5f), p.y - ns.y - 2.0f),
                       IM_COL32(240, 240, 240, static_cast<int>(alpha * 220.0f)), b.name.c_str());
        }
        dl->AddRectFilled(ImVec2(p.x - 1.0f, p.y - 1.0f), ImVec2(p.x + w + 1.0f, p.y + h + 1.0f),
                          IM_COL32(8, 8, 10, static_cast<int>(alpha * 200.0f)), 3.0f);
        dl->AddRectFilled(ImVec2(p.x, p.y), ImVec2(p.x + w, p.y + h),
                          IM_COL32(42, 42, 48, static_cast<int>(alpha * 210.0f)), 2.0f);
        const float frac = b.hitsMode
                               ? (b.hitsMax > 0 ? std::clamp(1.0f - static_cast<float>(b.hitsCur) /
                                                                               static_cast<float>(b.hitsMax),
                                                             0.0f, 1.0f)
                                                : 0.0f)
                               : std::clamp(b.frac, 0.0f, 1.0f);
        if (frac > 0.01f) {
            const ImU32 fill = b.staggered ? IM_COL32(255, 205, 90, static_cast<int>(alpha * 245.0f))
                                           : IM_COL32(230, 86, 62, static_cast<int>(alpha * 245.0f));
            dl->AddRectFilled(ImVec2(p.x, p.y), ImVec2(p.x + w * frac, p.y + h), fill, 2.0f);
        }
        // 状态点（破盾硬直 / 水湿 / 灼烧）
        float dotX = p.x;
        auto dot = [&](ImU32 c) {
            dl->AddCircleFilled(ImVec2(dotX + 3.5f, p.y + h + 6.0f), 3.0f, c, 10);
            dotX += 10.0f;
        };
        if (b.staggered) dot(IM_COL32(255, 210, 90, static_cast<int>(alpha * 245.0f)));
        if (b.wet) dot(IM_COL32(90, 165, 245, static_cast<int>(alpha * 245.0f)));
        if (b.burning) dot(IM_COL32(245, 130, 45, static_cast<int>(alpha * 245.0f)));
    }
}

// 14. Boss / 队长顶部血条
void drawBossBar(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font, float y)
{
    const HudBossBar& b = snap.bossBar;
    if (!b.visible) return;
    const float w = std::min(460.0f, ds.x - 120.0f);
    const float h = 12.0f;
    const float x = (ds.x - w) * 0.5f;
    if (!b.name.empty()) {
        constexpr float kNameSize = 17.0f;
        const ImVec2 ns = calcTextSize(font, kNameSize, b.name.c_str());
        const ImVec2 np((ds.x - ns.x) * 0.5f, y - ns.y - 4.0f);
        dl->AddRectFilled(ImVec2(np.x - 8.0f, np.y - 3.0f),
                          ImVec2(np.x + ns.x + 8.0f, np.y + ns.y + 3.0f),
                          IM_COL32(6, 6, 8, 190), 4.0f);
        drawTextAt(dl, font, kNameSize, np, IM_COL32(245, 240, 228, 245), b.name.c_str());
    }
    dl->AddRectFilled(ImVec2(x - 2.0f, y - 2.0f), ImVec2(x + w + 2.0f, y + h + 2.0f),
                      IM_COL32(6, 6, 8, 215), 5.0f);
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(46, 34, 34, 225), 3.0f);
    const float frac = std::clamp(b.frac, 0.0f, 1.0f);
    if (frac > 0.005f) {
        const ImU32 fill = b.shieldPhase ? IM_COL32(120, 150, 200, 240) : IM_COL32(222, 78, 56, 245);
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w * frac, y + h), fill, 3.0f);
        dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w * frac, y + h * 0.42f),
                          IM_COL32(255, 255, 255, 38), 3.0f);
    }
    dl->AddRect(ImVec2(x - 1.0f, y - 1.0f), ImVec2(x + w + 1.0f, y + h + 1.0f),
                IM_COL32(240, 230, 210, 80), 4.0f, 0, 1.2f);
    if (!b.phaseText.empty()) {
        constexpr float kPhaseSize = 13.0f;
        const ImVec2 ps = calcTextSize(font, kPhaseSize, b.phaseText.c_str());
        drawTextAt(dl, font, kPhaseSize, ImVec2((ds.x - ps.x) * 0.5f, y + h + 5.0f),
                   IM_COL32(238, 224, 190, 225), b.phaseText.c_str());
    }
    float dotX = x + w - 8.0f;
    auto dot = [&](ImU32 c) {
        dl->AddCircleFilled(ImVec2(dotX, y - 10.0f), 4.0f, c, 12);
        dotX -= 13.0f;
    };
    if (b.burning) dot(IM_COL32(245, 130, 45, 245));
    if (b.wet) dot(IM_COL32(90, 165, 245, 245));
    if (b.staggered) dot(IM_COL32(255, 210, 90, 245));
}

// 11a. M3 E 交互提示（底部居中，操作提示上方）
void drawInteractPrompt(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (snap.prompt.empty() || snap.fadeAlpha > 0.02f) return;
    constexpr float kFontSize = 17.0f;
    // 左侧已画 E 键帽：去掉文案开头重复的「按 E 」，避免显示成「[E] 按 E 取走…」，并按正文宽度排版。
    std::string_view promptView(snap.prompt);
    constexpr std::string_view kPromptPrefix = "按 E ";
    constexpr std::string_view kPromptPrefixCompact = "按E ";
    if (promptView.starts_with(kPromptPrefix)) promptView.remove_prefix(kPromptPrefix.size());
    else if (promptView.starts_with(kPromptPrefixCompact)) promptView.remove_prefix(kPromptPrefixCompact.size());
    const std::string promptBody(promptView);
    const ImVec2 textSize = calcTextSize(font, kFontSize, promptBody.c_str());
    const float badge = 30.0f;
    const float padX = 14.0f;
    const float padY = 8.0f;
    const float gap = 10.0f;
    const float totalW = badge + gap + textSize.x;
    const float boxW = totalW + padX * 2.0f;
    const float boxH = std::max(badge, textSize.y) + padY * 2.0f;
    const float x = (ds.x - boxW) * 0.5f;
    const float y = ds.y - 78.0f - boxH;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + boxW, y + boxH), IM_COL32(12, 14, 18, 180), 10.0f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + boxW, y + boxH), IM_COL32(240, 240, 240, 50), 10.0f, 0, 1.0f);
    // E 键帽
    const ImVec2 bMin(x + padX, y + (boxH - badge) * 0.5f);
    dl->AddRectFilled(bMin, ImVec2(bMin.x + badge, bMin.y + badge), IM_COL32(236, 232, 220, 235), 6.0f);
    dl->AddRect(bMin, ImVec2(bMin.x + badge, bMin.y + badge), IM_COL32(40, 34, 28, 230), 6.0f, 0, 1.5f);
    drawTextCentered(dl, font, 18.0f, ImVec2(bMin.x + badge * 0.5f, bMin.y + badge * 0.5f),
                     IM_COL32(30, 26, 22, 255), "E");
    drawTextAt(dl, font, kFontSize,
               ImVec2(bMin.x + badge + gap, y + (boxH - textSize.y) * 0.5f), kColText,
               promptBody.c_str());
}

// 11e. G8 底部机制进度条 + 文字（风铃/火盆序列以外的连续机制：叶片、木箱、淤泥、水位、火蔓延、护盾）
void drawMechanicProgress(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (snap.mechanicProgress.empty() || snap.fadeAlpha > 0.02f) return;
    constexpr float kFontSize = 15.0f;
    const ImVec2 size = calcTextSize(font, kFontSize, snap.mechanicProgress.c_str());
    const float barW = std::max(size.x + 28.0f, 260.0f);
    const float barH = 8.0f;
    const float cx = ds.x * 0.5f;
    const float y = ds.y - 118.0f;
    const float x0 = cx - barW * 0.5f;
    dl->AddRectFilled(ImVec2(x0, y), ImVec2(x0 + barW, y + barH), IM_COL32(0, 0, 0, 150), 4.0f);
    if (snap.mechanicProgressFrac >= 0.0f) {
        const float f = std::clamp(snap.mechanicProgressFrac, 0.0f, 1.0f);
        dl->AddRectFilled(ImVec2(x0 + 1.5f, y + 1.5f), ImVec2(x0 + 1.5f + (barW - 3.0f) * f, y + barH - 1.5f),
                          IM_COL32(236, 186, 88, 235), 3.0f);
    }
    dl->AddRect(ImVec2(x0, y), ImVec2(x0 + barW, y + barH), IM_COL32(255, 255, 255, 46), 4.0f, 0, 1.0f);
    drawTextCentered(dl, font, kFontSize, ImVec2(cx, y - 12.0f), kColText,
                     snap.mechanicProgress.c_str());
}

// 11f. G8 Q 锁定标记（菱形环 + 名称与距离）
void drawLockMarker(ImDrawList* dl, const HudSnapshot& snap, ImFont* font)
{
    if (!snap.lockVisible) return;
    constexpr float kFontSize = 13.0f;
    const ImVec2 c(snap.lockScreen.x, snap.lockScreen.y);
    const float r = 16.0f;
    const ImVec2 pts[4] = {ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r),
                           ImVec2(c.x - r, c.y)};
    dl->AddPolyline(pts, 4, IM_COL32(255, 232, 150, 235), ImDrawFlags_Closed, 1.8f);
    dl->AddCircleFilled(c, 2.2f, IM_COL32(255, 240, 200, 210));
    char buf[128];
    std::snprintf(buf, sizeof(buf), "%s · %.0fm", snap.lockName.empty() ? "锁定" : snap.lockName.c_str(),
                  static_cast<double>(snap.lockDistance));
    drawTextCentered(dl, font, kFontSize, ImVec2(c.x, c.y - r - 16.0f), IM_COL32(255, 236, 170, 240), buf);
}

// 11b. M3 序列进度（右上角小面板）
void drawSequenceProgress(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (snap.sequenceProgress.empty() || snap.fadeAlpha > 0.02f) return;
    constexpr float kFontSize = 15.0f;
    const ImVec2 size = calcTextSize(font, kFontSize, snap.sequenceProgress.c_str());
    const float padX = 12.0f;
    const float padY = 7.0f;
    const float x = ds.x - size.x - padX * 2.0f - 16.0f;
    const float y = 16.0f;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + size.x + padX * 2.0f, y + size.y + padY * 2.0f),
                      IM_COL32(0, 0, 0, 140), 8.0f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + size.x + padX * 2.0f, y + size.y + padY * 2.0f),
                IM_COL32(255, 255, 255, 30), 8.0f, 0, 1.0f);
    drawTextAt(dl, font, kFontSize, ImVec2(x + padX, y + padY), kColText, snap.sequenceProgress.c_str());
}

// 11c. M3 日记纸张弹窗
void drawDiaryPopup(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (snap.diaryText.empty()) return;
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ds, IM_COL32(0, 0, 0, 140));
    const float paperW = std::min(760.0f, ds.x - 120.0f);
    const float padX = 34.0f;
    const float padY = 28.0f;
    const float titleSize = 24.0f;
    const float bodySize = 18.0f;
    const float wrapW = std::max(160.0f, paperW - padX * 2.0f);
    const ImVec2 bodyMeasure = calcTextSize(font, bodySize, snap.diaryText.c_str());
    // 估算换行后的正文高度（按每行 wrapW 粗算）
    const int approxLines = std::max(1, static_cast<int>(std::ceil(bodyMeasure.x / wrapW)));
    const float bodyH = static_cast<float>(approxLines) * (bodySize * 1.55f) + 8.0f;
    const float paperH = padY * 2.0f + titleSize + 18.0f + bodyH + 28.0f;
    const float x = (ds.x - paperW) * 0.5f;
    const float y = (ds.y - paperH) * 0.5f;
    // 纸张底色与边框
    dl->AddRectFilled(ImVec2(x + 4.0f, y + 6.0f), ImVec2(x + paperW + 4.0f, y + paperH + 6.0f),
                      IM_COL32(0, 0, 0, 90), 6.0f);
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + paperW, y + paperH), IM_COL32(242, 232, 207, 250), 6.0f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + paperW, y + paperH), IM_COL32(96, 74, 48, 235), 6.0f, 0, 2.0f);
    const ImU32 ink = IM_COL32(54, 40, 28, 255);
    const char* title = snap.diaryTitle.empty() ? "手记" : snap.diaryTitle.c_str();
    drawTextAt(dl, font, titleSize, ImVec2(x + padX, y + padY), ink, title);
    dl->AddLine(ImVec2(x + padX, y + padY + titleSize + 8.0f),
                ImVec2(x + paperW - padX, y + padY + titleSize + 8.0f), IM_COL32(120, 96, 64, 140), 1.0f);
    const float bodyY = y + padY + titleSize + 18.0f;
    dl->AddText(font, bodySize, ImVec2(x + padX, bodyY), ink, snap.diaryText.c_str(), nullptr, wrapW);
    drawTextAt(dl, font, 14.0f,
               ImVec2(x + paperW - padX - calcTextSize(font, 14.0f, "按 E 关闭").x, y + paperH - 28.0f),
               IM_COL32(96, 74, 48, 200), "按 E 关闭");
}

// 11d. M3 演出黑边 + 字幕
void drawLetterbox(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (snap.letterbox) {
        const float barH = std::max(48.0f, ds.y * 0.11f);
        dl->AddRectFilled(ImVec2(0.0f, 0.0f), ImVec2(ds.x, barH), IM_COL32(0, 0, 0, 245));
        dl->AddRectFilled(ImVec2(0.0f, ds.y - barH), ImVec2(ds.x, ds.y), IM_COL32(0, 0, 0, 245));
    }
    if (snap.subtitle.empty()) return;
    constexpr float kFontSize = 20.0f;
    const float barH = snap.letterbox ? std::max(48.0f, ds.y * 0.11f) : 60.0f;
    const float y = ds.y - barH - 48.0f;
    const ImVec2 size = calcTextSize(font, kFontSize, snap.subtitle.c_str());
    const float x = (ds.x - size.x) * 0.5f;
    dl->AddRectFilled(ImVec2(x - 16.0f, y - 8.0f), ImVec2(x + size.x + 16.0f, y + size.y + 8.0f),
                      IM_COL32(0, 0, 0, 150), 6.0f);
    drawTextAt(dl, font, kFontSize, ImVec2(x, y), IM_COL32(246, 244, 238, 255), snap.subtitle.c_str());
}

// 15. M6：当前目标（左上角；故事 / 对话 / 暂停时隐藏）
void drawObjective(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (!objectiveVisible(snap)) return;
    constexpr float kFontSize = 15.0f;
    const ImVec2 size = calcTextSize(font, kFontSize, snap.objective.c_str());
    const float padX = 12.0f;
    const float padY = 7.0f;
    const float x = 16.0f;
    const float y = 16.0f;
    const ImVec2 bmax(x + size.x + padX * 2.0f, y + size.y + padY * 2.0f);
    dl->AddRectFilled(ImVec2(x, y), bmax, IM_COL32(0, 0, 0, 140), 8.0f);
    dl->AddRect(ImVec2(x, y), bmax, IM_COL32(255, 255, 255, 34), 8.0f, 0, 1.0f);
    drawTextAt(dl, font, kFontSize, ImVec2(x + padX, y + padY), IM_COL32(246, 240, 222, 240),
               snap.objective.c_str());
    (void)ds;
}

// 16. M6：村庄 NPC 对话（底部面板；1..2 选项 → reply）
void drawDialogue(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (!snap.dialogueOpen || snap.fadeAlpha > 0.02f) return;
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ds, IM_COL32(0, 0, 0, 110));
    const float panelW = std::min(840.0f, ds.x - 120.0f);
    const float padX = 30.0f;
    const float padY = 22.0f;
    const float wrapW = std::max(180.0f, panelW - padX * 2.0f);
    const float bodySize = 18.0f;
    const ImVec2 bodyMeasure = calcTextSize(font, bodySize, snap.dialogueText.c_str());
    const int bodyLines = std::max(1, static_cast<int>(std::ceil(bodyMeasure.x / wrapW)));
    const float bodyH = static_cast<float>(bodyLines) * (bodySize * 1.5f);
    const std::string& bodyText = snap.dialogueReply.empty() ? snap.dialogueText : snap.dialogueReply;
    const ImVec2 replyMeasure = calcTextSize(font, bodySize, bodyText.c_str());
    const int replyLines = std::max(1, static_cast<int>(std::ceil(replyMeasure.x / wrapW)));
    const float replyH = static_cast<float>(replyLines) * (bodySize * 1.5f);
    const float optH = snap.dialogueOptions.empty() ? 0.0f
                                                    : 10.0f + 30.0f * static_cast<float>(snap.dialogueOptions.size());
    const float panelH = padY * 2.0f + 24.0f + 10.0f + bodyH + std::max(optH, replyH) + 26.0f;
    const float x = (ds.x - panelW) * 0.5f;
    const float y = ds.y - panelH - 54.0f;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + panelW, y + panelH), IM_COL32(14, 16, 22, 232), 12.0f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + panelW, y + panelH), IM_COL32(240, 226, 190, 70), 12.0f, 0, 1.5f);
    const ImU32 gold = IM_COL32(244, 214, 150, 255);
    drawTextAt(dl, font, 20.0f, ImVec2(x + padX, y + padY), gold, snap.dialogueSpeaker.c_str());
    dl->AddLine(ImVec2(x + padX, y + padY + 30.0f), ImVec2(x + panelW - padX, y + padY + 30.0f),
                IM_COL32(240, 226, 190, 48), 1.0f);
    float ty = y + padY + 40.0f;
    if (snap.dialogueReply.empty()) {
        dl->AddText(font, bodySize, ImVec2(x + padX, ty), IM_COL32(244, 242, 236, 250),
                    snap.dialogueText.c_str(), nullptr, wrapW);
        ty += bodyH + 10.0f;
        for (size_t i = 0; i < snap.dialogueOptions.size(); ++i) {
            char buf[8];
            std::snprintf(buf, sizeof(buf), "%d. ", static_cast<int>(i) + 1);
            std::string line = std::string(buf) + snap.dialogueOptions[i];
            drawTextAt(dl, font, 17.0f, ImVec2(x + padX + 6.0f, ty), IM_COL32(214, 228, 246, 240), line.c_str());
            ty += 30.0f;
        }
    } else {
        dl->AddText(font, bodySize, ImVec2(x + padX, ty), IM_COL32(244, 242, 236, 250),
                    snap.dialogueReply.c_str(), nullptr, wrapW);
    }
    const char* closeHint = "1 / 2 选择 · E / Esc 关闭";
    const ImVec2 chSize = calcTextSize(font, 13.0f, closeHint);
    drawTextAt(dl, font, 13.0f, ImVec2(x + panelW - padX - chSize.x, y + panelH - 26.0f), IM_COL32(220, 214, 196, 160), closeHint);
}

// 17. M6：主菜单 / 标题画面（新游戏 / 继续游戏）
void drawTitleMenu(HudSnapshot& snap, ImVec2 ds)
{
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (dl) {
        // 深色背景 + 三元素色带（风 / 水 / 火）
        dl->AddRectFilled(ImVec2(0.0f, 0.0f), ds, IM_COL32(8, 10, 16, 238));
        const float bandY = ds.y * 0.16f;
        const float w = ds.x / 3.0f;
        dl->AddRectFilledMultiColor(ImVec2(0.0f, bandY), ImVec2(w, bandY + 5.0f),
                                    IM_COL32(46, 156, 139, 220), IM_COL32(46, 156, 139, 30),
                                    IM_COL32(46, 156, 139, 30), IM_COL32(46, 156, 139, 220));
        dl->AddRectFilled(ImVec2(w, bandY), ImVec2(w * 2.0f, bandY + 5.0f),
                          IM_COL32(59, 127, 196, 200));
        dl->AddRectFilled(ImVec2(w * 2.0f, bandY), ImVec2(ds.x, bandY + 5.0f),
                          IM_COL32(217, 116, 43, 200));
    }
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.52f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(36.0f, 30.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FramePadding, ImVec2(14.0f, 12.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f, 12.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_FrameRounding, 8.0f);
    ImGui::PushStyleColor(ImGuiCol_WindowBg, ImVec4(0.05f, 0.06f, 0.09f, 0.90f));
    ImGui::PushStyleColor(ImGuiCol_Border, ImVec4(0.95f, 0.86f, 0.65f, 0.28f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.14f, 0.22f, 0.30f, 0.96f));
    ImGui::PushStyleColor(ImGuiCol_ButtonHovered, ImVec4(0.24f, 0.38f, 0.50f, 1.0f));
    ImGui::PushStyleColor(ImGuiCol_ButtonActive, ImVec4(0.20f, 0.32f, 0.44f, 1.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize |
                                   ImGuiWindowFlags_NoNav;
    ImGui::Begin("##titlemenu", nullptr, flags);
    constexpr float kMenuW = 320.0f;
    auto centerText = [&](const char* text, float scale) {
        ImGui::SetWindowFontScale(scale);
        const float tw = ImGui::CalcTextSize(text).x;
        if (tw < kMenuW) ImGui::SetCursorPosX((kMenuW - tw) * 0.5f + 12.0f);
        ImGui::TextUnformatted(text);
        ImGui::SetWindowFontScale(1.0f);
    };
    centerText(snap.titleText.empty() ? "三塔之村" : snap.titleText.c_str(), 2.4f);
    centerText(snap.titleSubtitle.empty() ? "ThreeTower" : snap.titleSubtitle.c_str(), 1.05f);
    ImGui::Dummy(ImVec2(0.0f, 12.0f));
    if (ImGui::Button(snap.titleNewLabel.empty() ? "新游戏" : snap.titleNewLabel.c_str(), ImVec2(-1.0f, 48.0f)))
        snap.menuNew = true;
    if (!snap.titleCanContinue) ImGui::BeginDisabled();
    if (ImGui::Button(snap.titleContinueLabel.empty() ? "继续游戏" : snap.titleContinueLabel.c_str(),
                      ImVec2(-1.0f, 48.0f)))
        snap.menuContinue = true;
    if (!snap.titleCanContinue) ImGui::EndDisabled();
    if (!snap.titleCanContinue) {
        const char* ns = snap.titleNoSave.empty() ? "暂无存档" : snap.titleNoSave.c_str();
        centerText(ns, 0.95f);
    }
    ImGui::Dummy(ImVec2(0.0f, 6.0f));
    centerText(snap.titleHint.empty() ? "点击按钮开始" : snap.titleHint.c_str(), 0.95f);
    ImGui::End();
    ImGui::PopStyleColor(5);
    ImGui::PopStyleVar(4);
}

// 18. P2：Tab 元素轮盘（风 / 水 / 火 / 取消；数字标记；当前元素高亮；宝珠与蓄力可用状态）
void drawWheel(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (!snap.wheelOpen) return;
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ds, IM_COL32(4, 6, 10, 168));
    const float panelW = std::min(640.0f, ds.x - 80.0f);
    const float panelH = 290.0f;
    const float x = (ds.x - panelW) * 0.5f;
    const float y = (ds.y - panelH) * 0.5f;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + panelW, y + panelH), IM_COL32(12, 15, 24, 238), 16.0f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + panelW, y + panelH), IM_COL32(240, 220, 170, 84), 16.0f, 0, 2.0f);
    const char* title = "元素轮盘";
    constexpr float kTitleSize = 24.0f;
    const ImVec2 ts = calcTextSize(font, kTitleSize, title);
    drawTextAt(dl, font, kTitleSize, ImVec2(x + (panelW - ts.x) * 0.5f, y + 20.0f),
               IM_COL32(246, 236, 210, 250), title);
    const char* sub = "1 / 2 / 3 选择并切换 · 再按 Tab / 4 / Esc 取消 · 世界已冻结";
    constexpr float kSubSize = 13.0f;
    const ImVec2 ss = calcTextSize(font, kSubSize, sub);
    drawTextAt(dl, font, kSubSize, ImVec2(x + (panelW - ss.x) * 0.5f, y + 52.0f),
               IM_COL32(210, 214, 224, 170), sub);

    const char* labels[4] = {"风", "水", "火", "取消"};
    const char* keys[4] = {"1", "2", "3", "4"};
    const float slotR = 42.0f;
    const float gap = panelW / 4.0f;
    const float cy = y + 150.0f;
    for (int i = 0; i < 4; ++i) {
        const ImVec2 c(x + gap * (static_cast<float>(i) + 0.5f), cy);
        const bool active = i == static_cast<int>(snap.element);
        if (i < 3) {
            const bool hasOrb = snap.hasOrb[i];
            if (active) {
                dl->AddCircle(c, slotR + 8.0f, IM_COL32(246, 226, 170, 230), 48, 3.0f);
                dl->AddCircle(c, slotR + 3.5f, IM_COL32(246, 226, 170, 90), 48, 1.5f);
            }
            if (hasOrb) {
                dl->AddCircleFilled(c, slotR, kElementColors[i], 48);
                dl->AddCircleFilled(ImVec2(c.x - 12.0f, c.y - 14.0f), 10.0f, IM_COL32(255, 255, 255, 46), 20);
            } else {
                dl->AddCircleFilled(c, slotR, IM_COL32(22, 24, 30, 230), 48);
                dl->AddCircleFilled(c, slotR - 1.0f, withAlpha(kElementColors[i], 64), 48);
            }
            dl->AddCircle(c, slotR, withAlpha(kColOutline, 235), 48, 2.0f);
            drawTextCentered(dl, font, 24.0f, ImVec2(c.x, c.y - 1.0f),
                             IM_COL32(248, 248, 248, hasOrb ? 250 : 150), labels[i]);
            if (!hasOrb) drawLockBadge(dl, ImVec2(c.x + slotR - 10.0f, c.y + slotR - 12.0f));
            // 数字标记
            dl->AddCircleFilled(ImVec2(c.x, c.y + slotR + 18.0f), 12.0f, IM_COL32(26, 30, 40, 235), 24);
            dl->AddCircle(ImVec2(c.x, c.y + slotR + 18.0f), 12.0f, IM_COL32(240, 226, 186, 120), 24, 1.2f);
            drawTextCentered(dl, font, 14.0f, ImVec2(c.x, c.y + slotR + 17.0f), IM_COL32(246, 238, 214, 240),
                             keys[i]);
            // 宝珠 / 蓄力可用状态
            std::string stateText;
            if (!hasOrb) {
                stateText = "未得宝珠 · 仅基础";
                if (snap.cooldown > 0.0f) {
                    char buf[32];
                    std::snprintf(buf, sizeof(buf), " · 冷却 %.1fs", static_cast<double>(snap.cooldown));
                    stateText += buf;
                }
            } else if (snap.cooldown > 0.0f) {
                char buf[48];
                std::snprintf(buf, sizeof(buf), "宝珠 · 冷却 %.1fs", static_cast<double>(snap.cooldown));
                stateText = buf;
            } else {
                stateText = "宝珠 · 可蓄力";
            }
            if (active) stateText += " · 当前";
            const ImVec2 st = calcTextSize(font, 12.0f, stateText.c_str());
            drawTextAt(dl, font, 12.0f, ImVec2(c.x - st.x * 0.5f, c.y + slotR + 36.0f),
                       active ? IM_COL32(246, 226, 170, 235) : IM_COL32(206, 212, 224, 200),
                       stateText.c_str());
        } else {
            // 取消槽
            dl->AddCircleFilled(c, slotR, IM_COL32(28, 30, 36, 230), 48);
            dl->AddCircle(c, slotR, IM_COL32(220, 190, 160, 140), 48, 2.0f);
            drawTextCentered(dl, font, 18.0f, ImVec2(c.x, c.y - 1.0f), IM_COL32(236, 226, 210, 230), labels[i]);
            dl->AddCircleFilled(ImVec2(c.x, c.y + slotR + 18.0f), 12.0f, IM_COL32(26, 30, 40, 235), 24);
            dl->AddCircle(ImVec2(c.x, c.y + slotR + 18.0f), 12.0f, IM_COL32(240, 226, 186, 120), 24, 1.2f);
            drawTextCentered(dl, font, 14.0f, ImVec2(c.x, c.y + slotR + 17.0f), IM_COL32(246, 238, 214, 240),
                             keys[i]);
            const char* st = "保持当前元素";
            const ImVec2 stSz = calcTextSize(font, 12.0f, st);
            drawTextAt(dl, font, 12.0f, ImVec2(c.x - stSz.x * 0.5f, c.y + slotR + 36.0f),
                       IM_COL32(206, 212, 224, 190), st);
        }
    }
    const char* hint = "1 / 2 / 3 选择风 / 水 / 火并立即切换 · 再按 Tab / 4 / Esc 取消";
    constexpr float kHintSize = 14.0f;
    const ImVec2 hs = calcTextSize(font, kHintSize, hint);
    drawTextAt(dl, font, kHintSize, ImVec2(x + (panelW - hs.x) * 0.5f, y + panelH - 30.0f),
               IM_COL32(214, 218, 226, 190), hint);
}

// A4：顶部罗盘条（外景三堡垒 / 已取宝珠后的建筑方位与距离）。
void drawCompass(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (!snap.compassVisible || snap.compassMarkers.empty()) return;
    const float w = std::min(520.0f, ds.x * 0.62f);
    const float h = 38.0f;
    const float x = (ds.x - w) * 0.5f;
    const float y = 64.0f;
    dl->AddRectFilled(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(16, 18, 24, 150), 10.0f);
    dl->AddRect(ImVec2(x, y), ImVec2(x + w, y + h), IM_COL32(220, 226, 236, 60), 10.0f, 0, 1.2f);
    // 中心刻度与 ±45° 刻度
    for (int i = -2; i <= 2; ++i) {
        const float tx = x + w * 0.5f + (static_cast<float>(i) * 45.0f / 90.0f) * (w * 0.5f - 18.0f);
        const float len = (i == 0) ? 10.0f : 5.0f;
        dl->AddLine(ImVec2(tx, y + 4.0f), ImVec2(tx, y + 4.0f + len),
                    IM_COL32(230, 230, 235, i == 0 ? 190 : 90), i == 0 ? 2.0f : 1.0f);
    }
    for (const HudCompassMarker& m : snap.compassMarkers) {
        const float bearing = std::clamp(m.bearingDeg, -90.0f, 90.0f);
        const float cx = x + w * 0.5f + (bearing / 90.0f) * (w * 0.5f - 18.0f);
        const ImU32 col = IM_COL32(static_cast<int>(std::clamp(m.color.r, 0.0f, 1.0f) * 255.0f),
                                   static_cast<int>(std::clamp(m.color.g, 0.0f, 1.0f) * 255.0f),
                                   static_cast<int>(std::clamp(m.color.b, 0.0f, 1.0f) * 255.0f),
                                   m.primary ? 245 : 185);
        const float r = m.primary ? 7.5f : 5.5f;
        const ImVec2 c(cx, y + 19.0f);
        dl->AddQuadFilled(ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r),
                          ImVec2(c.x - r, c.y), col);
        dl->AddQuad(ImVec2(c.x, c.y - r), ImVec2(c.x + r, c.y), ImVec2(c.x, c.y + r),
                    ImVec2(c.x - r, c.y), IM_COL32(12, 12, 16, 220), 1.2f);
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%s %dm", m.label.c_str(), static_cast<int>(std::lround(m.distance)));
        const ImVec2 ts = calcTextSize(font, 11.0f, buf);
        const float lx = std::clamp(c.x - ts.x * 0.5f, x, std::max(x, x + w - ts.x));
        const float ly = y + h + 2.0f;
        // 标签画在罗盘底板下方，补半透明深色底胶囊，避免在浅色草地上几乎看不清。
        dl->AddRectFilled(ImVec2(lx - 4.0f, ly - 1.0f), ImVec2(lx + ts.x + 4.0f, ly + ts.y + 1.0f),
                          IM_COL32(16, 18, 24, 180), 4.0f);
        drawTextAt(dl, font, 11.0f, ImVec2(lx, ly), withAlpha(col, m.primary ? 235 : 185), buf);
    }
}

// A6：NPC 可见标记（脚底光圈 + 名牌 + 距离；30m 内显示）。
void drawWorldMarkers(ImDrawList* dl, const HudSnapshot& snap, ImFont* font)
{
    for (const HudWorldMarker& m : snap.worldMarkers) {
        if (!m.visible) continue;
        const ImU32 col = IM_COL32(255, 224, 150, 230);
        const ImVec2 feet(m.feetPos.x, m.feetPos.y);
        dl->AddCircle(feet, 20.0f, IM_COL32(255, 224, 150, 110), 28, 2.0f);
        dl->AddCircle(feet, 26.0f, IM_COL32(255, 224, 150, 55), 28, 1.2f);
        dl->AddCircleFilled(feet, 3.5f, col, 12);
        char buf[96];
        std::snprintf(buf, sizeof(buf), "%s · %dm", m.label.c_str(), static_cast<int>(std::lround(m.distance)));
        const ImVec2 ts = calcTextSize(font, 13.0f, buf);
        const ImVec2 pos(m.screenPos.x - ts.x * 0.5f, m.screenPos.y - 18.0f);
        dl->AddRectFilled(ImVec2(pos.x - 4.0f, pos.y - 2.0f), ImVec2(pos.x + ts.x + 4.0f, pos.y + ts.y + 2.0f),
                          IM_COL32(14, 16, 22, 145), 4.0f);
        drawTextAt(dl, font, 13.0f, pos, col, buf);
    }
}

// A3：屏幕中心准星（元素色圆点 + 四向短刻度；蓄力外扩进度环；冷却时暗环）。
void drawCrosshair(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds)
{
    const CrosshairState cs = computeCrosshair(snap);
    if (!cs.visible) return;
    const ImVec2 c(ds.x * 0.5f, ds.y * 0.5f);
    const ImU32 col = IM_COL32(static_cast<int>(std::clamp(cs.color.r, 0.0f, 1.0f) * 255.0f),
                               static_cast<int>(std::clamp(cs.color.g, 0.0f, 1.0f) * 255.0f),
                               static_cast<int>(std::clamp(cs.color.b, 0.0f, 1.0f) * 255.0f), 235);
    const float gap = 5.0f + (cs.charging ? cs.chargeFrac * 6.0f : 0.0f);
    const float len = 5.0f;
    // 中心圆点 + 四向刻度
    dl->AddCircleFilled(c, cs.channeling ? 2.6f : 2.0f, col, 12);
    dl->AddLine(ImVec2(c.x - gap - len, c.y), ImVec2(c.x - gap, c.y), col, 2.0f);
    dl->AddLine(ImVec2(c.x + gap, c.y), ImVec2(c.x + gap + len, c.y), col, 2.0f);
    dl->AddLine(ImVec2(c.x, c.y - gap - len), ImVec2(c.x, c.y - gap), col, 2.0f);
    dl->AddLine(ImVec2(c.x, c.y + gap), ImVec2(c.x, c.y + gap + len), col, 2.0f);
    // 外圈：蓄力进度 / 冷却 / 通道
    if (cs.charging) {
        const float r = 16.0f + cs.chargeFrac * 6.0f;
        dl->AddCircle(c, r, withAlpha(col, 70), 32, 1.5f);
        dl->PathArcTo(c, r, -kPi * 0.5f, -kPi * 0.5f + kTwoPi * cs.chargeFrac, 32);
        dl->PathStroke(withAlpha(col, 235), 0, 2.4f);
    } else if (cs.channeling) {
        dl->AddCircle(c, 15.0f, withAlpha(col, 150), 32, 1.8f);
        dl->AddCircle(c, 20.0f, withAlpha(col, 70), 32, 1.2f);
    } else if (cs.cooldownFrac > 0.001f) {
        dl->AddCircle(c, 16.0f, IM_COL32(160, 165, 175, 80), 32, 1.5f);
        dl->PathArcTo(c, 16.0f, -kPi * 0.5f, -kPi * 0.5f + kTwoPi * (1.0f - cs.cooldownFrac), 32);
        dl->PathStroke(withAlpha(col, 150), 0, 1.8f);
    }
}

// D5：死亡演出（红色渐晕 + 「你倒下了」+ 失败原因）。
void drawDeathOverlay(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (!snap.deathScreen) return;
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ds, IM_COL32(70, 8, 8, 120));
    const float bw = ds.x * 0.16f;
    const float bh = ds.y * 0.16f;
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(ds.x, bh), IM_COL32(140, 16, 16, 150),
                                IM_COL32(140, 16, 16, 150), IM_COL32(140, 16, 16, 0), IM_COL32(140, 16, 16, 0));
    dl->AddRectFilledMultiColor(ImVec2(0, ds.y - bh), ImVec2(ds.x, ds.y), IM_COL32(140, 16, 16, 0),
                                IM_COL32(140, 16, 16, 0), IM_COL32(140, 16, 16, 150), IM_COL32(140, 16, 16, 150));
    dl->AddRectFilledMultiColor(ImVec2(0, 0), ImVec2(bw, ds.y), IM_COL32(140, 16, 16, 140),
                                IM_COL32(140, 16, 16, 0), IM_COL32(140, 16, 16, 0), IM_COL32(140, 16, 16, 140));
    dl->AddRectFilledMultiColor(ImVec2(ds.x - bw, 0), ImVec2(ds.x, ds.y), IM_COL32(140, 16, 16, 0),
                                IM_COL32(140, 16, 16, 140), IM_COL32(140, 16, 16, 140), IM_COL32(140, 16, 16, 0));
    const std::string title = snap.deathTitle.empty() ? std::string("你倒下了") : snap.deathTitle;
    const ImVec2 ts = calcTextSize(font, 54.0f, title.c_str());
    drawTextAt(dl, font, 54.0f, ImVec2((ds.x - ts.x) * 0.5f, ds.y * 0.40f), IM_COL32(250, 230, 225, 245),
               title.c_str());
    if (!snap.deathText.empty()) {
        const ImVec2 rs = calcTextSize(font, 20.0f, snap.deathText.c_str());
        drawTextAt(dl, font, 20.0f, ImVec2((ds.x - rs.x) * 0.5f, ds.y * 0.40f + 70.0f),
                   IM_COL32(240, 210, 205, 220), snap.deathText.c_str());
    }
}

// D6：终章摘要面板（统计 + 返回标题）。
void drawEndingSummary(HudSnapshot& snap, ImVec2 ds)
{
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (dl) dl->AddRectFilled(ImVec2(0.0f, 0.0f), ds, IM_COL32(8, 10, 14, 170));
    ImGui::SetNextWindowPos(ImVec2(ds.x * 0.5f, ds.y * 0.5f), ImGuiCond_Always, ImVec2(0.5f, 0.5f));
    ImGui::SetNextWindowBgAlpha(0.92f);
    ImGui::PushStyleVar(ImGuiStyleVar_WindowPadding, ImVec2(36.0f, 28.0f));
    ImGui::PushStyleVar(ImGuiStyleVar_ItemSpacing, ImVec2(10.0f, 14.0f));
    const ImGuiWindowFlags flags = ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_NoMove |
                                   ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_AlwaysAutoResize;
    ImGui::Begin("##endingsummary", nullptr, flags);
    const std::string title = snap.endingTitle.empty() ? std::string("终章") : snap.endingTitle;
    const float tw = ImGui::CalcTextSize(title.c_str()).x;
    ImGui::SetCursorPosX((ImGui::GetWindowWidth() - tw) * 0.5f);
    ImGui::SetWindowFontScale(1.6f);
    ImGui::TextUnformatted(title.c_str());
    ImGui::SetWindowFontScale(1.0f);
    if (!snap.endingStats.empty()) {
        const float sw = ImGui::CalcTextSize(snap.endingStats.c_str()).x;
        ImGui::SetCursorPosX(std::max(0.0f, (ImGui::GetWindowWidth() - sw) * 0.5f));
        ImGui::TextUnformatted(snap.endingStats.c_str());
    }
    ImGui::Spacing();
    const float bw = 260.0f;
    const std::string stayLabel = snap.endingStayLabel.empty() ? std::string("留下来继续看看（默认）") : snap.endingStayLabel;
    ImGui::SetCursorPosX(std::max(0.0f, (ImGui::GetWindowWidth() - bw) * 0.5f));
    ImGui::PushStyleColor(ImGuiCol_Button, ImVec4(0.22f, 0.36f, 0.30f, 0.98f));
    if (ImGui::Button(stayLabel.c_str(), ImVec2(bw, 42.0f))) snap.endingStayRoam = true;
    ImGui::PopStyleColor();
    const char* label = snap.endingReturnLabel.empty() ? "返回标题" : snap.endingReturnLabel.c_str();
    ImGui::SetCursorPosX(std::max(0.0f, (ImGui::GetWindowWidth() - bw) * 0.5f));
    if (ImGui::Button(label, ImVec2(bw, 38.0f))) snap.endingReturnTitle = true;
    const char* hint = "E / 空格：留下来继续看看 · 鼠标可点返回标题";
    const float hw = ImGui::CalcTextSize(hint).x;
    ImGui::SetCursorPosX(std::max(0.0f, (ImGui::GetWindowWidth() - hw) * 0.5f));
    ImGui::TextDisabled("%s", hint);
    ImGui::End();
    ImGui::PopStyleVar(2);
}

} // namespace

float compassBearingDeg(float camYaw, const glm::vec2& playerPos, const glm::vec2& targetPos)
{
    const glm::vec2 f(-std::cos(camYaw), -std::sin(camYaw));
    const glm::vec2 r(-std::sin(camYaw), std::cos(camYaw));
    const glm::vec2 d = targetPos - playerPos;
    const float fwd = glm::dot(d, f);
    const float rgt = glm::dot(d, r);
    return glm::degrees(std::atan2(rgt, fwd));
}

int compassDirectionIndex(float dx, float dy)
{
    // 0=N(+Y), 1=NE, 2=E(+X), 3=SE, 4=S(-Y), 5=SW, 6=W(-X), 7=NW
    const float ang = std::atan2(dx, dy);   // 0 = +Y (north), + = clockwise toward east
    float deg = glm::degrees(ang);
    if (deg < 0.0f) deg += 360.0f;
    int idx = static_cast<int>(std::lround(deg / 45.0f)) % 8;
    return idx;
}

bool projectWorldToScreen(const glm::mat4& viewProj, const glm::vec3& world, const glm::vec2& displaySize,
                          glm::vec2& outScreen, float& outDepth)
{
    const glm::vec4 clip = viewProj * glm::vec4(world, 1.0f);
    if (clip.w <= 0.05f) return false;
    const glm::vec3 ndc = glm::vec3(clip) / clip.w;
    if (ndc.z < -1.0f || ndc.z > 1.0f) return false;
    outScreen = glm::vec2((ndc.x * 0.5f + 0.5f) * displaySize.x, (1.0f - (ndc.y * 0.5f + 0.5f)) * displaySize.y);
    outDepth = clip.w;
    return true;
}

CrosshairState computeCrosshair(const HudSnapshot& snap)
{
    CrosshairState cs;
    cs.visible = snap.showCrosshair && !snap.paused && !snap.titleMenu && !snap.wheelOpen &&
                 !snap.storyMode && !snap.dialogueOpen && !snap.storyMode && snap.fadeAlpha < 0.5f;
    const int idx = std::clamp(static_cast<int>(snap.element), 0, 2);
    // sRGB 元素色（与 kElementColors 同源：风 #2E9C8B / 水 #3B7FC4 / 火 #D9742B）
    static const float kCols[3][3] = {
        {46.0f / 255.0f, 156.0f / 255.0f, 139.0f / 255.0f},
        {59.0f / 255.0f, 127.0f / 255.0f, 196.0f / 255.0f},
        {217.0f / 255.0f, 116.0f / 255.0f, 43.0f / 255.0f},
    };
    cs.color = glm::vec3(kCols[idx][0], kCols[idx][1], kCols[idx][2]);
    if (snap.cooldownTotal > 1.0e-4f && snap.cooldown > 0.0f) {
        cs.cooldownFrac = std::clamp(snap.cooldown / snap.cooldownTotal, 0.0f, 1.0f);
    }
    cs.charging = (snap.castPhase == 1);
    cs.channeling = (snap.castPhase == 2);
    if (cs.charging && snap.chargeThreshold > 1.0e-4f) {
        cs.chargeFrac = std::clamp(snap.chargeTime / snap.chargeThreshold, 0.0f, 1.0f);
    }
    return cs;
}

bool gameplayHudSuppressed(const HudSnapshot& snap)
{
    return snap.storyMode || snap.cinematic || snap.letterbox;
}

void drawHud(HudSnapshot& snap)
{
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    if (ds.x <= 0.0f || ds.y <= 0.0f) return;

    ImFont* font = ImGui::GetFont();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (font == nullptr || dl == nullptr) return;

    if (snap.titleMenu) {
        drawFadeOverlay(dl, snap, ds);
        drawTitleMenu(snap, ds);
        return;
    }

    if (snap.wheelOpen) {
        drawWheel(dl, snap, ds, font);
        return;
    }
    if (snap.endingSummary) {
        drawEndingSummary(snap, ds);
        return;
    }
    if (snap.handbookModal) {
        drawFadeOverlay(dl, snap, ds);
        return;
    }

    const int currentIdx = std::clamp(static_cast<int>(snap.element), 0, 2);
    const ImU32 currentElementColor = kElementColors[currentIdx];
    const bool gameplayHidden = gameplayHudSuppressed(snap);
    const HudTopLayout top = computeTopLayout(snap, font);

    drawFadeOverlay(dl, snap, ds);                                  // 1
    drawFlashOverlay(dl, snap, ds);                                 // 1b 全屏闪光
    drawHurtOverlay(dl, snap, ds);                                  // 2
    if (!gameplayHidden) {
        drawBossBar(dl, snap, ds, font, top.bossY);                  // 14 Boss 血条
        if (snap.lampBarVisible && !snap.lampText.empty()) {
            const ImVec2 lp(ds.x * 0.5f, top.bossY + 72.0f);
            const ImVec2 tsz = ImGui::CalcTextSize(snap.lampText.c_str());
            drawTextAt(dl, font, 14.0f, ImVec2(lp.x - tsz.x * 0.5f, lp.y), IM_COL32(255, 226, 150, 240), snap.lampText.c_str());
            if (snap.lampHoldFrac >= 0.0f) {
                const float bw = 260.0f, bh = 5.0f;
                dl->AddRectFilled(ImVec2(lp.x - bw * 0.5f, lp.y + 20.0f), ImVec2(lp.x + bw * 0.5f, lp.y + 20.0f + bh), IM_COL32(30, 24, 14, 200));
                dl->AddRectFilled(ImVec2(lp.x - bw * 0.5f, lp.y + 20.0f), ImVec2(lp.x - bw * 0.5f + bw * std::clamp(snap.lampHoldFrac, 0.0f, 1.0f), lp.y + 20.0f + bh), IM_COL32(232, 186, 80, 245));
            }
        }
        drawEnemyBars(dl, snap, font);                              // 13 敌人头顶血条
        drawHearts(dl, snap, ds);                                   // 3
        drawElementCluster(dl, snap, ds, font, currentIdx);         // 4 + 5
        drawCrosshair(dl, snap, ds);                                // A3 屏幕中心准星
        // §12.4 准星右下：三元素独立右键场 CD 细柱 + 左 Ctrl 闪避状态徽记
        {
            const float cx = ds.x * 0.5f + 34.0f, cy = ds.y * 0.5f - 22.0f;
            const ImU32 ec[3] = {IM_COL32(46,156,139,230), IM_COL32(59,127,196,230), IM_COL32(217,116,43,230)};
            for (int k = 0; k < 3; ++k) {
                const float frac = std::clamp(snap.chargedCooldownFrac[k], 0.0f, 1.0f);
                const ImVec2 p0(cx + k * 8.0f, cy), p1(cx + k * 8.0f + 4.0f, cy + 18.0f);
                dl->AddRectFilled(p0, p1, IM_COL32(20, 24, 30, 150));
                if (frac < 0.995f) {
                    const float h = (1.0f - frac) * 18.0f;
                    dl->AddRectFilled(ImVec2(p0.x, p1.y - h), ImVec2(p1.x, p1.y), ec[k]);
                }
            }
            const bool dReady = snap.dodgeCooldownFrac <= 0.001f;
            const ImU32 dc = dReady ? IM_COL32(244, 235, 216, 235) : IM_COL32(140, 145, 160, 160);
            const ImVec2 dp(cx + 2.0f, cy + 30.0f);
            dl->AddQuadFilled(ImVec2(dp.x, dp.y - 5), ImVec2(dp.x + 5, dp.y), ImVec2(dp.x, dp.y + 5), ImVec2(dp.x - 5, dp.y), dc);
            if (!dReady) {
                const float f = std::clamp(snap.dodgeCooldownFrac, 0.0f, 1.0f);
                dl->AddRect(ImVec2(dp.x - 7, dp.y - 7), ImVec2(dp.x + 7, dp.y - 7 + 14 * (1.0f - f)), dc, 2.0f);
            }
            if (snap.showFps) {
                const float fps = ImGui::GetIO().DeltaTime > 1.0e-5f ? (1.0f / ImGui::GetIO().DeltaTime) : 0.0f;
                char fb[32]; std::snprintf(fb, sizeof(fb), "FPS %.0f", fps);
                drawTextAt(dl, font, 14.0f, ImVec2(ds.x - 95.0f, 14.0f), IM_COL32(200, 230, 180, 220), fb);
            }
        }
        drawCastBar(dl, snap, ds, font, currentElementColor);       // 6
    }
    drawInfoPanel(snap);                                            // 7（F3 调试信息，默认隐藏）
    if (!gameplayHidden && snap.invincible) {                       // G10（F1 无敌开关小字）
        drawTextAt(dl, font, 13.0f, ImVec2(ds.x - 96.0f, ds.y - 132.0f),
                   IM_COL32(255, 226, 120, 235), "无敌 ON");
    }
    if (!gameplayHidden) {
        drawObjective(dl, snap, ds, font);                          // 15 当前目标
        drawCompass(dl, snap, ds, font);                            // A4 顶部罗盘
        drawWorldMarkers(dl, snap, font);                           // A6 NPC 可见标记
        drawSequenceProgress(dl, snap, ds, font);                   // 11b
        drawMechanicProgress(dl, snap, ds, font);                   // 11e G8 机制进度
        drawLockMarker(dl, snap, font);                             // 11f G8 Q 锁定标记
        drawToast(dl, snap, ds, font, top.toastY);                  // 8
        drawFloatTexts(dl, snap, font);                             // 12 伤害/状态飘字
        drawInteractPrompt(dl, snap, ds, font);                     // 11a
    }
    drawDialogue(dl, snap, ds, font);                               // 16 村庄对话
    drawLetterbox(dl, snap, ds, font);                              // 11d
    drawDiaryPopup(dl, snap, ds, font);                             // 11c
    if (!gameplayHidden) drawControlsHint(dl, snap, ds, font);      // 10
    drawDeathOverlay(dl, snap, ds, font);                           // D5 死亡演出
    drawPauseMenu(snap, ds, font);                                  // 9 暂停菜单（可交互）
}

} // namespace game

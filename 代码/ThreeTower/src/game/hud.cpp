// M2 HUD 绘制模块：只读 HudSnapshot，全部用 ImDrawList / ImGui 绘制。
// 不依赖 Scene / GLFW / GL；调用时机为 ImGui::NewFrame() 之后、ImGui::Render() 之前。
#include "game/hud.h"

#include <algorithm>
#include <cfloat>
#include <cmath>
#include <cstdio>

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

// 1. 渐黑遮罩
void drawFadeOverlay(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds)
{
    const float alpha = std::clamp(snap.fadeAlpha, 0.0f, 1.0f);
    if (alpha <= 0.001f) return;
    dl->AddRectFilled(ImVec2(0.0f, 0.0f), ds,
                      IM_COL32(0, 0, 0, static_cast<int>(std::round(alpha * 255.0f))));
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
    const char* const kKeys[kElementCount] = {"1", "2", "3"};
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
        drawTextCentered(dl, font, 11.0f, ImVec2(center.x, center.y + 33.0f),
                         IM_COL32(240, 240, 240, isCurrent ? 220 : 110), kKeys[i]);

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
        const float duration = snap.channelDuration > 1.0e-4f ? snap.channelDuration : 2.5f;
        // 通道条是剩余时间条：channelTime 递减，进度随之收缩。
        progress = std::clamp(snap.channelTime / duration, 0.0f, 1.0f);
        fillColor = elementColor;
        label = "通道";
        std::snprintf(statusBuf, sizeof(statusBuf), "剩余 %.1f s",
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

// 7. 左上角信息面板（沿用现有小窗口样式与中文文案）
void drawInfoPanel(const HudSnapshot& snap)
{
    const ImGuiWindowFlags windowFlags =
        ImGuiWindowFlags_NoDecoration | ImGuiWindowFlags_AlwaysAutoResize |
        ImGuiWindowFlags_NoSavedSettings | ImGuiWindowFlags_NoMove | ImGuiWindowFlags_NoInputs |
        ImGuiWindowFlags_NoFocusOnAppearing | ImGuiWindowFlags_NoNav;

    ImGui::SetNextWindowPos(ImVec2(16.0f, 16.0f), ImGuiCond_Always);
    ImGui::SetNextWindowBgAlpha(0.55f);
    ImGui::Begin("##hudinfo", nullptr, windowFlags);

    const char* sceneText = snap.sceneName.empty() ? "未知" : snap.sceneName.c_str();
    const int maxHp = std::max(0, snap.maxHpHalf);
    const int hp = std::clamp(snap.hpHalf, 0, maxHp);

    ImGui::TextUnformatted("三塔之村 · M2 战斗原型");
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
void drawToast(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (snap.toast.empty()) return;

    constexpr float kFontSize = 17.0f;
    const ImVec2 textSize = calcTextSize(font, kFontSize, snap.toast.c_str());
    const float padX = 16.0f;
    const float padY = 8.0f;
    const float x = (ds.x - textSize.x) * 0.5f;
    const float y = 84.0f;
    const ImVec2 boxMin(x - padX, y - padY);
    const ImVec2 boxMax(x + textSize.x + padX, y + textSize.y + padY);

    dl->AddRectFilled(boxMin, boxMax, IM_COL32(0, 0, 0, 150), 8.0f);
    dl->AddRect(boxMin, boxMax, IM_COL32(255, 255, 255, 35), 8.0f, 0, 1.0f);
    drawTextAt(dl, font, kFontSize, ImVec2(x, y), kColText, snap.toast.c_str());
}

// 10. 底部居中操作提示
void drawControlsHint(ImDrawList* dl, ImVec2 ds, ImFont* font)
{
    static const char* const kHint =
        "WASD 移动 · 空格 跳跃 · Shift 翻滚 · 鼠标 左键施法 / 右键蓄力 · 1/2/3 元素 · F2 调试宝珠 · Esc 暂停";

    float fontSize = 14.0f;
    ImVec2 size = calcTextSize(font, fontSize, kHint);
    const float maxWidth = ds.x - 32.0f;
    if (maxWidth > 0.0f && size.x > maxWidth) {
        // 窄窗口时自动缩小字号，保证整行仍居中完整显示。
        fontSize = std::max(9.0f, fontSize * maxWidth / size.x);
        size = calcTextSize(font, fontSize, kHint);
    }
    drawTextAt(dl, font, fontSize, ImVec2((ds.x - size.x) * 0.5f, ds.y - 30.0f), kColTextDim, kHint);
}

// 9. 暂停遮罩：画在 ForegroundDrawList，覆盖 HUD 与信息面板
void drawPauseOverlay(const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (!snap.paused) return;
    ImDrawList* fg = ImGui::GetForegroundDrawList();
    if (fg == nullptr) return;

    fg->AddRectFilled(ImVec2(0.0f, 0.0f), ds, IM_COL32(0, 0, 0, 150));

    static const char* const kTitle = "已暂停";
    static const char* const kSubtitle = "Esc 继续 · 关闭窗口退出";
    constexpr float kTitleSize = 22.0f;
    constexpr float kSubtitleSize = 16.0f;
    constexpr float kGap = 12.0f;

    const ImVec2 titleSize = calcTextSize(font, kTitleSize, kTitle);
    const ImVec2 subtitleSize = calcTextSize(font, kSubtitleSize, kSubtitle);
    const float contentW = std::max(titleSize.x, subtitleSize.x);
    const float contentH = titleSize.y + kGap + subtitleSize.y;
    const float boxPadX = 40.0f;
    const float boxPadY = 24.0f;
    const ImVec2 boxMin(std::round((ds.x - contentW) * 0.5f - boxPadX),
                        std::round((ds.y - contentH) * 0.5f - boxPadY));
    const ImVec2 boxMax(std::round((ds.x + contentW) * 0.5f + boxPadX),
                        std::round((ds.y + contentH) * 0.5f + boxPadY));
    fg->AddRectFilled(boxMin, boxMax, IM_COL32(10, 12, 16, 205), 10.0f);
    fg->AddRect(boxMin, boxMax, IM_COL32(240, 240, 240, 48), 10.0f, 0, 1.0f);

    const float textTop = (ds.y - contentH) * 0.5f;
    drawTextAt(fg, font, kTitleSize, ImVec2((ds.x - titleSize.x) * 0.5f, textTop), kColText, kTitle);
    drawTextAt(fg, font, kSubtitleSize,
               ImVec2((ds.x - subtitleSize.x) * 0.5f, textTop + titleSize.y + kGap),
               IM_COL32(222, 224, 230, 225), kSubtitle);
}

// 11a. M3 E 交互提示（底部居中，操作提示上方）
void drawInteractPrompt(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (snap.prompt.empty()) return;
    constexpr float kFontSize = 17.0f;
    const ImVec2 textSize = calcTextSize(font, kFontSize, snap.prompt.c_str());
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
               snap.prompt.c_str());
}

// 11b. M3 序列进度（右上角小面板）
void drawSequenceProgress(ImDrawList* dl, const HudSnapshot& snap, ImVec2 ds, ImFont* font)
{
    if (snap.sequenceProgress.empty()) return;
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

} // namespace

void drawHud(const HudSnapshot& snap)
{
    const ImVec2 ds = ImGui::GetIO().DisplaySize;
    if (ds.x <= 0.0f || ds.y <= 0.0f) return;

    ImFont* font = ImGui::GetFont();
    ImDrawList* dl = ImGui::GetBackgroundDrawList();
    if (font == nullptr || dl == nullptr) return;

    const int currentIdx = std::clamp(static_cast<int>(snap.element), 0, 2);
    const ImU32 currentElementColor = kElementColors[currentIdx];

    drawFadeOverlay(dl, snap, ds);                                  // 1
    drawHurtOverlay(dl, snap, ds);                                  // 2
    drawHearts(dl, snap, ds);                                       // 3
    drawElementCluster(dl, snap, ds, font, currentIdx);             // 4 + 5
    drawCastBar(dl, snap, ds, font, currentElementColor);           // 6
    drawInfoPanel(snap);                                            // 7
    drawSequenceProgress(dl, snap, ds, font);                       // 11b
    drawToast(dl, snap, ds, font);                                  // 8
    drawInteractPrompt(dl, snap, ds, font);                         // 11a
    drawLetterbox(dl, snap, ds, font);                              // 11d
    drawDiaryPopup(dl, snap, ds, font);                             // 11c
    drawPauseOverlay(snap, ds, font);                               // 9（前景层）
    drawControlsHint(dl, ds, font);                                 // 10（背景层，仍位于前景暂停遮罩之下）
}

} // namespace game

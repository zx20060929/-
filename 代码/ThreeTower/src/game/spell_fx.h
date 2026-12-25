// 阶段 D：三系魔法常驻形态表现（纯逻辑，无 GL / 不消耗 VfxSystem 随机状态）。
// 把“当前玩法状态”转成每帧写入 FrameState 的瞬时精灵 / 光束 / Ribbon：
//   左键弹体：小型龙卷风弹 / 小型雨云弹 / 大火球；
//   蓄力：风眼 / 水汽云种 / 巨型火球；
//   强化通道：落点大龙卷 / 雨云暴雨 / 炎爆火风暴。
// 所有旋转与相位来自 tNow / channelTime / traveled 与固定哈希，headless 下可重复；
// 判定层（弹体、锥形通道、冷却、谜题反应）完全不变。
#pragma once

#include <glm/glm.hpp>

#include "game/magic.h"
#include "scene.h"

namespace game {

// 单次调用输出上限（写死常量；自检断言，防止低帧率叠加）。
inline constexpr int kSpellFxProjectileSpriteCap = 24;
inline constexpr int kSpellFxProjectileRibbonCap = 4;
inline constexpr int kSpellFxChargeSpriteCap = 40;
inline constexpr int kSpellFxChannelSpriteCap = 110;
inline constexpr int kSpellFxChannelRibbonCap = 10;

// 左键弹体：按元素生成小型龙卷 / 小雨云 / 大火球；pos / dir 来自 Projectile。
void buildProjectileVisual(Element el, const glm::vec3& pos, const glm::vec3& dir, float traveled, float tNow,
                           FrameState& st);

// 蓄力：脚下聚能 + 手前形态（风眼 / 水汽 / 巨型火球），ratio 0..1；满蓄时额外精灵。
void buildChargeVisual(Element el, const glm::vec3& feet, const glm::vec3& hand, float ratio, bool full,
                       float tNow, FrameState& st);

// 强化通道：落点大龙卷 / 雨云暴雨 / 炎爆火风暴，channelTime 驱动旋转与密度。
// origin 用于风线 / 水汽 Ribbon 起点（手前）；focus 为落点焦点（贴地）。
void buildChannelVisual(Element el, const glm::vec3& origin, const glm::vec3& focus, const glm::vec3& dir,
                        float channelTime, float tNow, FrameState& st);

} // namespace game

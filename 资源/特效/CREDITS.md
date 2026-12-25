# 特效贴图来源与许可（`资源/特效/`）

本目录前 20 张 PNG（256×256 RGBA 白色 Alpha 遮罩，运行时打包为 `GL_TEXTURE_2D_ARRAY` 由 `src/scene.cpp` 的 `drawVfxPass` 绘制）
复制自本地参考项目 `D:\game\A_Broom_Journey\majo-no-tabitabi\assets\textures\fx\`，
其 `assets/manifest.json` 逐条标注为 **CC0 1.0 Universal（公有领域）**，作者 **Kenney**（Particle Pack / Smoke Particles）。

后 8 张（`tex_fx_drop / bubble / leaf / spiral / slash_b / slash_c / flame_lick_b / smoke_puff_b`）为本项目新增，
由 `scripts/make_majo_fx_sprites.py`（Pillow，仅开发期运行）生成：形状参考 majo-no-tabitabi
`src/fx/atlas.js` 的 `drawDrop / drawBubble / drawLeaf / drawSpiral / drawSlash / drawFlame / drawSmoke`
（majo-no-tabitabi 为 MIT 许可，仅参考轮廓与透明度分布，像素由本脚本重绘），输出白色 RGB + Alpha 遮罩。

| 文件 | 用途（VfxTex） |
|---|---|
| `tex_fx_glow_dot.png` | Glow：弹体/光球柔光核心、拖尾光点 |
| `tex_fx_star_burst.png` | Star：命中爆点、击破星爆 |
| `tex_fx_star_four.png` | StarFour：风系命中/四芒星屑 |
| `tex_fx_sparkle_soft.png` | Sparkle：火星、水滴、通用闪光粒子 |
| `tex_fx_ring_double.png` | Ring：脚下法阵环（双环） |
| `tex_fx_ring_soft.png` | RingSoft：蓄力/命中冲击环、贴地预警 |
| `tex_fx_smoke_puff_a.png` | Smoke：爆炸烟尘、翻滚/落地尘土 |
| `tex_fx_smoke_puff_wisp.png` | SmokeWisp：火通道烟、蒸汽 |
| `tex_fx_fire_burst_a.png` | FireBurst：火球核心、火焰爆点 |
| `tex_fx_flame_lick_a.png` | Flame：火舌/火焰拖尾、水通道水柱（蓝色调） |
| `tex_fx_twirl.png` | Twirl：风系旋涡核心、风通道粒子 |
| `tex_fx_flash_burst.png` | Flash：枪口/命中/通道末端强闪光 |
| `tex_fx_slash_a.png` | Slash：近战弧光（预留） |
| `tex_fx_flare_streak.png` | Streak：光束条带（通用） |
| `tex_fx_lightning_beam.png` | LightningBeam：横向闪电束（备用） |
| `tex_fx_lightning_vine.png` | LightningVine：风通道竖向雷电束 |
| `tex_fx_lightning_a.png` | LightningBall：雷电球（备用） |
| `tex_fx_fire_burst_b.png` | FireJet：火通道竖向火焰束 |
| `tex_fx_smoke_ring.png` | SmokeRing：烟环（备用） |
| `tex_fx_star_sparkle.png` | StarSparkle：八芒星闪光（备用） |
| `tex_fx_drop.png` | Drop：水滴 / 雨滴（雨云暴雨、水弹落雨、水花） |
| `tex_fx_bubble.png` | Bubble：气泡（水蓄力 / 水弹拖尾 / 暴雨气泡） |
| `tex_fx_leaf.png` | Leaf：叶片（小龙卷 / 大龙卷绕飞与崩散） |
| `tex_fx_spiral.png` | Spiral：风螺旋（龙卷漏斗层 / 风弹主体） |
| `tex_fx_slash_b.png` | SlashB：风弧光变体 B（枪口 / 龙卷崩散交叉弧光） |
| `tex_fx_slash_c.png` | SlashC：风弧光变体 C（与 SlashB 交叉） |
| `tex_fx_flame_lick_b.png` | FlameB：火舌变体 B（大火球 / 火风暴 / 枪口火舌） |
| `tex_fx_smoke_puff_b.png` | SmokeB：烟团 / 云团变体 B（雨云、黑烟、云团） |

许可原文：CC0 1.0 — https://creativecommons.org/publicdomain/zero/1.0/ （无需署名，保留本说明便于溯源）。
新增 8 张的生成脚本：`scripts/make_majo_fx_sprites.py`（可重复运行，PNG 提交仓库）。

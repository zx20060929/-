# 灰烬守卫 AshGuard — 独立查看副本

> 状态：阶段 A 静态网格完成（10/10 验收）；阶段 B 蒙皮动画见 `export/AshGuard_anim.glb`（6 clip）。主工程 `ThreeTowers.blend` 为唯一源。

- 打开：`Enemy_AshGuard.blend`（单场景，模型在原点，含影棚灯光 / 背面补光 / 地面 / 默认相机）
- 集合：主体 1 + `PART_Ember_01..04` · 覆盖层 1 · 碰撞 1 · 锚点 2 · 灯架 7；关掉 `*_Overlay_Corrupt` 眼睛 = 破盾态
- 预览：`previews/Enemy_AshGuard_default_view.png`、`AshGuard_r1_{clean,corrupt}_*.png`
- 脚本：`scripts/`（`build_enemy_ashguard.py`、`finalize_enemy_ashguard.py`）

## 速查
- 尺寸 2.33m（半悬浮，底 z=+0.10）/ 主体宽 1.84m；面数 3,124 + 覆盖层 720 + COL 32；材质 `M_Corrupt` / `M_Accent`（余烬红 `#D9742B`）
- 覆盖层：`OVERLAY_AshShield`（黑烟暗幕，护盾）
- 碰撞 `COL_AshGuard`：0.80×0.80×2.40m
- 锚点：`ANCHOR_weak` (0,-0.40,1.42)（核心）· `ANCHOR_fx_smoke` (-0.80,-0.84,1.16)（挥黑雾出手点）
- 摆放：烽火塔塔顶 `ANCHOR_enemy_guardian_Beacon_01`；接口 `OPENGL_AI接入规范.md` §24 / §26

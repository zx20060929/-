# 泥沼怪 Sludge — 独立查看副本

> 状态：阶段 A 静态网格完成（10/10 验收）；阶段 B 蒙皮动画见 `export/Sludge_anim.glb`（6 clip）。主工程 `ThreeTowers.blend` 为唯一源。

- 打开：`Enemy_Sludge.blend`（单场景，模型在原点，含影棚灯光 / 背面补光 / 地面 / 默认相机）
- 集合：主体 2（`Sludge_Body` + `Sludge_Core_Glow`）· 覆盖层 1 · 碰撞 1 · 锚点 4 · 灯架 7；关掉 `*_Overlay_Corrupt` 眼睛 = 破盾态
- 预览：`previews/Enemy_Sludge_default_view.png`、`Sludge_r1_{clean,corrupt}_*.png`
- 脚本：`scripts/`（`build_enemy_sludge.py`、`finalize_enemy_sludge.py`）

## 速查
- 尺寸 2.20m / 宽 2.16m；面数 3,172 + 覆盖层 668 + COL 32；材质 `M_Corrupt` / `M_Seal`（3 个水蓝发光点 `#3B7FC4`）
- 覆盖层：`OVERLAY_SludgeShell`（厚淤泥壳，护盾）
- 碰撞 `COL_Sludge`：0.90×0.90×2.20m
- 锚点：`ANCHOR_glow_01` (-0.38,-0.47,1.64) · `_02` (0.40,-0.45,1.52) · `_03` (0.03,-0.71,0.92) · `ANCHOR_fx_pool` (0,-0.10,0.02)
- 摆放：水车核心层 `ANCHOR_enemy_guardian_Watermill_01`；接口 `OPENGL_AI接入规范.md` §23 / §26

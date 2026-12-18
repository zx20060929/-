# 老磨盘 Millstone — 独立查看副本

> 状态：阶段 A 静态网格完成（10/10 验收）；阶段 B 蒙皮动画见 `export/Millstone_anim.glb`（6 clip）。主工程 `ThreeTowers.blend` 为唯一源。

- 打开：`Enemy_Millstone.blend`（单场景，模型在原点，含影棚灯光 / 背面补光 / 地面 / 默认相机）
- 集合：主体/PART 5 · 覆盖层 3 · 碰撞 1 · 锚点 4 · 灯架 7；关掉 `*_Overlay_Corrupt` 眼睛 = 破盾态
- 预览：`previews/Enemy_Millstone_default_view.png`、`Millstone_r1_{clean,corrupt}_*.png`
- 脚本：`scripts/`（`build_enemy_millstone.py`、`finalize_enemy_millstone.py`）

## 速查
- 尺寸 2.63m / 整体宽 2.14m；面数 4,496 + 覆盖层 480 + COL 32；材质 `M_Wood` / `M_Stone` / `M_Accent` / `M_Corrupt`
- 可动件：`PART_Mill`（盘心轴底 0,0,1.04，绕 Z）、`PART_Arm_L`（肩 0.82,0,1.92）、`PART_Arm_R`（肩 -0.82,0,1.92）
- 覆盖层：`OVERLAY_Roots_01/02/03`（三团根须护盾）
- 碰撞 `COL_Millstone`：0.80×0.80×2.60m
- 锚点：`ANCHOR_root_01` (-0.52,-0.30,1.90) · `_02` (0.54,-0.30,1.86) · `_03` (0,-0.86,1.22) · `ANCHOR_fx_impact` (0,-0.50,0.10)
- 摆放：风车核心层 `ANCHOR_enemy_guardian_01`；接口 `OPENGL_AI接入规范.md` §22 / §26

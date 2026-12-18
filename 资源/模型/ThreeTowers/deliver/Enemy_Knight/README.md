# 空甲骑士 Knight — 独立查看副本

> 状态：阶段 A 静态网格完成（10/10 验收）；阶段 B 蒙皮动画见 `export/Knight_anim.glb`（5 clip）。主工程 `ThreeTowers.blend` 为唯一源。

- 打开：`Enemy_Knight.blend`（单场景，模型在原点，含影棚灯光 / 地面 / 默认相机）
- 集合：主体 5 + PART 2 · 碰撞 1 · 锚点 3 · 灯架 6；点亮 `Enemy_Knight_Collision` 眼睛看碰撞线框
- 预览：`previews/Enemy_Knight_default_view.png`、`Knight_r1_*.png`
- 脚本：`scripts/`（`build_enemy_knight.py`、`finalize_enemy_knight.py`、`lighting_preset.py`）

## 速查（相对地面中心，Blender 坐标，正面 -Y）
- 尺寸 1.85m / 肩宽 0.82m；面数 4,150 + COL 32；材质 `M_Accent` / `M_Corrupt`
- 可动件：`PART_Sword`（握点 -0.425,-0.235,0.885）、`PART_Shield`（臂轴 0.375,-0.200,1.115）
- 碰撞 `COL_Knight`：0.50×0.50×1.90m
- 锚点：`ANCHOR_sword_tip` (-0.08,-0.92,1.05) · `ANCHOR_shield` (0.328,-0.471,1.152) · `ANCHOR_weak` (0,0.245,1.22)
- 接口：`OPENGL_AI接入规范.md` §17 / §26

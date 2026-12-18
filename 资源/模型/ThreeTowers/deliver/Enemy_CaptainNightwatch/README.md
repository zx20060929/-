# 空甲守夜长 CaptainNightwatch — 独立查看副本

> 状态：阶段 A 静态网格完成（10/10 验收）；阶段 B 蒙皮动画见 `export/CaptainNightwatch_anim.glb`（7 clip）。主工程 `ThreeTowers.blend` 为唯一源。

- 打开：`Enemy_CaptainNightwatch.blend`（单场景，模型在原点，含影棚灯光 / 背面补光 / 地面 / 默认相机）
- 集合：主体/PART 7 · 覆盖层 2 · 碰撞 1 · 锚点 3 · 灯架 7；关掉 `*_Overlay_Corrupt` 眼睛 = 干净态
- 预览：`previews/Enemy_CaptainNightwatch_default_view.png`、`CaptainNightwatch_r1_{clean,corrupt}_*.png`
- 脚本：`scripts/`（`build_enemy_captain_nightwatch.py`、`finalize_enemy_captain_nightwatch.py`）

## 速查
- 尺寸 2.16m（火冠顶）/ 肩宽 0.94m；面数 4,620 + 覆盖层 400 + COL 32；材质 `M_Accent` / `M_Corrupt`；主题余烬红 `#D9742B`
- 可动件：`PART_Weapon_CaptainNightwatch`（守夜长枪，握点 -0.478,-0.240,1.05）、`PART_Cape_CaptainNightwatch`（肩背挂点 0,0.185,1.66）
- 碰撞 `COL_CaptainNightwatch`：0.55×0.55×2.10m
- 锚点：`ANCHOR_weak` (0,0.28,1.42) · `ANCHOR_fx_skill` (0,0,0.10) · `ANCHOR_drop_orb` (0,-0.50,0.35)
- 摆放：余烬岗队长厅 `ANCHOR_enemy_captain_CinderRidge_01`；接口 `OPENGL_AI接入规范.md` §20 / §26

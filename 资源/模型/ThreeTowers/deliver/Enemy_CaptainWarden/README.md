# 空甲治水官 CaptainWarden — 独立查看副本

> 状态：阶段 A 静态网格完成（10/10 验收）；阶段 B 蒙皮动画见 `export/CaptainWarden_anim.glb`（7 clip）。主工程 `ThreeTowers.blend` 为唯一源。

- 打开：`Enemy_CaptainWarden.blend`（单场景，模型在原点，含影棚灯光 / 背面补光 / 地面 / 默认相机）
- 集合：主体/PART 7 · 覆盖层 2 · 碰撞 1 · 锚点 3 · 灯架 7；关掉 `*_Overlay_Corrupt` 眼睛 = 干净态
- 预览：`previews/Enemy_CaptainWarden_default_view.png`、`CaptainWarden_r1_{clean,corrupt}_*.png`
- 脚本：`scripts/`（`build_enemy_captain_warden.py`、`finalize_enemy_captain_warden.py`）

## 速查
- 尺寸 2.09m / 肩宽 0.94m；面数 5,106 + 覆盖层 400 + COL 32；材质 `M_Accent` / `M_Corrupt`；主题水蓝 `#3B7FC4`
- 可动件：`PART_Weapon_CaptainWarden`（治水权杖，握点 -0.478,-0.240,1.05）、`PART_Cape_CaptainWarden`（肩背挂点 0,0.185,1.66）
- 碰撞 `COL_CaptainWarden`：0.55×0.55×2.10m
- 锚点：`ANCHOR_weak` (0,0.28,1.42) · `ANCHOR_fx_skill` (-0.15,-0.55,0.12) · `ANCHOR_drop_orb` (0,-0.50,0.35)
- 摆放：潮闸堡水厅 `ANCHOR_enemy_captain_TideFort_01`；接口 `OPENGL_AI接入规范.md` §19 / §26

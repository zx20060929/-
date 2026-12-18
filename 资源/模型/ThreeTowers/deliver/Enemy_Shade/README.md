# 蚀影 Shade — 独立查看副本

> 状态：阶段 A 静态网格完成（10/10 验收）；无骨骼动画（shader 摆动）。主工程 `ThreeTowers.blend` 为唯一源。

- 打开：`Enemy_Shade.blend`（单场景，三变体横排于原点附近，含影棚灯光 / 背面补光 / 默认相机）
- 集合：`Enemy_Shade`（3 变体）· 碰撞 1 · 锚点 1 · 灯架 7
- 变体：`Shade_Body` 风（1.812m / 492 面）、`Shade_Body_Tide` 水（1.730m / 440 面）、`Shade_Body_Cinder` 火（1.860m / 344 面）
- 面数：三变体合计 1,276 + COL 32；材质仅 `M_Corrupt`（RGBA 顶点色，alpha≈0.5，alphaMode=BLEND）
- 碰撞 `COL_Shade`：0.45×0.45×1.80m；锚点 `ANCHOR_contact` (0,0,1.00)
- 预览：`previews/Enemy_Shade_default_view.png`、`Shade_r1_*.png`
- 脚本：`scripts/`（`build_enemy_shade.py`、`finalize_enemy_shade.py`）；接口 `OPENGL_AI接入规范.md` §21

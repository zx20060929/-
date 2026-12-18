# S2 水车磨坊内部 — 独立查看副本

> 状态：已完成并导出 `export/scene_watermill.glb`（70 网格 + 36 空物体，12,798 三角面，10/10 验收）。主工程 `ThreeTowers.blend` 的 `Scene_Watermill` 为唯一源。

- 打开：`S2_Watermill.blend`（单场景 `Scene_Watermill`，106 对象）
- 集合：静态本体 35 · 互动 6 · 道具 8 · 覆盖层 9 · 碰撞 12 · 锚点 36
- 预算：9,956/20,000；覆盖层 2,470/4,000；碰撞 372/400
- 结构：L1 大厅 + 水轮室 + 升降水井 → L2 双水槽 + 高台 → 核心门 + 楼梯间 → Core Boss 房（r11）
- 互动件：`PART_WatermillInt_Wheel` / `FloatPlatform` / `PumpWheel` / `FloatCrate` / `Switch` / `Door_Core`
- 预览：`previews/scene_watermill_r5_{clean,corrupt}_*.png` 等
- 脚本：`scripts/build_scene_watermill.py`、`finalize_scene_watermill.py`；接口见 `OPENGL_AI接入规范.md` §13

# S1 风车磨坊内部 — 独立查看副本

> 状态：已完成并导出 `export/scene_windmill.glb`（75 网格 + 24 空物体，20,514 三角面，10/10 验收）。主工程 `ThreeTowers.blend` 的 `Scene_Windmill` 为唯一源。

- 打开：`S1_Windmill.blend`（单场景 `Scene_Windmill`，99 对象，默认入口视角）
- 集合：静态本体 36 · 互动 10 · 道具 9 · 覆盖层 10 · 碰撞 10 · 锚点 24
- 预算：16,542/20,000；覆盖层 3,576/4,000；碰撞 396/400
- 查看：大纲隐藏/显示 `Scene_Windmill_Overlay_Corrupt` 对比污染/干净态；点亮 `Scene_Windmill_Collision` 眼睛看碰撞线框
- 结构：L1 圆形大厅 → L2 环形回廊 → Core Boss 房；L2→Core 双跑折返楼梯（20 级，23.63°）
- 预览：`previews/scene_windmill_r5_{clean,corrupt}_*.png` 等
- 脚本：`scripts/build_scene_windmill.py`、`finalize_scene_windmill.py`；接口见 `OPENGL_AI接入规范.md` §11

# S4 风语哨垒内部 — 独立查看副本

> 状态：已完成并修正入口拱门，导出 `export/scene_wind_outpost.glb`（55 网格 + 38 空物体，32,344 三角面，10/10 验收）。主工程 `ThreeTowers.blend` 的 `Scene_WindOutpost` 为唯一源。

- 打开：`S4_WindOutpost.blend`（单场景 `Scene_WindOutpost`，93 对象）
- 集合：静态本体 21 · 互动 8 · 道具 8 · 覆盖层 6 · 碰撞 12 · 锚点 38
- 预算：29,116/30,000；覆盖层 2,832/4,000；碰撞 396/400
- 结构：外院 → 台阶 → 内院（风铃试炼）→ 走廊 → 队长厅（r14）
- 试炼：门楣羽毛 1/2/3 → 依次吹响 `PART_Bell_01..03` → `PART_Gate_Inner` 上提 4.5m
- 预览：`previews/scene_wind_outpost_r5_{clean,corrupt}_*.png` 等
- 脚本：`scripts/build_scene_windwatch.py`、`finalize_scene_windwatch.py`；接口见 `OPENGL_AI接入规范.md` §12

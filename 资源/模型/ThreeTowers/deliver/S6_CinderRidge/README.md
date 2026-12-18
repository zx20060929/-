# S6 余烬岗内部 — 独立查看副本

> 状态：已完成并修正内院台阶缺口，导出 `export/scene_cinder_ridge.glb`（51 网格 + 44 空物体，13,688 三角面，10/10 验收）。主工程 `ThreeTowers.blend` 的 `Scene_CinderRidge` 为唯一源。

- 打开：`S6_CinderRidge.blend`（单场景 `Scene_CinderRidge`，95 对象 + 3 灯架）
- 集合：静态本体 13 · 互动 7 · 道具 10 · 覆盖层 10 · 碰撞 11 · 锚点 44
- 预算：11,864/30,000；覆盖层 1,456/4,000；碰撞 368/400
- 结构：外院三层台地 → 台阶 → 内院（r12）→ 岩洞走廊 → 队长厅（r13）
- 试炼：`PART_CinderRidgeInt_Brazier_01..04` 按 1→2→3→4 点燃 → 石门升 4.5m
- 预览：`previews/scene_cinder_ridge_r5_{clean,corrupt}_*.png` 等
- 脚本：`scripts/build_scene_cinderridge.py`、`finalize_scene_cinderridge.py`；接口见 `OPENGL_AI接入规范.md` §16

# S5 潮闸堡内部 — 独立查看副本

> 状态：已完成并导出 `export/scene_tide_fort.glb`（44 网格 + 45 空物体，11,098 三角面，10/10 验收）。主工程 `ThreeTowers.blend` 的 `Scene_TideFort` 为唯一源。

- 打开：`S5_TideFort.blend`（单场景 `Scene_TideFort`，89 对象 + 3 灯架）
- 集合：静态本体 17 · 互动 6 · 道具 4 · 覆盖层 7 · 碰撞 10 · 锚点 45
- 预算：9,372/30,000；覆盖层 1,366/4,000；碰撞 360/400
- 结构：外院（中央水池）→ 台阶 → 内院（深沟 8×4m）→ 内门 → 走廊 → 水厅（r14）
- 水位：0–4 格水面 z = -1.3 / -0.3 / 0.7 / 1.7 / 2.7；2 格时 `PART_TideFortInt_Bridge` 升 3.32m 与地面齐平
- 预览：`previews/scene_tidefort_r5_{clean,corrupt}_*.png` 等
- 脚本：`scripts/build_scene_tidefort.py`、`finalize_scene_tidefort.py`；接口见 `OPENGL_AI接入规范.md` §15

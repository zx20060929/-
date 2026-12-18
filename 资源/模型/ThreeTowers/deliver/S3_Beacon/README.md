# S3 烽火塔内部 — 独立查看副本

> 状态：已完成并按「方案 A」修正塔顶楼梯口 + 塔壁封闭，导出 `export/scene_beacon.glb`（59 网格 + 30 空物体，22,274 三角面，10/10 验收）。主工程 `ThreeTowers.blend` 的 `Scene_Beacon` 为唯一源。

- 打开：`S3_Beacon.blend`（单场景 `Scene_Beacon`，89 对象 + 3 灯架）
- 集合：静态本体 15 · 互动 18 · 道具 6 · 覆盖层 11 · 碰撞 9 · 锚点 30
- 预算：19,384/20,000；覆盖层 2,492/4,000；碰撞 398/400
- 结构：圆柱竖井 r8 高 40；螺旋坡面四圈升至 z36；层平台 z=6/15/24；塔顶完整 r10 平台（仅南侧 209°–270° 最小楼梯井口 + 护栏/端柱）
- 谜题：逐层点灯烧藤蔓 → 干草带风加火 → 石桥 `PART_BeaconInt_Bridge_Beam` +3m → 塔顶灰烬守卫
- 预览：`previews/scene_beacon_r5_{clean,corrupt}_*.png` 等
- 脚本：`scripts/build_scene_beacon.py`、`finalize_scene_beacon.py`；接口见 `OPENGL_AI接入规范.md` §14

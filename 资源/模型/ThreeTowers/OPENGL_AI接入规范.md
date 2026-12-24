# 《三塔之村》OpenGL 模型接入规范（AI 实现版）

> 读者：负责实现 OpenGL 4.5 游戏项目的 AI / 程序。
> 资产状态：**外部 9 个 glb 已冻结**。所有模型、地形、草、河流、锚点、碰撞代理均已生成并通过验收；**不要修改或重新导出 `export/` 下的外部 glb**，只读取。另新增内部场景 `export/scene_windmill.glb`（S1 风车磨坊内部，见 §11）、`export/scene_wind_outpost.glb`（S4 风语哨垒内部，见 §12）、`export/scene_watermill.glb`（S2 水车磨坊内部，见 §13）、`export/scene_beacon.glb`（S3 烽火塔内部，见 §14）、`export/scene_tide_fort.glb`（S5 潮闸堡内部，见 §15）与 `export/scene_cinder_ridge.glb`（S6 余烬岗内部，见 §16）。六个内部场景至此全部完成。
> 权威数据来源（优先级从高到低）：
> 1. 本文件；
> 2. `export/*_export_report.txt`（每个资产的节点/三角面/锚点/碰撞/试炼说明；S1/S2/S4 见 `export/scene_windmill_export_report.txt`、`export/scene_watermill_export_report.txt`、`export/scene_wind_outpost_export_report.txt`）；
> 3. `terrain/terrain_meta.json`、`export/terrain_grass_meta.json`、`export/river_water_meta.json`；
> 4. `scripts/PROGRESS.md`（制作过程/验收细节）；
> 5. 设计文档 `../../../玩法设计/三塔之村_玩法设计.md`、`../../../故事/三塔之村_故事稿.md`；
> 6. 玩法对接说明 `../../../docs/玩法开发说明.md`（给玩法实现队友）。
>
> **更新（2026-12-17，新增 S3 烽火塔内部 `scene_beacon.glb`、S5 潮闸堡内部 `scene_tide_fort.glb`、S6 余烬岗内部 `scene_cinder_ridge.glb`，不改动外部 9 个 glb 与 §1–§13 接口）**：
> - 新增第 13 个 glb：`export/scene_beacon.glb`（2,090,144 B，59 网格 + 30 空物体，22,274 三角面，材质 4）；完整接入接口见 **§14**。
> - S3 已修正两处封闭问题：① 塔顶楼梯口按「方案 A」收敛（保持完整 r10 平台，仅南侧 209°..270° r4.7..8.0 开最小弧形楼梯井口并做收口：石质收边 + 0.9m 矮护栏/端柱 + 270° 薄石门槛条，碰撞与可视一致）；② 塔壁南侧门楣以上通高缝封闭（`WB_Shaft_Walls` 主墙 -81.37°..261.37° + 门楣以上封墙 260.47°..279.53° z3.02..35.52，正门洞仍为宽 2.4m × 高 3.0m），墙顶延至 35.52 嵌入顶板底 35.5 封顶缝。数值已同步至本节与 §14。
> - 新增第 14 个 glb：`export/scene_tide_fort.glb`（1,058,632 B，44 网格 + 45 空物体，11,098 三角面，材质 4）；完整接入接口见 **§15**。
> - 新增第 15 个 glb：`export/scene_cinder_ridge.glb`（1,309,020 B，51 网格 + 44 空物体，13,688 三角面，材质 4）；完整接入接口见 **§16**。
> - S2/S4/S6 人形尺度检查修正（对照角色 Nexo 1.701m、胶囊 r0.4×h1.7、跳跃 1.0m）：S2 中歇台原被北道楼梯压住（净高 0.07m）→ 中歇台收为 x21.8..23.8 × y4.6..8.0、北道 y8..11 自东北角起步，路线改走落台拐角；S4 `WO_Entry_Arch` 拱石原误排在下半圆堵门（净高 0.60~1.05m）→ 改为上半圆（spring 3.0、缺左上一块），净空宽 3.1~3.35m × 高 4.0~4.55m；S6 内院圆形地面原盖住台阶顶部 2m（净高 0.07~0.31m）→ 内院地面与碰撞在南侧 x±4.9、y<34 开台阶缺口（弦切主片 + 两侧翼三角），台阶在 y=34 与 z=3.2 地面齐平相接。三个场景均重新验收（10/10）并重导 GLB。
> - `scripts/PROGRESS.md`、`deliver/S3_Beacon/README.md`、`deliver/S5_TideFort/README.md`、`deliver/S6_CinderRidge/README.md` 已同步；六个内部场景 (S1–S6) 全部完成。
>
> **更新（2026-12-18，阶段 B 骨骼动画已交付：新增 §26「阶段 B 交付：7 个蒙皮 glb `export/<EnemyID>_anim.glb`」；不改动外部 9 个 glb、阶段 A 8 个静态 glb 与 §1–§25 接口）**：
> - **阶段 B 建模侧已交付 7 个蒙皮 glb**（skin + animation，共 44 个 clip）：`Knight_anim`（18 骨 / 5 clip）、`CaptainMessenger_anim` / `CaptainWarden_anim` / `CaptainNightwatch_anim`（各 19 骨 / 7 clip）、`Millstone_anim` / `Sludge_anim` / `AshGuard_anim`（各 6 骨 / 6 clip）；`Shade` 无骨骼动画（保持阶段 A 三变体静态 glb + shader 摆动）。
> - 全部 GLB 解析校验 PASS（skin 数/关节数、clip 名与时长误差 0、JOINTS_0/WEIGHTS_0、权重和=1、节点规范名）+ 真实重导入一致；主工程 `ThreeTowers.blend` 未被修改（阶段 A 状态保持）；脚本 `scripts/anim_rig_lib.py` + `scripts/anim_enemy_defs.py` + `scripts/build_enemy_anim.py`，报告 `export/<ID>_anim_export_report.txt`，姿势预览 `previews/anim_<ID>_{windup,strike}.png`。
> - **引擎侧多蒙皮已实现（2026-12-18，`代码/ThreeTower`，见 §26 顶部「引擎侧接入状态」）**：7 个 `_anim.glb` 已可同屏加载与播放；尚未接入敌人状态机与战斗。
>
> **更新（2026-12-18，新增 §25「阶段 B 前置：多蒙皮（多角色蒙皮）扩展要求」；不改动外部 9 个 glb 与 §1–§24 接口）**：
> - 结论：**OpenGL 4.5 完全支持多角色蒙皮**（蒙皮是着色器/引擎实现，不是 OpenGL 限制）；扩展前引擎只做了「单蒙皮角色（主角 Nexo）」一套骨骼矩阵调色板，需要在代码侧扩展为**每实例独立骨架 + 每 draw 绑定各自 joint palette**（已于 2026-12-18 完成，见 §26）。
> - 新增 **§25**：给出阶段 B（7 个敌人/Boss 骨骼动画，Shade 除外）的引擎侧改造清单、glTF skin/animation 解析要点、着色器与缓冲区方案（UBO / TBO / SSBO）、验收清单，以及阶段 B 资产交付约定（`export/<EnemyID>_anim.glb`，保留阶段 A 静态 glb 不变）。
> - 同步更新：`敌人与Boss建模需求.md` §6、`docs/玩法开发说明.md`、`scripts/PROGRESS.md`。
>
> **更新（2026-12-18，新增敌人阶段 A 第 8 个 / 最后一个静态资产 `AshGuard.glb`；不改动外部 9 个 glb 与 §1–§24 接口）**：
> - 新增 `export/AshGuard.glb`（395,548 B，7 网格 + 2 空物体 = 9 节点，3,876 三角面 = 主体+PART 3,124 + 覆盖层 720 + COL 32，材质 2: `M_Corrupt`/`M_Accent`）；灰烬守卫（建筑 Boss · 火 · 烽火塔塔顶守护者）阶段 A 静态网格（高 2.33m 半悬浮；`AshGuard_Body` 焦黑灯灵 + 余烬裂隙、可动 `PART_Ember_01..04` 余烬火星点、黑暗庇护覆盖层 `OVERLAY_AshShield`、碰撞 `COL_AshGuard` 1.60×1.60×2.40m、锚点 `ANCHOR_weak`（核心；主工程名 `ANCHOR_weak_AshGuard`，导出规范名 `ANCHOR_weak`）+ `ANCHOR_fx_smoke`），完整接口见 **§24**。**敌人阶段 A 全部 8 个资产至此完成**（杂兵 2 + 队长 3 + 建筑 Boss 3）。
> - 主工程 `ThreeTowers.blend` 的 `Scene` 内新增集合 `Enemy_AshGuard` / `_Overlay_Corrupt` / `_Collision` / `_Anchors`（预览灯架 `PreviewRig_AshGuard` 隐藏；模型摆放在 (-14.4,-16,10)）；独立查看副本 `deliver/Enemy_AshGuard/Enemy_AshGuard.blend`。其余场景与资产未改动。
>
> **更新（2026-12-18，新增敌人阶段 A 第 7 个静态资产 `Sludge.glb`；不改动外部 9 个 glb 与 §1–§23 接口）**：
> - 新增 `export/Sludge.glb`（400,016 B，4 网格 + 4 空物体 = 8 节点，3,872 三角面 = 主体 3,172 + 覆盖层 668 + COL 32，材质 2: `M_Corrupt`/`M_Seal`）；泥沼怪（建筑 Boss · 水 · 水车磨坊核心层守护者）阶段 A 静态网格（高 2.20m、宽 2.16m；`Sludge_Body` 深棕黑泥体、`Sludge_Core_Glow` 3 个水蓝发光点、护盾覆盖层 `OVERLAY_SludgeShell` 厚淤泥壳、碰撞 `COL_Sludge` 1.80×1.80×2.20m、锚点 `ANCHOR_glow_01/02/03` + `ANCHOR_fx_pool`），完整接口见 **§23**。
> - 主工程 `ThreeTowers.blend` 的 `Scene` 内新增集合 `Enemy_Sludge` / `_Overlay_Corrupt` / `_Collision` / `_Anchors`（预览灯架 `PreviewRig_Sludge` 隐藏；模型摆放在 (-11.0,-16,10)）；独立查看副本 `deliver/Enemy_Sludge/Enemy_Sludge.blend`。其余场景与资产未改动。
>
> **更新（2026-12-18，新增敌人阶段 A 第 6 个静态资产 `Millstone.glb`；不改动外部 9 个 glb 与 §1–§22 接口）**：
> - 新增 `export/Millstone.glb`（525,056 B，9 网格 + 4 空物体 = 13 节点，5,008 三角面 = 主体+PART 4,496 + 覆盖层 480 + COL 32，材质 4: `M_Wood`/`M_Stone`/`M_Accent`/`M_Corrupt`）；老磨盘（建筑 Boss · 风 · 风车磨坊核心层守护者）阶段 A 静态网格（高 2.63m、整体宽 2.135m；静态 `Millstone_Body`/`Millstone_Mill`、可动 `PART_Mill` 绕 Z 自转 / `PART_Arm_L` / `PART_Arm_R`、护盾覆盖层 `OVERLAY_Roots_01/02/03`、碰撞 `COL_Millstone` 1.60×1.60×2.60m、锚点 `ANCHOR_root_01/02/03` + `ANCHOR_fx_impact`），完整接口见 **§22**。
> - 主工程 `ThreeTowers.blend` 的 `Scene` 内新增集合 `Enemy_Millstone` / `_Overlay_Corrupt` / `_Collision` / `_Anchors`（预览灯架 `PreviewRig_Millstone` 隐藏；模型摆放在 (-7.6,-16,10)）；独立查看副本 `deliver/Enemy_Millstone/Enemy_Millstone.blend`。其余场景与资产未改动。
>
> **更新（2026-12-18，新增敌人阶段 A 第 5 个静态资产 `Shade.glb`；不改动外部 9 个 glb 与 §1–§21 接口）**：
> - 新增 `export/Shade.glb`（131,936 B，5 节点 = 3 主体变体 + 碰撞 + 1 空物体，1,308 三角面 = 主体 1,276 + COL 32，材质 1: `M_Corrupt`，glb COLOR_0 为 VEC4 含 alpha、material alphaMode=BLEND）；蚀影（杂兵 · 无面孔紫黑半透明影子）阶段 A 静态网格：同一 glb 含 3 个可互换主体变体 `Shade_Body`（风 · 撕碎旗影）/ `Shade_Body_Tide`（水 · 水草泥团）/ `Shade_Body_Cinder`（火 · 黑烟），各自原点=地面中心、节点均在原点；`COL_Shade`（0.90×0.90×1.80m）；`ANCHOR_contact` (0,0,1.0)。完整接口见 **§21**。
> - 主工程 `ThreeTowers.blend` 的 `Scene` 内新增集合 `Enemy_Shade` / `_Collision` / `_Anchors`（预览灯架 `PreviewRig_Shade` 隐藏；三变体横排在 (-4.95/-3.60/-2.25,-16,10)）；`M_Corrupt` 材质已连接顶点 Alpha 并设混合模式 BLENDED（其它资产顶点 alpha=1 不受影响）；独立查看副本 `deliver/Enemy_Shade/Enemy_Shade.blend`。其余场景与资产未改动。
>
> **更新（2026-12-18，新增敌人阶段 A 第 4 个静态资产 `CaptainNightwatch.glb`；不改动外部 9 个 glb 与 §1–§20 接口）**：
> - 新增 `export/CaptainNightwatch.glb`（519,392 B，10 网格 + 3 空物体 = 13 节点，5,052 三角面 = 主体+PART 4,620 + 覆盖层 400 + COL 32，材质 2: `M_Accent`/`M_Corrupt`）；空甲守夜长（火 · 堡垒 Boss）阶段 A 静态网格（高 2.16m 火冠顶/盔顶 2.06，与两位队长共用 2.1m 铠甲底座；可动 `PART_Weapon` 守夜长枪 / `PART_Cape` 焦黑残破短披风、黯蚀覆盖层 `OVERLAY_Corruption_Armor`/`OVERLAY_Corruption_Cape`、规范锚点 `ANCHOR_weak`/`ANCHOR_fx_skill`/`ANCHOR_drop_orb`），完整接口见 **§20**。三位队长（风/水/火）至此全部完成。
> - 主工程 `ThreeTowers.blend` 的 `Scene` 内新增集合 `Enemy_CaptainNightwatch` / `_Overlay_Corrupt` / `_Collision` / `_Anchors`（预览灯架 `PreviewRig_CaptainNightwatch` 隐藏；可动件/覆盖层/锚点在主工程带 `_CaptainNightwatch` 后缀，glb 内为规范名）；独立查看副本 `deliver/Enemy_CaptainNightwatch/Enemy_CaptainNightwatch.blend`。其余场景与资产未改动。
>
> **更新（2026-12-18，新增敌人阶段 A 第 3 个静态资产 `CaptainWarden.glb`；不改动外部 9 个 glb 与 §1–§19 接口）**：
> - 新增 `export/CaptainWarden.glb`（570,160 B，10 网格 + 3 空物体 = 13 节点，5,538 三角面 = 主体+PART 5,106 + 覆盖层 400 + COL 32，材质 2: `M_Accent`/`M_Corrupt`）；空甲治水官（水 · 堡垒 Boss）阶段 A 静态网格（2.1m，与信使长共用队长铠甲底座；可动 `PART_Weapon` 治水权杖 / `PART_Cape` 短水纹后摆、黯蚀覆盖层 `OVERLAY_Corruption_Armor`/`OVERLAY_Corruption_Cape`、规范锚点 `ANCHOR_weak`/`ANCHOR_fx_skill`/`ANCHOR_drop_orb`），完整接口见 **§19**。
> - 主工程 `ThreeTowers.blend` 的 `Scene` 内新增集合 `Enemy_CaptainWarden` / `_Overlay_Corrupt` / `_Collision` / `_Anchors`（预览灯架 `PreviewRig_CaptainWarden` 隐藏；可动件/覆盖层/锚点在主工程带 `_CaptainWarden` 后缀，glb 内为规范名）；独立查看副本 `deliver/Enemy_CaptainWarden/Enemy_CaptainWarden.blend`。其余场景与资产未改动。
>
> **更新（2026-12-18，新增敌人阶段 A 第 2 个静态资产 `CaptainMessenger.glb`；不改动外部 9 个 glb 与 §1–§18 接口）**：
> - 新增 `export/CaptainMessenger.glb`（483,644 B，10 网格 + 3 空物体 = 13 节点，4,740 三角面 = 主体+PART 4,308 + 覆盖层 400 + COL 32，材质 2: `M_Accent`/`M_Corrupt`）；空甲信使长（风 · 堡垒 Boss）阶段 A 静态网格（2.1m，含可动 `PART_Weapon`/`PART_Cape`、黯蚀覆盖层 `OVERLAY_Corruption_Armor`/`OVERLAY_Corruption_Cape`、规范锚点 `ANCHOR_weak`/`ANCHOR_fx_skill`/`ANCHOR_drop_orb`），完整接口见 **§18**。
> - 主工程 `ThreeTowers.blend` 的 `Scene` 内新增集合 `Enemy_CaptainMessenger` / `_Overlay_Corrupt` / `_Collision` / `_Anchors`（预览灯架 `PreviewRig_CaptainMessenger` 隐藏）；主工程锚点对象名带 `_CaptainMessenger` 后缀避免全局重名，glb 内为规范名；独立查看副本 `deliver/Enemy_CaptainMessenger/Enemy_CaptainMessenger.blend`。其余场景与资产未改动。
>
> **更新（2026-12-18，新增敌人阶段 A 首个静态资产 `Knight.glb`；不改动外部 9 个 glb 与 §1–§16 接口）**：
> - 新增 `export/Knight.glb`（423,548 B，8 网格 + 3 空物体 = 11 节点，4,182 三角面 = 主体+PART 4,150 + COL 32，材质 2: `M_Accent`/`M_Corrupt`）；空甲骑士（杂兵）阶段 A 静态网格（无骨骼/动画），完整接口见 **§17**。
> - 主工程 `ThreeTowers.blend` 的 `Scene` 内新增集合 `Enemy_Knight` / `Enemy_Knight_Collision` / `Enemy_Knight_Anchors`（预览灯架 `PreviewRig_Knight` 隐藏）；其余场景与资产未改动。
>
> **更新（2026-12-17，新增 S2 水车磨坊内部 `scene_watermill.glb`，不改动外部 9 个 glb 与 §1–§12 接口）**：
> - 新增第 12 个 glb：`export/scene_watermill.glb`（1,219,084 B，70 网格 + 36 空物体，12,798 三角面，材质 4）；完整接入接口见 **§13**；`scripts/PROGRESS.md`、`deliver/S2_Watermill/README.md` 已同步。（2026-12-17 人形尺度检查后修正中歇台/北道重叠并重导：字节数由 1,232,512 → 1,219,084 B。）
>
> **历史更新（2026-12-17，新增 S1 风车磨坊内部 `scene_windmill.glb` 与 S4 风语哨垒内部 `scene_wind_outpost.glb`，不改动外部 9 个 glb 与 §1–§10 接口）**：
> - 新增第 10 个 glb：`export/scene_windmill.glb`（1,916,720 B，75 网格 + 24 空物体，20,514 三角面，材质 4）；完整接入接口见 **§11**。
> - 新增第 11 个 glb：`export/scene_wind_outpost.glb`（3,058,944 B，55 网格 + 38 空物体，32,344 三角面，材质 4）；完整接入接口见 **§12**。（2026-12-17 人形尺度检查后修正入口拱门并重导：字节数由 3,058,576 → 3,058,944 B。）
> - `scripts/PROGRESS.md`、`deliver/S1_Windmill/README.md`、`deliver/S4_WindOutpost/README.md` 已同步为轮 6 验收/导出完成。
>
> **历史更新（2026-12-15，仅预览渲染与 Blender 场景灯光，不改任何 glb 数据与接口）**：
> - 预览图与 `ThreeTowers.blend` 默认场景灯光已升级为**电影感黄昏**（AgX High Contrast；低角度暖金主光 + 冷蓝补光 + 橙红轮廓光 + 弱暖地面反光；World 用 Light Path 分光只让相机看到晚霞；合成器含冷暗部/暖高光、Bloom、暗角，风景镜头加薄雾）；`previews/river_flow_overview.mp4` 已同步重渲。
> - **glb 文件内容/字节尺寸/节点/三角面/锚点/碰撞/顶点色/UV/贴图/JSON 数值均未变化**，本文 §1–§10 的数据与公式仍然是唯一接口依据；预览图的亮度与色调不代表 glb 材质自发光（`M_Seal` 仍按 §3.2 由引擎按资产着色）。
> - `ThreeTowers.blend` 中 `Scene_Lighting` 为默认 4 灯、预览灯架/`COL_*` 默认隐藏，仅用于建模预览；不要从 `.blend` 的合成器/灯光推断 GLB 行为。

---

## 0. 快速结论（TL;DR）

- 引擎技术栈按设计文档：C++20 / OpenGL 4.5 / GLSL / GLFW / glad / GLM / cgltf / stb_image / Dear ImGui。
- 所有 glb 为 **glTF 2.0 二进制**，**Y 轴向上**，单位 **米**；无骨骼、无 morph、无内嵌动画（可动件由程序按 `PART_*` 节点驱动；草/河动画由 shader 按属性/公式驱动）。
- 建筑/堡垒 glb 的**建筑原点=地面中心**；正门朝 Blender 的 **-Y**（在 glb 里朝 **+Z**）。场景放置坐标见 §2。
- 外部 9 个 glb 材质全部以顶点色 `COLOR_0`（**线性 RGB**）为基础；只有草/河各内嵌 1 张 512×512 可平铺细节贴图；无透明混合材质；全部 `doubleSided=true`（S1/S4 内部场景另见 §11/§12：`M_Corrupt` 为 alpha 混合，用于薄雾覆盖层）。
- 节点名前缀固定：外部资产 `<Asset>_*` 主体静态件、`PART_*` 可动件、`SEAL_*` 封印、`PROP_*` 小道具、`OVERLAY_*` 污染覆盖层、`COL_*` 碰撞代理（不渲染，无材质）、`ANCHOR_*` 空节点锚点；S1 内部场景静态主体为 `WM_*`（§11），S4 风语哨垒静态主体为 `WO_*`（§12）。
- 外部 9 个 glb：6 个建筑/堡垒 + `terrain_preview.glb` + `terrain_grass.glb` + `river_water.glb`；另有内部场景 `scene_windmill.glb`（§11）与 `scene_wind_outpost.glb`（§12）。解析后请用 §1 的预期数值做断言自检。

---

## 1. 文件清单与解析自检数值

目录：`ThreeTowers/export/`

| glb 文件 | 大小 (B) | 节点数 | 网格节点 | 顶点色网格 | 三角面 (body+overlay+col) | 材质 | 内嵌贴图 |
|---|---:|---:|---:|---|---:|---|---|
| `beacon_tower.glb` | 764,136 | 29 | 25 (18+4+3) | 25 | 5826 + 1860 + 92 = **7778** | M_Stone/M_Wood/M_Roof/M_Accent/M_Seal/M_Corrupt | 无 |
| `windmill.glb` | 771,152 | 32 | 28 (19+4+5) | 28 | 5974 + 1808 + 88 = **7870** | 同上 6 个 | 无 |
| `watermill.glb` | 744,280 | 41 | 35 (27+5+3) | 35 | 6344 + 1060 + 72 = **7476** | 同上 6 个 | 无 |
| `windwatch.glb` | 833,584 | 33 | 27 (18+3+6) | 27 | 7452 + 904 + 252 = **8608** | M_Stone/M_Wood/M_Roof/M_Accent/M_Corrupt | 无 |
| `tidegate.glb` | 588,536 | 37 | 31 (22+3+6) | 31 | 5068 + 720 + 168 = **5956** | M_Stone/M_Wood/M_Roof/M_Accent/M_Corrupt | 无 |
| `emberhold.glb` | 499,228 | 31 | 23 (16+2+5) | 23 | 4230 + 584 + 156 = **4970** | M_Stone/M_Wood/M_Accent/M_Corrupt | 无 |
| `terrain_preview.glb` | 2,581,876 | 1 | 1 | 1 | **98,568** | M_Terrain | 无 |
| `terrain_grass.glb` | 19,888,528 | 25 | 25 | 25 | **231,258** | M_Grass | `tex_grass_detail_512` |
| `river_water.glb` | 438,672 | 1 | 1 | 1 | **9,870** | M_Water | `tex_water_flow_512` |

节点统计速查（含空节点）：

| 资产 | 总节点 | 本体 | OVERLAY | COL | ANCHOR | PART | SEAL | PROP |
|---|---:|---:|---:|---:|---:|---:|---:|---:|
| BeaconTower | 29 | 18 | 4 | 3 | 4 | 2 | 1 | 0 |
| Windmill | 32 | 19 | 4 | 5 | 4 | 2 | 1 | 8 |
| Watermill | 41 | 27 | 5 | 3 | 6 | 2 | 1 | 7 |
| Windwatch | 33 | 18 | 3 | 6 | 6 | 1 | 0 | 0 |
| Tidegate | 37 | 22 | 3 | 6 | 6 | 1 | 0 | 3 |
| Emberhold | 31 | 16 | 2 | 5 | 8 | 0 | 0 | 2 |
| terrain_preview | 1 | 1 | – | – | – | – | – | – |
| terrain_grass | 25 | 25 分块 | – | – | – | – | – | – |
| river_water | 1 | 1 | – | – | – | – | – | – |

> 读取要点：`COL_*` 网格没有材质（cgltf 中 material 为空或默认），**不要渲染**，只用来构建碰撞；`ANCHOR_*` 是空节点（translation 即坐标，glTF 坐标）。

---

## 2. 坐标、单位、朝向换算（硬规则）

### 2.1 世界坐标系
- 单位 **1 = 1 米**。
- 地图：X ∈ [-150, 150]（东 +X），Y ∈ [-150, 150]（北 +Y），Z 向上；原点=麦溪村中心。
- **建议游戏世界直接采用上述“Blender 世界坐标”（X 东 / Y 北 / Z 上，右手系）**，所有 JSON 中的坐标、锚点、地标都用这套坐标。

### 2.2 glTF 与世界的换算
Blender 导出使用 `export_yup=True`：
- Blender 局部坐标 `(x_b, y_b, z_b)` → glTF 局部坐标 `(x_g, y_g, z_g) = (x_b, z_b, -y_b)`。
- 反向（把 glb 里的局部坐标转回 Blender 世界方向）：`(x_g, y_g, z_g) → (x_b, y_b, z_b) = (x_g, -z_g, y_g)`。
- 矩阵形式：`p_world = place + C * p_gltf`，其中 `C(x,y,z) = (x, -z, y)`。
- 若引擎保留 glTF 的 Y-up 世界：地标位置换算为 `place_gltf = (place.x, place.z, -place.y)`，正门方向 = `+Z`。
- 建筑放置示例（Blender 世界）：`Windmill` 的 `place=(-45,25,12)`；其 glb 内任意节点平移 `t_g` 对应的世界坐标 = `(-45,25,12) + C(t_g)`。

### 2.3 建筑 glb 内部结构
- 静态件（`*_*`、`OVERLAY_*`、`COL_*`、`PROP_*`）节点 translation = (0,0,0)，网格顶点坐标已烘焙为“相对建筑地面中心”（再经 Y-up 转换）。
- 锚点 `ANCHOR_*`：空节点，translation = 相对建筑地面中心（glTF 坐标）。
- 可动件 `PART_*`：网格顶点相对自身轴心，节点 translation = 轴心相对建筑地面中心（glTF 坐标）；旋转/平移它在**节点局部/父空间**操作即可。
- 正门朝 Blender **-Y**（墙正面在 y 负方向）；落地时建筑地面 z = `place.z`。

### 2.4 地标放置表（Blender 世界坐标）

| id | 名称 | 类型 | place (x, y, z) | 台地半径 R | 说明 |
|---|---|---|---:|---:|---|
| village | 麦溪村 | 区域枢纽 | (0, 0, 10.0) | 30 | 中心广场，练习场/村庄；无房屋模型 |
| windmill | 风车磨坊 | 建筑（风） | (-45, 25, 12.0) | 10 | `windmill.glb` |
| watermill | 水车磨坊 | 建筑（水） | (32, -14, 10.5) | 9 | `watermill.glb`；水轮在 +X 侧接河 |
| beacon | 烽火塔 | 建筑（火） | (20, 115, 60.0) | 8 | `beacon_tower.glb`；山顶 |
| windwatch | 风语哨垒 | 堡垒（风） | (-110, 80, 32.0) | 18 | `windwatch.glb`；西北高地 |
| tidegate | 潮闸堡 | 堡垒（水） | (78, -98, 6.0) | 14 | `tidegate.glb`；河湾 |
| emberhold | 余烬岗 | 堡垒（火） | (55, 95, 36.0) | 14 | `emberhold.glb`；山腰岩壁 |

> 各台地内部在对应 `place.z` 高度平整（可由 `terrain_height_1025.png` 采样验证）。

---

## 3. 渲染与材质规范

### 3.1 顶点色
- 所有网格带 `COLOR_0`（`Col` 属性，CORNER 域，RGBA；A=1）。**glTF 的 COLOR_0 是线性 RGB**，不要做 sRGB→linear 解码。
- 材质基础规则：`baseColor = COLOR_0.rgb`（草/河再乘内嵌贴图，见 §3.3）。
- 粗糙度/金属度（各材质统一在 glb 里）：

| 材质 | 用途 | roughness | metallic | 备注 |
|---|---|---:|---:|---|
| `M_Stone` | 石/砖/白灰/地表岩石色（顶点色着色） | 0.90 | 0 | |
| `M_Wood` | 木结构/木门/木架等 | 0.90 | 0 | |
| `M_Roof` | 屋顶/瓦片/石板顶 | 0.90 | 0 | |
| `M_Accent` | 金属/青铜/铁件/旗帜/羽毛/壁画等（顶点色区分） | 0.90 | 0 | 颜色全在顶点色里 |
| `M_Seal` | 三座建筑的封印 `SEAL_*` | 0.90 | 0 | 发光由程序驱动，见 §3.2 |
| `M_Corrupt` | 污染覆盖层 `OVERLAY_*`（根须/泥/晶簇/暗水等） | 0.90 | 0 | 顶点色表现紫黑/污泥/黑水 |
| `M_Terrain` | 地形 | 0.95 | 0 | 仅顶点色 |
| `M_Grass` | 立体草/野花/芦苇 | 0.88 | 0 | 顶点色 × `tex_grass_detail_512` |
| `M_Water` | 河面 | 0.16 | 0 | 顶点色 × `tex_water_flow_512` + 程序流动 |

- 所有材质 `doubleSided=true`（草叶/旗帜为单层薄片，必须关背面剔除；其余关闭剔除也不影响）。无 alpha 混合、无透明物体，渲染顺序无特殊要求。
- 建筑/堡垒 glb 全部材质 `BaseColor` 来自 `COLOR_0`，没有贴图、没有 normal map。

### 3.2 封印 `M_Seal`（重要）
- 导出时 `Emission Strength=0`，glb 的 `M_Seal` **没有有效 emissiveFactor**（不要依赖 glb 里的发光设置）。
- 引擎在 shader 中对 `M_Seal` 材质单独处理：`emission = sealColor * intensity`（或直接 `albedo = mix(baseColor, sealColor*boost, ...)`），颜色按资产区分：

| 资产 | 封印节点 | 发光颜色 sRGB | 线性 RGB | 说明 |
|---|---|---|---|---|
| BeaconTower | `SEAL_Fire` | `#D9742B` | (0.694, 0.175, 0.024) | 火；污染时微亮/解放时强亮，强度由玩法驱动 |
| Windmill | `SEAL_Wind` | `#2E9C8B` | (0.027, 0.332, 0.258) | 风 |
| Watermill | `SEAL_Water` | `#3B7FC4` | (0.044, 0.212, 0.558) | 水 |

- 堡垒没有 `SEAL_*`；用 `PART_*` / 试炼机关表现状态（§8）。

### 3.3 草与河的内嵌贴图
- `terrain_grass.glb`：`M_Grass` 的 `baseColorTexture` = `tex_grass_detail_512`（512² PNG 可平铺“细节乘数”贴图，线性值约 0.4–1.2，不是完整花色）。最终颜色 = `texture(UV0).rgb * COLOR_0.rgb`。
- `river_water.glb`：`M_Water` 的 `baseColorTexture` = `tex_water_flow_512`（512² 可平铺水纹/高光细节乘数），最终底色 = `texture(UV0 滚动).rgb * COLOR_0.rgb`。
- 贴图已嵌入 glb 的 BIN，无需外部图片；读取用 stb_image（源 PNG 也在 `terrain/` 下同名可查）。贴图按 sRGB 采样（引擎里保持常规 sRGB 纹理采样即可；顶点色是线性）。

---

## 4. 地形与数据文件

### 4.1 `terrain/terrain_meta.json`（地形权威数据）
主要字段：
- `bounds`：`xmin=-150,xmax=150,ymin=-150,ymax=150,size=300`；轴定义 X 东/Y 北/Z 上，米。
- `height_map`：`terrain_height_1025.png`，1025×1025 16-bit 灰度；**row 0 = 北 (y=+150)，col 0 = 西 (x=-150)**；`z = zmin + (pixel/65535)*(zmax-zmin)`，`zmin=-4.0, zmax=76.0`；`cell_size = 300/1024 ≈ 0.29297 m`。推荐角色/道具贴地直接双线性采样高度图（比射线测 9.8 万三角网格便宜且精确）。
- `splat_map`：`terrain_splat_1024.png` RGBA 8-bit，row0=北；通道 `R=grass, G=rock, B=dirt_road, A=riverbed_beach`（权重，可直接用于草/路/水的混合或判断可行走/不可行走）。
- `grass_mask`：`terrain_grassmask_512.png` 8-bit 灰度，密度 0..1 = value/255，row0=北（草甸分布参考）。
- `landmarks`：7 个地标的 `id/name/x/y/z_spec/z_actual/radius/...`（与 §2.4 一致）。
- `river`：`centerline` = 706 个 `[x, y, water_z]` 点（从北 y=+150 到南 y=-150，水面高程 26→2m，折线间距约 0.5m）；`width_range=[7.0, 8.1]`（水面宽）；`depth_below_water=2.5`。
- `river_control_points`：12 个 `[x,y,water_z]` 控制点（如需自己插值水面高度可用）。
- `roads`：7 条路线（`id/name/kind/width/actual_max_slope_deg/length/points:[x,y,z]`）：
  `road_windmill`(3.0m,41.55m)、`road_watermill`(3.0,25.97)、`road_beacon`(path/3.0,187.15)、`road_emberhold`(3.0,109.81)、`road_windwatch`(3.0,61.16)、`road_tidegate`(3.0,112.74)、`ramp_windwatch`(3.2,65.45)。可用于寻路/行走引导；道路在地形上已压平并刷成土路颜色。
- `bridge_sites=[]`（无桥）。

### 4.2 `terrain_preview.glb`
- 单节点 `Terrain_Preview`，223×223 顶点网格，300×300m，**世界原点在 (0,0,0)**（不用再加 place；直接把 glb 放在世界原点即可，注意 Y-up 转换后 y=Blender z）。
- 98,568 三角，`M_Terrain`，`COLOR_0` 为草地/岩石/土路/河滩/湿沙混合后的最终地表色（已做草色细化）；无贴图。
- 地形高度最高约 74m；草原/山地/道路/河床颜色都已烘焙进顶点色。

### 4.3 `terrain_grass.glb` + `export/terrain_grass_meta.json`
- 25 个网格节点 `Grass_Chunk_<r>_<c>`（r,c = 0..4）：每块为 60m×60m 网格，`r` 从南到北（0 = y∈[-150,-90]，4 = y∈[90,150]），`c` 从西到东（0 = x∈[-150,-90]）。分块整体在**世界坐标系（原点=地图中心）**，用于视锥/LOD 裁剪或整体开关。
- 共 **9,930 丛** / **382,674 顶点** / **231,258 三角**（`meadow 8800`、`flower 800`、`reed 330`）；无骨骼无动画。
- 顶点属性：`POSITION`、`NORMAL`（统一朝上偏软法线）、`COLOR_0`（线性草色）、`TEXCOORD_0`（草纹理平铺 UV：u 沿叶宽 0..0.5，v = 高度米×2.2）、`TEXCOORD_1` = `(sway权重 0根→1梢, phase 随机0..1)`。
- 材质 `M_Grass`：`baseColorTexture × COLOR_0`，roughness 0.88，doubleSided。
- 分块包围盒/丛数等见 meta JSON `layout.chunks_meta`（字段：`name/grid/tris/verts/bounds=[xmin,ymin,zmin,xmax,ymax,zmax]`，Blender 世界坐标）。
- 静态渲染即可（不写 shader 时草静止）；风摆 shader 见 §7.1。

### 4.4 `river_water.glb` + `export/river_water_meta.json`
- 单节点 `River_Water`，5,648 顶点 / 4,935 四边面 / 9,870 三角；沿河道 706 个截面 × 8 列，流程 354.02m；**世界坐标系（原点=地图中心）**，放在世界原点即可。
- 水面覆盖真实河岸水位线（含岸坡宽，半宽约 4.94–6.68m，边缘埋入岸坡 0.22m 防漏缝）；z = 河道水面高程（2→26m），覆盖了原 `terrain_preview` 的蓝色河床带。
- 顶点属性：`COLOR_0` = 水色（河心深蓝绿 `#144A66` → 近岸浅青 `#5AAFC4`，坡度/岸线/水车磨坊与潮闸堡附近的泡沫泛白已烘焙）；`TEXCOORD_0` = `(offset_m/4.0, arc_m/4.0)`（offset 横向带符号，arc 顺流累计弧长，均以米计，平铺 4m）；`TEXCOORD_1` = `(flow_speed_factor 0.55..1.0, foam_mask 0..1)`。
- 材质 `M_Water`：`baseColorTexture × COLOR_0`（动态时乘两层滚动贴图 + 泡沫高光），roughness 0.16，doubleSided。
- 流向：`+V`（即 `arc` 增大方向）= 从北（y=+150）到南（y=-150）。
- 贴图 `tex_water_flow_512` 平铺 4m；两层 UV 滚动：层1 速度 1.0 m/s，层2 速度 1.5 m/s（缩放 1.73 倍 + 旋转 12° + 偏移 (0.13,0)）；8s 恰好滚 2 / 3 个纹理周期（无缝循环）。
- 波浪参数（在 shader 里用 `UV0` 还原）：`s_arc = UV0.y * 4.0`，`s_off = UV0.x * 4.0`：
  ```
  dz = 0.035*sin(2π*(s_arc/7.0 - t/4.0))
     + 0.022*sin(2π*(s_off/3.2 + s_arc/2.8 - t/2.0))
     + 0.012*sin(2π*(s_arc/1.6 + s_off/1.4 - t/2.0))
  ```
  （周期 4s / 2s，整除 8s；沿世界 Z/Blender 上方向位移）。
- 泡沫坡度区间 `[0.050, 0.115]`（`grade = -dz_centerline/ds`）；`UV1.y` 即每顶点泡沫遮罩。

---

## 5. 各资产接口（逐资产）

> 坐标说明：下表锚点/枢轴坐标为**相对建筑地面中心的 Blender 坐标** `(x,y,z)`；世界坐标 = `place + 局部`（见 §2.4）；在 glb 中对应节点 translation 已经转为 glTF `(x, z, -y)`。
> 所有资产的主体网格对象都可用名字直接索引；`COL_*` 不建议渲染；`OVERLAY_*` 整体按污染/净化状态显隐。

### 5.1 BeaconTower 烽火塔（`beacon_tower.glb`）
- place `(20, 115, 60)` | 29 节点 | 本体 18 / overlay 4 / col 3 / anchor 4 | 面数 7778 (5826+1860+92) | 材质 6 | 封印色 `#D9742B`。
- 本体节点（18）：`BeaconTower_Base, BeaconTower_Steps, BeaconTower_LowWall, BeaconTower_Body, BeaconTower_Band, BeaconTower_TopPlatform, BeaconTower_Corbels, BeaconTower_Merlons, BeaconTower_DoorFrame, BeaconTower_Door, BeaconTower_Door_Iron, BeaconTower_Shed, BeaconTower_Woodpile, BeaconTower_Flagpole, BeaconTower_Flag, PART_Brazier, PART_Fuel, SEAL_Fire`。
- **可动件**：

| 节点 | 枢轴 (相对) | 类型 | 默认/建议 |
|---|---|---|---|
| `PART_Brazier` | (0, 0, 17.6) | 火盆整体（塔顶平台中心） | 静态或轻微动画；原点=火盆底部轴心 |
| `PART_Fuel` | (0, 0, 17.6) | 燃料堆 | **污染时隐藏该节点**（由 `OVERLAY_Crystals_Brazier` 替代显示） |

- **锚点**：`ANCHOR_seal (0,-2.87,4.0 朝-Y)`、`ANCHOR_flame (0,0,18.8 火盆中心上方0.5m)`、`ANCHOR_door_enter (0,-4.46,0 门前1.5m)`、`ANCHOR_top_cam (-4.6,-4.6,19.2 看向塔顶)`。
- **碰撞代理**：`COL_Tower`（圆台 r3→2.2, z0.8..16.8）、`COL_Base`（盒 ±8, z0..0.8）、`COL_Shed`（x2.8..5.8, y±1.25, z0.8..3.0）。
- **污染覆盖层**：`OVERLAY_Vines_Tower, OVERLAY_Vines_Door, OVERLAY_Crystals_Brazier, OVERLAY_Thorns_Base`（污染时显示；净化后隐藏，并显示 `PART_Fuel`、点亮 `SEAL_Fire`）。

### 5.2 Windmill 风车磨坊（`windmill.glb`）
- place `(-45, 25, 12)` | 32 节点 | 本体 19（含 8 `PROP_*`）/ overlay 4 / col 5 / anchor 4 | 面数 7870 (5974+1808+88) | 材质 6 | 封印色 `#2E9C8B`。
- 本体节点：`Windmill_Base/Tower/StoneBand/DoorFrame/Door/DoorIron/StairDoor/Stairs`，`PART_Cap, PART_Blades, SEAL_Wind`，`PROP_Sack_01..04, PROP_Barrel_01/02, PROP_Millstone, PROP_Cart`。
- **可动件**：

| 节点 | 枢轴 (相对) | 轴/方式 | 默认/建议 |
|---|---|---|---|
| `PART_Blades` | (0, -1.5, 12.5) | **绕局部 Y 轴旋转**（轮面 XZ） | 静止姿态 45° X 形；污染时锁定；净化后绕 Y 持续转动（角速度自定，例如 0.5–0.8 rad/s）；与 `OVERLAY_Roots_Blades` 同一静止姿态——污染时显示覆盖层且不转，净化时隐藏覆盖层再转 |
| `PART_Cap` | (0, 0, 11.0) | 绕局部 Z 轴旋转（风帽/尾梁可转向） | 通常静态；可用于风向转动 |

- **锚点**：`ANCHOR_Windmill_seal (0,-3.077,4.9)`、`ANCHOR_blade_hub (0,-1.5,12.5)`、`ANCHOR_Windmill_door_enter (0,-4.96,0)`、`ANCHOR_fx_flour (2,0,1)`（面粉特效点）。
- **碰撞代理**：`COL_Windmill_Tower`（圆台 r4→2.3 z0..11）、`COL_Stairs`（x2.75..7.85, y±0.66, z0..5.5）、`COL_Props_West (-3.76..-1.0, -4.66..-2.28, 0..1.12)`、`COL_Props_East (1.31..2.89, -4.76..-3.22, 0..0.85)`、`COL_Props_Cart (5.44..7.53, -3.84..-2.08, 0..0.71)`。
- **污染覆盖层**：`OVERLAY_Roots_Blades, OVERLAY_Roots_Tower, OVERLAY_Roots_Door, OVERLAY_Crystals_Base`。净化后隐藏覆盖层、点亮 `SEAL_Wind`、启动 `PART_Blades`。

### 5.3 Watermill 水车磨坊（`watermill.glb`）
- place `(32, -14, 10.5)` | 41 节点 | 本体 27（含 7 `PROP_Watermill_*`/`PROP_Boat`/`PROP_Ladder`）/ overlay 5 / col 3 / anchor 6 | 面数 7476 (6344+1060+72) | 材质 6 | 封印色 `#3B7FC4`。
- 本体节点：`Watermill_StoneWall/UpperWall/Gables/TimberFrame/Roof/Chimney/DoorFrame/Door/DoorIron/Steps/Balcony/BalconyDoor/Windows/Flume/FlumeIntake/FlumeSupports/Pool`，`PART_Wheel, PART_Sluice, SEAL_Water`，`PROP_Watermill_Sack_01..03, PROP_Watermill_Barrel_01/02, PROP_Boat, PROP_Ladder`。
- **可动件**：

| 节点 | 枢轴 (相对) | 轴/方式 | 默认/建议 |
|---|---|---|---|
| `PART_Wheel` | (6.6, 0, 3.4) | **绕局部 X 轴旋转**（轮面 YZ） | 直径 6 宽 2；污染时静止/卡住；净化后绕 X 转（轮下部与 `OVERLAY_Sludge_Wheel` 重叠，污染时显示泥） |
| `PART_Sluice` | (11.1, 0, 6.453) | **沿 +Z 平移（提起闸板）** | 原点=闸板底部中心；`location.z + lift`，提 0.5~1.2m 可表现放水；闸板 1.2×1.5 |

- **锚点**：`ANCHOR_Watermill_seal (3,-3.5,1.55 朝-Y)`、`ANCHOR_wheel_axis (6.6,0,3.4)`、`ANCHOR_water_in (12.35,0,6.9 渠首进水口)`、`ANCHOR_water_flume_end (7.9,0,6.485 水槽出料口)`、`ANCHOR_water_pool (6.7,0,0.1 回水池水面)`、`ANCHOR_Watermill_door_enter (0,-5.06,0)`。
- **碰撞代理**：`COL_Watermill_House (x±5.2, y±3.7, z0..8)`、`COL_Pool (x5.2..8.2, y±3.0, z-0.8..0.2，4 薄壁盒合并)`、`COL_Wheel (x5.52..7.68, y±3.04, z0.36..6.44 扁盒)`。
- **污染覆盖层**：`OVERLAY_Sludge_Flume, OVERLAY_Sludge_Pool, OVERLAY_Sludge_Wheel, OVERLAY_Watermill_Roots_Door, OVERLAY_DarkWater_Plane`。净化后隐藏全部覆盖层、点亮 `SEAL_Water`、启动 `PART_Wheel` 并可按谜题驱动 `PART_Sluice`。
- 注意：`Watermill_Water` 不存在；水池/水槽的本体是 `Watermill_Pool/Flume`（石/木结构），水面只在污染覆盖层 `OVERLAY_DarkWater_Plane` 里；净化后水面可隐藏或由程序补清水面。

### 5.4 Windwatch 风语哨垒（`windwatch.glb`）
- place `(-110, 80, 32)` | 33 节点 | 本体 18 / overlay 3 / col 6 / anchor 6 | 面数 8608 (7452+904+252) | 材质 5（无 M_Seal）| 无 PROP。
- 本体节点：`Windwatch_WallRing, Gatehouse, OuterGate, OuterGateIron, Keep, KeepRoof, InnerGate, InnerGateIron, FeatherMarks, Windows, WatchTower, BellPedestals, BellFrames, Bells, Pillars, Rubble, BannerPoles, Banners`，`PART_Vane`。
- **可动件**：

| 节点 | 枢轴 (相对) | 轴/方式 | 默认/建议 |
|---|---|---|---|
| `PART_Vane` | (4.0, 9.2, 12.15) | 绕局部 Z 轴旋转（风向标） | 瞭望塔桅杆顶；常转（小角速度）或按风向对齐 |

- **锚点与风铃试炼**：3 只青铜风铃挂在 3 座石台木架上，分别对应锚点：
  `ANCHOR_Windwatch_bell_1 (-5.4, 0, 2.21)`（西侧）、`ANCHOR_Windwatch_bell_2 (5.4, 0, 2.21)`（东侧）、`ANCHOR_Windwatch_bell_3 (-3.2, 2.9, 2.21)`（主堡左前方，**被石柱 (-3.2,1.8) 从南侧遮挡**，需要绕位）。
  玩法：门楣 `Windwatch_FeatherMarks` 刻有 1/2/3 组羽毛浮雕（共 6 片，位于内门上方 (0,3.34,6.75) 附近）；按 1→2→3 顺序吹响对应风铃，门（`Windwatch_InnerGate`）开启。其余锚点：`ANCHOR_Windwatch_gate_enter (0,-16.9,0)`（外门前1.5m）、`ANCHOR_Windwatch_inner_gate (0,2.6,1.8)`（风铃之门前）、`ANCHOR_Windwatch_orb (0,7.0,1.6)`（主堡深处/宝珠）。
- **碰撞代理**：`COL_Windwatch_WallRing`（10 段墙盒，南门缺口）、`COL_Windwatch_Gatehouse`、`COL_Windwatch_Keep`、`COL_Windwatch_Tower`、`COL_Windwatch_Bells`（3 石台盒，范围约 x-6.95..6.95, y-0.75..4.45, z0..3.1）、`COL_Windwatch_Pillars`（5 柱盒）。
- **污染覆盖层**：`OVERLAY_Windwatch_Vines_Keep, OVERLAY_Windwatch_Vines_Wall, OVERLAY_Windwatch_Crystals`（净化后隐藏）。

### 5.5 Tidegate 潮闸堡（`tidegate.glb`）
- place `(78, -98, 6)` | 37 节点 | 本体 22（含 3 PROP）/ overlay 3 / col 6 / anchor 6 | 面数 5956 (5068+720+168) | 材质 5（无 M_Seal）。
- 本体节点：`Tidegate_OuterWalls, Gatehouse, OuterGate, OuterGateIron, CrestWheel, Trench, Channels, Water, SluiceFrames, SluiceGates, ValveWheels, Hall, Roof, InnerGate, InnerGateIron, HallCrest, Windows, Aqueduct`，`PART_Bridge`，`PROP_Tidegate_Barrel_01/02, PROP_Tidegate_Crate_01`。
- **可动件与水位试炼**：

| 节点 | 枢轴 (相对) | 轴/方式 | 默认/建议 |
|---|---|---|---|
| `PART_Bridge` | (0, 0.4, 0.0) | **沿 +Z 平移（浮桥浮起）** | 默认下沉：桥面顶 z=+0.20，水面 z=+0.30，沟壁顶 z=+0.50（原点=浮桥底部中心）。玩法水位 0..4：水位=2 时可通行 → 建议 `PART_Bridge.z += 0.30~0.50`（如 +0.40，桥面到 +0.60 高于沟沿）；≥3 时桥头被淹（保持低位或触发落水）；水位 0/1 保持默认沉没 |

- 水位交互：`ANCHOR_Tidegate_valve_in (-8.45, 0.4, 3.0)`（西侧注水阀，水位 +1）、`ANCHOR_Tidegate_valve_out (8.45, 0.4, 3.0)`（东侧排水阀，水位 -1）。对应可视件：`Tidegate_ValveWheels`（两只青铜水平手轮）、`Tidegate_SluiceFrames/SluiceGates`（石框+锈铁闸板，位于沟两端 x≈±8.45）。`Tidegate_Water` 是静态黑水面（水池左右两片 + 两条庭院渠道水条）；水位变化时程序可整体升降/缩放它或自行用平面替换。
- 深层逻辑：水位 0..4（初始建议 0 或 1）；每次命中阀门 ±1，clamp 到 0..4；到达 2 时 `PART_Bridge` 升到可通行高度；≥3 时桥头被淹（角色到桥区判定失败/减速/重置均可）。
- 其余锚点：`ANCHOR_Tidegate_gate_enter (0,-13.5,0)`（南门外1.5m）、`ANCHOR_Tidegate_inner_gate (0,3.1,1.68)`（官邸门前）、`ANCHOR_Tidegate_orb (0,7.0,1.8)`（官邸内/宝珠）、`ANCHOR_Tidegate_bridge (0,0.4,0.20)`（浮桥面中心）。
- **碰撞代理**：`COL_Tidegate_OuterWalls`（外院墙，南门缺口）、`COL_Tidegate_Gatehouse`、`COL_Tidegate_Hall`、`COL_Tidegate_Trench`（4 壁盒，深沟可掉入）、`COL_Tidegate_Bridge`（浮桥面盒，桥升起后记得更新/同步碰撞或按 `PART_Bridge` 位移）、`COL_Tidegate_Valves`（东西闸门 2 盒）。
- **污染覆盖层**：`OVERLAY_Tidegate_Vines_Hall, OVERLAY_Tidegate_Vines_Gate, OVERLAY_Tidegate_Crystals`。

### 5.6 Emberhold 余烬岗（`emberhold.glb`）
- place `(55, 95, 36)` | 31 节点 | 本体 16（含 2 PROP）/ overlay 2 / col 5 / anchor 8 | 面数 4970 (4230+584+156) | 材质 4（M_Stone/M_Wood/M_Accent/M_Corrupt）| **无 PART**（静态场景，石门/火盆状态由程序驱动）。
- 本体节点：`Emberhold_Cliff, Gate, GateIron, MuralPanel, MuralGlyphs, BrazierPedestals, EntrancePillars, BrazierBowls, BrazierFuel, RuinWalls, CharredDebris, Rubble, BannerPoles, Banners`，`PROP_Emberhold_Bucket, PROP_Emberhold_WoodPile`。
- **传信火盆试炼**：
  - 石门前一圈 4 只火盆（另有入口 2 根石柱顶置 2 只小火盆，几何合并在 `Emberhold_BrazierBowls`/`BrazierFuel` 同一网格中，位置见下表；不区分对象，所以**单只火盆的“点亮”表现请用程序特效/点光源/自发光 sprite 在锚点处实现**）。

| 锚点 | 相对坐标 | 位置 | 顺序 |
|---|---|---|---|
| `ANCHOR_Emberhold_brazier_1` | (-2.85, -1.0, 1.28) | 近·左 | 1（先近） |
| `ANCHOR_Emberhold_brazier_2` | (2.85, -1.0, 1.28) | 近·右 | 2 |
| `ANCHOR_Emberhold_brazier_3` | (-2.85, -6.6, 1.28) | 远·左 | 3 |
| `ANCHOR_Emberhold_brazier_4` | (2.85, -6.6, 1.28) | 远·右 | 4（后远） |

  - 线索：`Emberhold_MuralPanel/MuralGlyphs` 位于石门上方岩壁 `(0, 3.34, 6.75)`：4 枚火焰浮雕从左到右下方各有 1/2/3/4 个圆点（共 10 点），表示“先近后远”的顺序 1→2→3→4。按 1→2→3→4 点燃后开启 `Emberhold_Gate`（石门为静态双扇石板，开门表现由程序做位移/隐藏/切换均可，门位于 (0,1.55~1.9, 0..4.85)）。
  - 其余锚点：`ANCHOR_Emberhold_gate_enter (0,-11.6,0)`（入口）、`ANCHOR_Emberhold_stone_gate (0,1.55,2.4)`（石门前）、`ANCHOR_Emberhold_orb (0,5.2,2.0)`（石门深处/宝珠）、`ANCHOR_Emberhold_mural (0,3.34,6.75)`（壁画）。
- **碰撞代理**：`COL_Emberhold_Cliff (x±7.7, y3.7..10.3, z0..9.2)`、`COL_Emberhold_Gate (x±2.9, y1.5..3.7, z0..5.4)`、`COL_Emberhold_Braziers`（4 石台盒，x±3.4, y-7.15..-0.45, z0..1.5）、`COL_Emberhold_Pillars`（2 入口柱盒）、`COL_Emberhold_Walls`（5 残墙盒，x±10.54, y-8.93..3.14）。
- **污染覆盖层**：`OVERLAY_Emberhold_Vines_Gate, OVERLAY_Emberhold_Crystals`。

---

## 6. 各资产主体对象名单（glb 节点名）

- **BeaconTower 本体 (18)**：`BeaconTower_Base, BeaconTower_Steps, BeaconTower_LowWall, BeaconTower_Body, BeaconTower_Band, BeaconTower_TopPlatform, BeaconTower_Corbels, BeaconTower_Merlons, BeaconTower_DoorFrame, BeaconTower_Door, BeaconTower_Door_Iron, BeaconTower_Shed, BeaconTower_Woodpile, BeaconTower_Flagpole, BeaconTower_Flag, PART_Brazier, PART_Fuel, SEAL_Fire`
- **Windmill 本体 (19)**：`Windmill_Base, Windmill_Tower, Windmill_StoneBand, Windmill_DoorFrame, Windmill_Door, Windmill_DoorIron, Windmill_StairDoor, Windmill_Stairs, PART_Cap, PART_Blades, SEAL_Wind, PROP_Sack_01..04, PROP_Barrel_01, PROP_Barrel_02, PROP_Millstone, PROP_Cart`
- **Watermill 本体 (27)**：`Watermill_StoneWall, UpperWall, Gables, TimberFrame, Roof, Chimney, DoorFrame, Door, DoorIron, Steps, Balcony, BalconyDoor, Windows, Flume, FlumeIntake, FlumeSupports, Pool, PART_Wheel, PART_Sluice, SEAL_Water, PROP_Watermill_Sack_01..03, PROP_Watermill_Barrel_01/02, PROP_Boat, PROP_Ladder`
- **Windwatch 本体 (18)**：`Windwatch_WallRing, Gatehouse, OuterGate, OuterGateIron, Keep, KeepRoof, InnerGate, InnerGateIron, FeatherMarks, Windows, WatchTower, BellPedestals, BellFrames, Bells, Pillars, Rubble, BannerPoles, Banners, PART_Vane`（注：`PART_Vane` 算在 18 内）
- **Tidegate 本体 (22)**：`Tidegate_OuterWalls, Gatehouse, OuterGate, OuterGateIron, CrestWheel, Trench, Channels, Water, SluiceFrames, SluiceGates, ValveWheels, Hall, Roof, InnerGate, InnerGateIron, HallCrest, Windows, Aqueduct, PART_Bridge, PROP_Tidegate_Barrel_01/02, PROP_Tidegate_Crate_01`
- **Emberhold 本体 (16)**：`Emberhold_Cliff, Gate, GateIron, MuralPanel, MuralGlyphs, BrazierPedestals, EntrancePillars, BrazierBowls, BrazierFuel, RuinWalls, CharredDebris, Rubble, BannerPoles, Banners, PROP_Emberhold_Bucket, PROP_Emberhold_WoodPile`

> 没有任何 `.001` 后缀，所有名字在 glb 中唯一。

---

## 7. Shader 契约（草 / 河）

> 若时间紧可先静态渲染全部资产（草静止、水静止贴图），不影响可玩性；以下为完整效果。

### 7.1 草风摆（`terrain_grass.glb`，顶点着色器，GLSL 片段）

输入：`a_position`（模型/世界坐标，建议草块放在世界原点即世界坐标）、`a_color`(COLOR_0 线性)、`a_uv0`、`a_uv1`(`x=sway 0..1, y=phase 0..1`)；uniform `float u_time`（秒）。风向 `wind_dir = normalize(vec2(0.94, 0.34))`（世界 XY，Blender 平面）。

```glsl
float sway  = a_uv1.x;
float phase = a_uv1.y;
vec3  wp    = a_position;                      // 世界坐标 (Blender X,Y,Z 方向)
float t     = u_time;
float w1 = sin(6.2831853*(t/4.0) + phase*6.2831853 + 0.45*wp.x + 0.18*wp.y);
float w2 = sin(6.2831853*(t/8.0) + phase*6.2831853 + 0.27*wp.x - 0.40*wp.y);
float disp = pow(sway, 1.6) * 0.17 * (0.62*w1 + 0.38*w2 + 0.16);
vec2  wdir = vec2(0.94, 0.34);
vec3  off  = vec3(wdir.x*disp, wdir.y*disp, -0.20*disp);
vec3  world_pos = wp + off;
```
颜色：`albedo = texture(u_grassTex, a_uv0).rgb * a_color.rgb;`（线性；roughness 0.88）。周期 4s/8s 对齐 8s 循环。

### 7.2 河水（`river_water.glb`，顶点 + 片元）

水面顶点属性：`a_position`（世界原点坐标，Blender 世界方向）、`a_uv0`（U=横向/4m, V=顺流弧长/4m）、`a_uv1`（x=流速系数, y=泡沫遮罩）、`a_color`（线性水色）。时间 `t` 秒。

```glsl
// 顶点波浪 (位移沿世界上方向 = Blender Z)
float s_arc = a_uv0.y * 4.0;
float s_off = a_uv0.x * 4.0;
float dz = 0.035*sin(6.2831853*(s_arc/7.0 - t/4.0))
         + 0.022*sin(6.2831853*(s_off/3.2 + s_arc/2.8 - t/2.0))
         + 0.012*sin(6.2831853*(s_arc/1.6 + s_off/1.4 - t/2.0));
vec3 world_pos = a_position + vec3(0.0, 0.0, dz);

// 片元: 双层顺流滚动细节贴图 + 泡沫
vec2 uv1 = a_uv0 + vec2(0.0, -1.0 * t / 4.0);                 // 1.0 m/s
vec2 uv2 = mat2(cos(0.2094), -sin(0.2094), sin(0.2094), cos(0.2094)) * (a_uv0 * 1.73) + vec2(0.13, -1.5 * t / 4.0 * 1.73); // 1.5 m/s, 12°
float d1 = dot(texture(u_waterTex, uv1).rgb, vec3(0.3333));
float d2 = dot(texture(u_waterTex, uv2).rgb, vec3(0.3333));
float detail = mix(d1, d2, 0.45);                              // 或 (d1+d2)*0.5
vec3  base   = a_color.rgb * (0.62 + 0.52 * detail);           // 水色 × 细节乘数
float foam   = smoothstep(0.72, 0.94, d2) * a_uv1.y;           // 动态白沫高光
vec3  albedo = mix(base, vec3(0.82, 0.93, 0.96), foam * 0.85);
```
- roughness 0.16、高光较强；可按需加简单 fresnel/天空反射。采样贴图保持 REPEAT。8s 循环（层1 移 2 周期、层2 移 3 周期，波浪周期 4/2s 整除 8s）。

---

## 8. 状态机 / 玩法挂钩建议（引擎实现约定）

### 8.1 污染 / 净化（三座建筑）
- 每个建筑维护 `bool corrupted`（或污染度 0..1）：
  - `true`：显示该资产 `*_Overlay_Corrupt` 全部 `OVERLAY_*` 节点；`SEAL_*` emission 低/0；锁定 `PART_*` 转动（Windmill 隐藏/不转；Watermill 不转；Beacon 显示 `OVERLAY_Crystals_Brazier`、隐藏 `PART_Fuel`）。
  - `false`（解放后）：隐藏全部 `OVERLAY_*`；`SEAL_*` 按 §3.2 颜色点亮（强度自定，如 emission * 2–4）；显示 `PART_Fuel`；启动 `PART_Blades`/`PART_Wheel`/`PART_Cap` 等转动；可选显示 `ANCHOR_fx_flour` 粒子。
- 颜色/强度驱动：为 `M_Seal` 准备单独 shader 分支或 per-object uniform（因为 glb 里 emissiveFactor 为空）。
- 进入点：三座建筑 `ANCHOR_*_door_enter` 触发渐黑切换，进入对应室内小场景（已建模为 `scene_windmill.glb` / `scene_watermill.glb` / `scene_beacon.glb`，见 §11/§13/§14）。

### 8.2 三座堡垒试炼
- **Windwatch 风铃之门**：状态机 `sequence`，按 `ANCHOR_Windwatch_bell_1 → _2 → _3` 顺序命中有效（可用玩家位置与铃锚点距离/射线/球形触发；顺序错则复位）；全部正确后开门（`Windwatch_InnerGate` 可做旋转/下滑/淡出或切换碰撞由玩法定）；`ANCHOR_Windwatch_orb` 放宝珠交互点。
- **Tidegate 闸门与浮桥**：水位 int `0..4`；命中 `valve_in` +1、`valve_out` -1（clamp 0..4）；水位 2 时 `PART_Bridge` 升到可通行（z += 0.30~0.50），≥3 判定桥头被淹；`Tidegate_Water` 可按 `水位/4` 在 z 上调或做动画；`ANCHOR_Tidegate_orb` 为宝珠交互点。
- **Emberhold 传信火盆**：序列 `brazier_1 → 2 → 3 → 4`（对应壁画 1/2/3/4 圆点，先近后远）；错误复位全部；完成开 `Emberhold_Gate`（隐藏/平移/切换均可）并开放 `ANCHOR_Emberhold_orb`。点亮视觉：在 4 个 brazier 锚点处加粒子/点光/自发光 billboard（模型内置火盆为焦黑静态，未含火焰）。
- 每个堡垒的 `ANCHOR_*_gate_enter` 作为到达点/试炼激活范围中心；`ANCHOR_*_inner_gate`/`orb` 作为深层过渡与奖励点。

### 8.3 碰撞建议
- `COL_*` 无材质：加载时提取其 AABB（或逐盒）建静态碰撞体；`COL_Tidegate_Bridge` 需随 `PART_Bridge` 当前 z 更新。
- 地面行走：直接采样 `terrain_height_1025.png`（§4.1 公式）；水面不可行走，河岸/深沟可按高度差/区域判断；`splat` 的 B 通道可辅助识别道路。

---

## 9. 加载实现清单与常见坑

### 9.1 建议加载顺序
1. 读 `terrain_meta.json`：高度图/splat/river/roads/landmarks 建地形高度查询与碰撞；
2. 加载 `terrain_preview.glb`（放世界原点）；
3. 逐个加载 6 个资产 glb：按节点名字前缀分类（body/overlay/col/anchor/part/prop/seal），记录每个资产的世界矩阵 `T(place)·C`；对 `COL_*` 只取几何/盒子；对 `ANCHOR_*` 记录世界坐标；
4. 加载 `terrain_grass.glb`（25 块，可全部启用或按分块裁剪/距离 LOD）、`river_water.glb`；
5. 编译 shader（草风摆、水流动/波浪；M_Seal 可发光；其余普通 PBR-lite 顶点色）。

### 9.2 常见坑（务必避免）
- **顶点色是线性色**：不要对 `COLOR_0` 再做 sRGB→linear；贴图按 sRGB 采样。
- **轴换算**：glb 内是 Y-up；正门在 glb 中朝 +Z，转回 Blender 世界朝 -Y；地标 `place` 用 Blender 坐标表。锚点/PART 平移是相对建筑中心的 glTF 坐标，记得做 `C` 变换。
- **`COL_*` 不渲染**：它们没有材质；只做碰撞。
- **`OVERLAY_*`、`PROP_*` 独立显隐**：不要合并进主体 mesh 后无法开关；特别是 `BeaconTower` 的 `PART_Fuel` 与 `OVERLAY_Crystals_Brazier` 同位替换。
- **`M_Seal` 发光**：glb 中 emission 为 0/空，需要引擎按资产设置颜色（§3.2）。
- **草/水动画**：glb 里没有动画；靠 `TEXCOORD_1`/`COLOR_0` 与 §7 公式的 shader；草块/河面对象已位于世界坐标，放在原点即可（不要重复加 place）。
- **草性能**：`terrain_grass.glb` 约 20MB / 23 万三角，可先全加载；`terrain_grass_meta.json` 的 chunk bounds 支持按距离剔除/关闭远处分块；`M_Grass` 需 `doubleSided`。
- **河面 `UV0` 是米/4** 不是 0..1；`UV1` 是数据不是纹理坐标。水是双面细长面，直接放世界原点。
- 不要重新导出/修改 glb 或重命名节点；不要依赖 Blender 工程里的 GN 修改器（只在 `ThreeTowers.blend` 里用于预览/动画渲染）。
- 世界原点与地图：`Terrain_Preview`/草/河在 Blender 场景中位于 (0,0,0)（地图中心），而建筑 glb 是各自归零导出的，需按 §2.4 放置。

---

## 10. 参考：其他文件
- 每个资产导出报告：`export/{beacon_tower,windmill,watermill,windwatch,tidegate,emberhold}_export_report.txt`（含节点数/三角面/坐标/锚点/碰撞/试炼数据）。
- 元数据：`terrain/terrain_meta.json`、`export/terrain_grass_meta.json`、`export/river_water_meta.json`。
- 预览图：`previews/`（总览 `overview_all_landmarks.png`，草 `grass_*.png`，河 `river_*.png`，河流动画 `river_flow_overview.mp4`，各资产 `*_r4_*.png`）。
- 制作/验收细节：`scripts/PROGRESS.md`。
- 设计文档：`../玩法设计/三塔之村_玩法设计.md`、`../故事/三塔之村_故事稿.md`。

---

## 11. S1 风车磨坊内部（`export/scene_windmill.glb`，独立室内场景）

> 新增（2026-12-17）：轮 6 验收 10/10 通过并导出。该文件是**独立室内场景**，与外部 `windmill.glb` 无关；外部 9 个 glb 与 §1–§10 的接口保持不变。
> 权威报告：`export/scene_windmill_export_report.txt`；独立查看副本：`deliver/S1_Windmill/`。

### 11.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/scene_windmill.glb`，1,916,720 B（1.83 MB），glTF 2.0 二进制，Y 轴向上，三角化 |
| 节点 | 99（75 网格 + 24 空物体），名称唯一、无 `.001` 后缀 |
| 网格分类 | 静态主体 `WM_*` 36 / 互动部件 `PART_*` 10 / 道具 `PROP_*` 9 / 覆盖层 `OVERLAY_*` 10 / 碰撞 `COL_*` 10 / 锚点 `ANCHOR_*` 24（空节点） |
| 三角面 | 本体 12,438 + 互动 3,404 + 道具 700 = **16,542** / 20,000；覆盖层 **3,576** / 4,000；碰撞 **396** / 400；总计 **20,514** |
| 材质 | 4：`M_Stone`、`M_Wood`、`M_Accent`、`M_Corrupt`（无 `M_Roof`/`M_Seal`，无贴图依赖） |
| 顶点属性 | 75/75 网格带 `COLOR_0`（线性 RGB）与 `TEXCOORD_0`；全部 `doubleSided=true` |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画；`PART_*` 由程序按轴心驱动 |
| 灯光/相机 | 不导出任何 Blender 灯光/相机；7 个动态光由 `ANCHOR_light_*` 的 extras 描述，由引擎创建 |

- **放置**：内部场景独立文件，直接放在世界原点 `(0,0,0)` 加载，**不要加外部风车磨坊的 place `(-45,25,12)`**。场景原点 = 一层大厅地面中心（Blender z=0）。
- **坐标换算**：与 §2.2 相同，Blender `(x,y,z)` → glTF `(x,z,-y)`；反向 `(x_g,y_g,z_g)` → `(x_b,y_b,z_b) = (x_g,-z_g,y_g)`。本文件无外部 place，节点坐标已是场景局部=世界。
- **入口朝向**：`ANCHOR_entry` 在 Blender `(0,-8,0)` / glTF `(0,0,8)`，玩家面朝 Blender `+Y` = glTF `-Z`；出口触发盒 `ANCHOR_exit_trigger` 在 `(0,-8.9,0)`。
- **材质规则**：`baseColor = COLOR_0.rgb`，roughness 0.9，metallic 0；`M_Stone/M_Wood/M_Accent` 为 OPAQUE；`M_Corrupt` 为 **alphaMode=BLEND**（仅 `OVERLAY_Haze_Floor` 薄雾使用顶点 alpha≈0.28，引擎可逐对象控制不透明度）。`COL_*` 无材质，**不要渲染**。
- **前缀**：`WM_*` 静态主体（36，可见）；`PART_*` 互动部件（10）；`PROP_*` 道具（9，单个 ≤150 三角面，可见）；`OVERLAY_*` 污染覆盖层（10，独立对象，按谜题分组显隐）；`COL_*` 碰撞代理（10，不渲染）；`ANCHOR_*` 锚点（24 空节点）。

### 11.2 空间结构（Blender 世界坐标，米，Z 向上）

- **L1 一层大厅**：圆形大厅 r9，地面 z0（`WM_Floor_L1` 顶面 z0）；南侧入口门 `WM_Entry_Frame`（y≈-10.3..-8.9）；西侧 `-X` 为 5×5 升降井道（中心 x=-8, y=0）；北侧 `+Y` 风轮开口 + `WM_Vane_Portal`（y≈8.7..9.0）；8 扇窄窗分布 L1×3 / L2×3 / Core×2。
- **L2 二层环形回廊**：地板环 r5..11，地面 z7；内圈木栏杆 `WM_Rail_L2`；轨道 r7.5（`PART_Rail`，本层）；压板处开 2.0 凹槽；西侧升降孔 4.4×4.4，中心 (-8, 0)（对应 `PART_Lift` 4×4 平台）。
- **Core 核心层（Boss 房）**：地板 z14（顶面 z14），内半径 12（`WM_Wall_Core` 外径约 13.2，墙高到 z20；顶部主轴/大齿轮/木梁 `WM_Cap_*` 到 z26.25）；中央磨盘 r3 高 0.3（`WM_Millstone_Core`）；4 根石柱 `WM_Pillars_Core`（r=8，z14..20）；北侧门槽/核心门（`PART_Door_Core`，位于 y≈10.95..11.5，x±1.59，z7..11.5）。
- **L2→Core 折返楼梯**：`WM_Stairs` + `WM_Stair_Annex` + `WM_Stair_Rails`，位于北侧 y≈10.8..24.35。并列双跑：西跑 x∈[-3.15,-0.15] 沿 +Y 从 z7 升到 z10.5（y≈13..22），中歇台 z10.5（y≈23.3），东跑 x∈[0.15,3.15] 沿 -Y 从 z10.5 升到 z14（y≈22..13）。每跑 20 级，踏高 0.175、踏深 0.4、宽 3.0，坡度 **23.63°**；楼梯间侧墙/中隔墙 `WM_Stair_Annex`、木护栏 `WM_Stair_Rails`。

### 11.3 可动件 `PART_*`（原点=轴心/运动基准，场景局部坐标）

> 轴换算：Blender X = glTF X；Blender Y = glTF -Z；Blender +Z = glTF +Y。旋转/平移在**节点局部/父空间**操作（节点无旋转，局部轴=场景轴）。

| 节点 | 枢轴 (Blender) | 方式/行程 | 说明 |
|---|---|---|---|
| `PART_VaneWheel` | (0, 7, 3) | 绕 **X** 旋转（glTF X） | 水平风轮，直径 5，8 叶板，原点=轮轴中心；位于北侧风道 |
| `PART_Shaft` | (1.5, 7, 3) | 绕 **X** 旋转（glTF X） | 长 7 传动轴（x=-2..5），与风轮同轴联动 |
| `PART_Gear_A` | (3.84, 7, 3) | 绕 Blender **Y** 轴 = glTF **-Z** 轴旋转 | 直径 3，贴 +X 墙 |
| `PART_Gear_B` | (5.98, 3.25, 3) | 绕 Blender **Y** 轴 = glTF **-Z** 轴旋转 | 直径 4.5 |
| `PART_Gear_C` | (7.33, -0.5, 3) | 绕 Blender **Y** 轴 = glTF **-Z** 轴旋转 | 直径 3 |
| `PART_Lift` | (-8, 0, 0) | 沿 Blender **+Z** = glTF **+Y** 平移 | 4×4 升降平台，原点=平台**顶面中心**；行程 **+7.0 m**（z0→z7）上到 L2 |
| `PART_Rail` | (0, 0, 7) | 通常静态（谜题轨道） | 原点=L2 地面中心；r7.5 弧线 U 形木轨：170°→121.46° 与 98.54°→45°，中间 **3 m 缺口**（角度缺 98.54°..121.46°）；轨顶 z≈7.12 |
| `PART_Crate` | (-7.386, 1.302, 7.12) | 沿 `PART_Rail` 弧线从 170° 移到 45° 压板 | 原点=1.2 m 木箱**底面中心**；起始点 `(7.5·cos170°, 7.5·sin170°, 7.12)`，目标 `(5.303,5.303,7.12)`（45° 处） |
| `PART_Plate` | (5.303, 5.303, 7.0) | 沿 Blender **-Z** = glTF **-Y** 下压 | 2×2 m 压板，原点=**顶面中心**；可下压 **0.10 m** |
| `PART_Door_Core` | (0, 11.25, 7.0) | 沿 Blender **+Z** = glTF **+Y** 上提 | 3.18×0.44×4.5 石质闸门，原点=**底面中心**；上提 **4.5 m** 开放通往核心层的楼梯 |

- **同步碰撞**：`COL_PART_Lift`、`COL_PART_Crate`、`COL_PART_Plate`、`COL_PART_Door_Core` 原点与各自 `PART_*` 一致，必须随 `PART_*` 当前变换同步更新碰撞体（`COL_PART_Door_Core` 初始盒比视觉件略薄：y 11.03..11.47）。
- 风轮/传动轴/齿轮 A,B,C 为同一谜题的联动机构（可按进度同步转动；方向/角速度由引擎定），初始为污染锁定姿态。

### 11.4 覆盖层 `OVERLAY_*`（独立对象，`M_Corrupt`，按谜题分组显隐）

| 分组 | 节点 | 触发/说明 |
|---|---|---|
| 解谜 1 风轮 | `OVERLAY_Roots_Gear_01`、`OVERLAY_Roots_Gear_02`、`OVERLAY_Roots_Gear_03`、`OVERLAY_Roots_Shaft` | 缠绕齿轮 A/B/C 与传动轴；风轮谜题解开后隐藏这 4 个 |
| 升降平台 | `OVERLAY_Roots_Lift` | 缠在升降井导轨；平台上升/修通后隐藏 |
| 二层轨道 | `OVERLAY_Roots_Rail` | 缠在 L2 轨道缺口（x≈-4.4..-0.6, y≈5.6..7.7）；轨道谜题解开后隐藏 |
| Boss 房 | `OVERLAY_Roots_Boss_01`、`OVERLAY_Roots_Boss_02`、`OVERLAY_Roots_Boss_03` | 对应 `ANCHOR_boss_roots_01..03`（r=4, z15.5）的粗大黑紫根须；Boss 阶段后隐藏 |
| 全场薄雾 | `OVERLAY_Haze_Floor` | L1/L2/Core 薄片，M_Corrupt alpha（顶点 alpha≈0.28，alphaMode BLEND）；不透明度由引擎控制/可随时隐藏 |

- 面数明细（合计 3,576）：Haze_Floor 256；Roots_Boss_01..03 各 400；Roots_Lift 400；Roots_Gear_01..03 各 352；Roots_Shaft 352；Roots_Rail 312。
- 默认“被污染”状态：显示全部覆盖层；净化/解谜后按分组隐藏（与外部三建筑的 `OVERLAY_*` 显隐逻辑一致）。

### 11.5 碰撞代理 `COL_*`（10 个，无材质、不渲染）

| 节点 | 三角面 | 范围/说明 |
|---|---:|---|
| `COL_Floor_1` | 12 | L1 地板盒 x±9, y±9, z -0.2..0 |
| `COL_Floor_2` | 64 | L2 八边形环 r5..12，z 6.8..7（暂未挖升降孔，按平台通行逻辑处理） |
| `COL_Floor_Core` | 12 | Core 地板 x±12, y±12, z 13.7..14 |
| `COL_Wall_Outer` | 152 | L1/L2/Core 弧形外墙壳（留南/北门洞），bbox x±12.79, y -14.08..13.94, z0..20 |
| `COL_S1_Stairs` | 96 | 折返楼梯 5 行走面 + 侧墙 + 中隔墙，bbox x±3.45, y10.8..24.5, z6.7..14.1 |
| `COL_Rail_Post` | 12 | 轨道石墩 1 个（x -7.03..-6.67, y 2.92..3.28, z7..7.3） |
| `COL_PART_Lift` | 12 | 随 `PART_Lift` 变换（初始 x -10..-6, y±2, z -0.4..0） |
| `COL_PART_Crate` | 12 | 随 `PART_Crate` 变换（初始 x -7.986..-6.786, y0.702..1.902, z7.12..8.32） |
| `COL_PART_Plate` | 12 | 随 `PART_Plate` 变换（x 4.303..6.303, y 4.303..6.303, z 6.85..7.0） |
| `COL_PART_Door_Core` | 12 | 随 `PART_Door_Core` 变换（x±1.59, y11.03..11.47, z7..11.5） |

- 验收数据：可走面最大坡度 **23.63°**（≤30°）；碰撞面与可见地面最大高差 **0.090 m**（≤0.10 m）；入口→风轮/升降台/木箱轨道/压板/核心门/核心层的 6 条关键路径全部通过，最小通行宽度 2.4 m（Boss 房 20 m）。
- `COL_*` 按逐对象三角网格建静态碰撞（可先提取 AABB，但楼梯/斜坡建议保留三角面）；`COL_PART_*` 需每帧跟随对应 `PART_*`。

### 11.6 锚点 `ANCHOR_*`（24 个空节点；坐标=Blender / glTF）

| 分类 | 节点 | Blender 坐标 | extras |
|---|---|---|---|
| 入口/出口 | `ANCHOR_entry` | (0, -8, 0) | — |
| 入口/出口 | `ANCHOR_exit_trigger` | (0, -8.9, 0) | `size=[2.60, 2.00, 3.20]` |
| 检查点 | `ANCHOR_checkpoint_01` | (0, -5.5, 0) | 一层入口 |
| 检查点 | `ANCHOR_checkpoint_02` | (0, 8.2, 7) | 二层楼梯口 |
| 检查点 | `ANCHOR_checkpoint_03` | (0, 9, 14) | 核心层门内 |
| 触发盒 | `ANCHOR_trigger_vane` | (0, 5, 0) | `size=[2.40, 2.40, 2.40]` 风轮谜题 |
| 触发盒 | `ANCHOR_trigger_lift_top` | (-8, 0, 7) | `size=[4.00, 4.00, 2.40]` 升降台到顶 |
| 触发盒 | `ANCHOR_trigger_plate` | (5.303, 5.303, 7) | `size=[2.00, 2.00, 1.20]` 压板 |
| 触发盒 | `ANCHOR_trigger_door_core` | (0, 9, 7) | `size=[3.20, 2.00, 3.00]` 核心门 |
| 日记 | `ANCHOR_diary_01` | (-4, -5, 0.7) | 一层面粉袋旁 |
| 日记 | `ANCHOR_diary_02` | (1.6, 9.5, 14.7) | 核心层入口 |
| 敌人 | `ANCHOR_enemy_guardian_01` | (0, 0, 14) | Boss 房中心/守护者 |
| Boss 根须 | `ANCHOR_boss_roots_01` | (4, 0, 15.5) | r=4, 0° |
| Boss 根须 | `ANCHOR_boss_roots_02` | (-2, 3.464, 15.5) | r=4, 120° |
| Boss 根须 | `ANCHOR_boss_roots_03` | (-2, -3.464, 15.5) | r=4, 240° |
| 演出相机 | `ANCHOR_cam_boss_intro` | (0, 10.5, 16.5) | Boss 入场 |
| 演出相机 | `ANCHOR_cam_boss_end` | (8, -8, 21) | Boss 结束 |
| 动态光 | `ANCHOR_light_01` | (-7, 4.5, 4.6) | `color=#CFE3F0, intensity=2.0, radius=9.0`（L1 窗光冷白） |
| 动态光 | `ANCHOR_light_02` | (0, 4, 3.8) | `color=#F0A83C, intensity=2.5, radius=8.0`（L1 风轮暖黄） |
| 动态光 | `ANCHOR_light_03` | (-7.5, 5, 11) | `color=#CFE3F0, intensity=1.6, radius=8.0`（L2 窗光） |
| 动态光 | `ANCHOR_light_04` | (7, -5, 11) | `color=#CFE3F0, intensity=1.4, radius=8.0`（L2 窗光） |
| 动态光 | `ANCHOR_light_05` | (0, 0, 22) | `color=#F4E8C8, intensity=3.0, radius=14.0`（Core 顶主光） |
| 动态光 | `ANCHOR_light_06` | (8, 5, 19) | `color=#8FB6D8, intensity=2.0, radius=11.0`（Core 侧冷蓝） |
| 动态光 | `ANCHOR_light_07` | (0, 0, 17) | `color=#6A4C93, intensity=0.8, radius=9.0`（Core 中央紫） |

- 所有锚点为 `PLAIN_AXES` 空节点（Blender 显示 0.5），导出为 glTF 节点；`extras` 保留：`size`（5 个触发盒，[x,y,z] 米）、`color`（#RRGGBB）、`intensity`（0..5）、`radius`（米，7 个灯光锚点）；共 26 个 extras 键。glTF 坐标按 `(x, z, -y)` 换算，如 `ANCHOR_entry` → glTF `(0,0,8)`、`ANCHOR_trigger_lift_top` → glTF `(-8,7,0)`、`ANCHOR_light_05` → glTF `(0,22,0)`。
- `ANCHOR_entry` / `ANCHOR_exit_trigger` 只用于进出本内部场景；进入本场景可由外部 `ANCHOR_Windmill_door_enter`（外部规范 §5.2）触发切场景。

### 11.7 谜题/状态机/玩法挂钩

1. **入口与检查点**：从 `ANCHOR_entry` 开始（面朝 +Y）；`ANCHOR_exit_trigger` 触发离开。检查点依次 `01`(入口) → `02`(二层楼梯口) → `03`(核心层门内)。
2. **谜题 1 · 风轮（L1 北侧）**：`ANCHOR_trigger_vane` 触发；`PART_VaneWheel`/`PART_Shaft` 绕 X 轴旋转、`PART_Gear_A/B/C` 绕 Blender Y（glTF -Z）轴联动旋转表现进度；解开后隐藏 `OVERLAY_Roots_Gear_01..03` 与 `OVERLAY_Roots_Shaft`。
3. **升降平台（L1 西侧井道）**：`PART_Lift` 从 z0 沿 +Z 升 7 m 到 L2（`ANCHOR_trigger_lift_top` 为到顶触发/落点）；到位/净化后隐藏 `OVERLAY_Roots_Lift`。
4. **木箱与压板（L2 环形轨道）**：`PART_Crate` 从 170° 起点沿 `PART_Rail`（r=7.5 弧线，170°→121.46° / 98.54°→45°，3 m 缺口）移动到 45° 压板位置；压板 `PART_Plate` 下压 0.10 m 视为完成，隐藏 `OVERLAY_Roots_Rail`，并开放核心门。
5. **核心门**：`ANCHOR_trigger_door_core` 触发；`PART_Door_Core` 沿 +Z 上提 4.5 m；门后为 `WM_Stairs` 折返楼梯（两跑各 20 级、宽 3.0 m、升 7 m、坡度 23.63°），通到 Core 核心层（z14）。
6. **Boss 房（Core）**：`ANCHOR_enemy_guardian_01` (0,0,14) 为守护者/战斗中心；`ANCHOR_boss_roots_01..03` 为三个根须点（r=4, z15.5），对应 `OVERLAY_Roots_Boss_01..03`；演出相机 `ANCHOR_cam_boss_intro` / `ANCHOR_cam_boss_end`。按设计阶段在战斗完成后隐藏 Boss 根须。
7. **日记**：`ANCHOR_diary_01`（一层 (-4,-5,0.7)）、`ANCHOR_diary_02`（核心层入口 (1.6,9.5,14.7)）。
8. **污染覆盖层总控**：默认显示全部 `OVERLAY_*`（包括 `OVERLAY_Haze_Floor`，可调其材质/顶点 alpha 表现雾浓度）；各谜题完成时隐藏对应分组；建议与外部“污染/净化”状态机一致地用 per-object 显隐。
9. **动态光照**：按 `ANCHOR_light_01..07` 位置/颜色/强度/半径创建点光（7 盏 ≤8 预算）；`color` 为 sRGB 十六进制（引擎转线性），`radius` 为衰减半径（米）；不使用 glb 内任何灯光节点（不存在）。

### 11.8 节点名单（glb 节点名）

- **静态主体 WM_（36）**：`WM_Beams_L2, WM_Cap_Frame, WM_Cap_Windshaft, WM_Core_Curb, WM_DoorFrame_Core, WM_DoorFrame_L2, WM_Entry_Frame, WM_Floor_Core, WM_Floor_L1, WM_Floor_L2, WM_Millstone_Core, WM_Pillars_Core, WM_Posts_L1, WM_Posts_L2, WM_Rail_L2, WM_Shaft_Chains, WM_Shaft_GuideRails, WM_Shaft_Walls, WM_Stair_Annex, WM_Stair_Rails, WM_Stairs, WM_Vane_Portal, WM_Wall_Core, WM_Wall_Core_Cornice, WM_Wall_L1, WM_Wall_L1_Base, WM_Wall_L1_Cornice, WM_Wall_L2, WM_Wall_L2_Base, WM_Wall_L2_Cornice, WM_Win_Frames_L1, WM_Win_Frames_L2, WM_Win_Frames_L3, WM_Win_Panes_L1, WM_Win_Panes_L2, WM_Win_Panes_L3`。
- **互动部件 PART_（10）**：`PART_VaneWheel, PART_Shaft, PART_Gear_A, PART_Gear_B, PART_Gear_C, PART_Lift, PART_Rail, PART_Crate, PART_Plate, PART_Door_Core`。
- **道具 PROP_（9，单个 ≤150 三角面）**：`PROP_WindmillInt_Barrel_01, PROP_WindmillInt_Barrel_02, PROP_WindmillInt_Barrel_03, PROP_WindmillInt_Ladder, PROP_WindmillInt_Millstone, PROP_WindmillInt_Sack_01, PROP_WindmillInt_Sack_02, PROP_WindmillInt_Sack_03, PROP_WindmillInt_Sack_04`。
- **覆盖层 OVERLAY_（10）**：`OVERLAY_Haze_Floor, OVERLAY_Roots_Gear_01, OVERLAY_Roots_Gear_02, OVERLAY_Roots_Gear_03, OVERLAY_Roots_Lift, OVERLAY_Roots_Rail, OVERLAY_Roots_Shaft, OVERLAY_Roots_Boss_01, OVERLAY_Roots_Boss_02, OVERLAY_Roots_Boss_03`。
- **碰撞 COL_（10）**：`COL_Floor_1, COL_Floor_2, COL_Floor_Core, COL_Wall_Outer, COL_S1_Stairs, COL_Rail_Post, COL_PART_Lift, COL_PART_Crate, COL_PART_Plate, COL_PART_Door_Core`。
- **锚点 ANCHOR_（24）**：见 §11.6 表（7 light、4 trigger、1 exit_trigger、3 checkpoint、2 diary、3 boss_roots、2 cam、1 enemy、1 entry）。

> 备注：`ThreeTowers.blend` 内的 `Scene_Windmill` 场景共有 102 个对象 = 上述 99 个 + 3 个预览灯架对象（`PV_Cam`/`PV_Sun_Key`/`PV_Sun_Fill`，位于预览灯架集合），**GLB 只导出 S1 六集合的 99 个对象**，不包含相机/灯光/预览灯架。
> 导出/验收脚本：`scripts/finalize_scene_windmill.py`（幂等：验收→自动修复→保存 .blend→导出 glb→解析校验→真实重导入校验→写报告）；重建脚本：`scripts/build_scene_windmill.py`。

---

## 12. S4 风语哨垒内部（`export/scene_wind_outpost.glb`，独立室内/半露天场景）

> 新增（2026-12-17）：轮 1–6 完成，10/10 验收通过并导出。该文件是**独立场景**，与外部 `windwatch.glb` 无关；外部 9 个 glb 与 §1–§10 接口不变。
> 权威报告：`export/scene_wind_outpost_export_report.txt`；独立查看副本：`deliver/S4_WindOutpost/`（Blender 5.3）。
> 修订（2026-12-17，人形尺度检查）：`WO_Entry_Arch` 拱石原误排在下半圆（z0.6..1.5 堵住门洞）→ 已改为上半圆（spring z=3.0、缺左上一块作残破 + 拱心石），净空约 3.1~3.35m 宽 × 4.0~4.55m 高；重导 GLB 3,058,944 B / 32,344 三角面（55 网格 + 38 空物体），10 项验收全部通过。

### 12.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/scene_wind_outpost.glb`，3,058,944 B（2.92 MB），glTF 2.0 二进制，Y 轴向上，三角化 |
| 节点 | 93（55 网格 + 38 空物体），节点名唯一、无 `.001` 后缀 |
| 网格分类 | 静态主体 `WO_*` 21 / PART_* 8 / PROP_* 8 / OVERLAY_* 6 / COL_* 12 / ANCHOR_* 38（空节点） |
| 三角面 | 本体 24,876 + 互动 3,348 + 道具 892 = **29,116** / 30,000；覆盖层 **2,832** / 4,000；碰撞 **396** / 400；总计 **32,344** |
| 材质 | 4：`M_Stone`、`M_Wood`、`M_Accent`、`M_Corrupt`（无贴图、无骨骼、无内嵌动画） |
| 顶点属性 | 55/55 网格带 `COLOR_0`（线性 RGB）与 `TEXCOORD_0`；全部 `doubleSided=true` |
| 灯光/相机 | 不导出 Blender 灯光/相机；7 个动态光由 `ANCHOR_light_WindOutpost_*` extras 描述 |

- **放置**：独立场景，直接放在世界原点 `(0,0,0)`，**不要加外部风语哨垒的 place `(-110,80,32)`**。场景原点=外院入口地面中心 z=0；内院/走廊/队长厅地面 z=1.5。
- **坐标换算**：Blender `(x,y,z)` → glTF `(x,z,-y)`。入口锚点 `ANCHOR_entry_WindOutpost` 在 Blender `(0,2,0)` / glTF `(0,0,-2)`（= (x, z, -y) 即 (0, 0, -2)），玩家面朝 Blender `+Y` = glTF `-Z`；出口触发 `ANCHOR_exit_trigger_WindOutpost` 在 `(0,-2,0)` / glTF `(0,0,2)`。
- **空间布局**：外院 x[-20,20] y[0,32] z=0（40×32，露天残墙+半塌瞭望塔 r3 h6 @(0,16)）；外院入口残破石拱门 `WO_Entry_Arch`：双墩 x±2.15（内净宽 3.35m、顶 z=3.0）+ 上半圆拱石（内半径 1.58m、缺左上一块）+ 拱心石，净高 4.0..4.55m（x±1.0 处 4.0m），出口 `ANCHOR_exit_trigger_WindOutpost` (0,-2,0) 经拱门可通行；台阶 y32..36 宽8、12级、升1.5m（坡度20.56°）；内院 x[-12,12] y[36,60] z=1.5（三座风铃石台、遮挡柱 @(0,52) 2×2 h6、内门 y=60）；短走廊 y60..66 宽4；队长厅圆心 (0,80) 内半径14 z=1.5（圆台 r4 高0.4 顶 z=1.9、6 根断柱 r10.4、宝珠台）。
- **材质规则**：`baseColor = COLOR_0.rgb`，roughness 0.9，metallic 0；`M_Stone/M_Wood/M_Accent` OPAQUE；`M_Corrupt` **alphaMode=BLEND**（薄雾层 alpha≈0.26）；`COL_*` 无材质、不渲染。
- **命名避让（重要）**：同工程 `Scene_Windmill` 已占用 `ANCHOR_entry` / `ANCHOR_checkpoint_*` / `ANCHOR_light_*` / `ANCHOR_diary_*` / `ANCHOR_cam_*` 等全局名，本场景在**保留引擎前缀**的前提下加 `WindOutpost` 中缀/后缀：`ANCHOR_entry_WindOutpost`、`ANCHOR_exit_trigger_WindOutpost`、`ANCHOR_checkpoint_WindOutpost_01..03`、`ANCHOR_diary_WindOutpost_01..02`、`ANCHOR_cam_WindOutpost_boss_intro/end`、`ANCHOR_light_WindOutpost_01..07`；碰撞 `COL_WindOutpost_Wall_Outer` / `COL_WindOutpost_Stairs`；道具 `PROP_WindOutpost_Barrel_01..03`。其余锚点为规格原名（`ANCHOR_orb`、`ANCHOR_enemy_*`、`ANCHOR_patrol_*`、`ANCHOR_trigger_*`）。

### 12.2 互动部件 `PART_*`（原点=轴心/运动基准）

| 节点 | 原点 (Blender) | 说明/运动 |
|---|---|---|
| `PART_Pedestal_01` / `_02` / `_03` | (-8,46,1.5) / (8,52,1.5) / (0,56,1.5) | 3×3×2.0 石台 + 顶部石拱架高 2.2（拱梁底 world z=5.5）；原点=石台底面中心；静态 |
| `PART_Bell_01` / `_02` / `_03` | (-8,46,5.5) / (8,52,5.5) / (0,56,5.5) | 原点=悬挂点(拱架底)；青铜钟直径0.8 高1.0（body z0..-1.02）+ 舌到 -1.2；命中时绕 **Blender X = glTF X** 轴小幅摆动（建议 ±12..20°）；钟心 world z=5.0 |
| `PART_Gate_Inner` | (0,60,1.5) | 4.0 宽 × 0.34 厚 × 4.5 高石闸门（中央徽记+3竖纹）；原点=底面中心；沿 **Blender +Z = glTF +Y** 上提 4.5m 开门 |
| `PART_OrbPedestal` | (0,80,1.9) | 原点=底面中心(圆台顶面 z=1.9)；石质直径1.2 高1.2，顶部凹陷坑；`ANCHOR_orb (0,80,3.1)` 在坑口中心 |

- 碰撞同步：`COL_PART_Gate_Inner` 原点与 `PART_Gate_Inner` 一致，闸门上移时同步更新/禁用碰撞。

### 12.3 覆盖层 `OVERLAY_*`（独立对象，`M_Corrupt`，按区域/谜题分组）

| 节点 | 说明 |
|---|---|
| `OVERLAY_Haze_Floor_01` / `_02` / `_03` | 外院 / 内院 / 深处+走廊薄雾（顶点 alpha≈0.26，alphaMode=BLEND，可逐对象控制透明度/显隐） |
| `OVERLAY_Roots_Wall` | 外院残墙、瞭望塔、深处圆墙与断柱的黑紫根须（共 26 条管状根须） |
| `OVERLAY_Roots_Gate` | 缠在内门门扇/门框/门楣上的根须；风铃之门解开后隐藏 |
| `OVERLAY_Crystals_Orb` | 宝珠台/圆台周围的紫色晶簇；队长被击败后隐藏 |

### 12.4 锚点 `ANCHOR_*`（38 个空节点；extras 26 键）

- 入口/出口：`ANCHOR_entry_WindOutpost` (0,2,0)；`ANCHOR_exit_trigger_WindOutpost` (0,-2,0) `size=[3.2,1.6,3.0]`。
- 检查点：`ANCHOR_checkpoint_WindOutpost_01` (0,4,0) 外院入口；`_02` (0,40,1.5) 内院；`_03` (0,68,1.5) 队长厅入口。
- 敌人/巡逻：`ANCHOR_enemy_shade_01` (-10,14,0)、`_02` (12,18,0)；`ANCHOR_enemy_knight_01` (-8,24,0)、`_02` (8,26,0)；`ANCHOR_enemy_captain_01` (0,90,1.5)；每组 3 个巡逻点 `ANCHOR_patrol_shade01_01..03`、`ANCHOR_patrol_shade02_01..03`、`ANCHOR_patrol_knight01_01..03`、`ANCHOR_patrol_knight02_01..03`（共 12 个，坐标见报告）。
- 谜题触发：`ANCHOR_trigger_bell_01` (-8,46,5.0)、`_02` (8,52,5.0)、`_03` (0,56,5.0)，各 `size=[1.3,1.3,1.3]`；`ANCHOR_trigger_gate_inner` (0,60,3.75) `size=[4.4,1.2,4.8]`。
- 宝珠/日记/相机：`ANCHOR_orb` (0,80,3.1)；`ANCHOR_diary_WindOutpost_01` (-16,28,0.95) 信使桌旁、`_02` (10,40,1.5) 内院；`ANCHOR_cam_WindOutpost_boss_intro` (0,64.5,3.8) 看向队长、`ANCHOR_cam_WindOutpost_boss_end` (4.5,73.5,4.2) 看向宝珠台（带朝向）。
- 动态光 7 个（≤8，extras: `color`/`intensity`/`radius`）：

| 节点 | Blender 坐标 | color | intensity | radius | 位置 |
|---|---|---|---:|---:|---|
| `ANCHOR_light_WindOutpost_01` | (-12,10,7) | #CFE3F0 | 1.2 | 18 | 外院冷白天光 |
| `ANCHOR_light_WindOutpost_02` | (12,22,7) | #CFE3F0 | 1.0 | 16 | 外院冷白天光 |
| `ANCHOR_light_WindOutpost_03` | (-7.5,45,5.5) | #F0A83C | 2.0 | 10 | 内院风铃暖黄 |
| `ANCHOR_light_WindOutpost_04` | (7.5,50,5.5) | #F0A83C | 2.0 | 10 | 内院风铃暖黄 |
| `ANCHOR_light_WindOutpost_05` | (0,80,14) | #F4E8C8 | 3.5 | 22 | 深处顶部主光 |
| `ANCHOR_light_WindOutpost_06` | (8,78,9) | #8FB6D8 | 1.8 | 15 | 深处侧面冷蓝 |
| `ANCHOR_light_WindOutpost_07` | (0,80,4.6) | #F0A83C | 2.4 | 9 | 宝珠台暖金 |

- glTF 坐标换算：`(x,z,-y)`；例如 `ANCHOR_entry_WindOutpost` → glTF `(0,0,-2)`，`ANCHOR_enemy_captain_01` → glTF `(0,1.5,-90)`，`ANCHOR_light_WindOutpost_05` → glTF `(0,14,0)`。所有锚点带属性的 extras 会导出保留。

### 12.5 碰撞代理 `COL_*`（12 个，无材质、wire 不渲染，396/400 三角面）

- `COL_Floor_Outer` (12)：x±20, y -2.5..32, z -0.2..0
- `COL_Floor_Inner` (12)：x±12, y36..60, z1.3..1.5
- `COL_Floor_Boss` (40)：走廊 x±2 y60..66.4 + 队长厅 10 边形地面 r14（z1.3..1.5，含南顶点 (0,66)）+ 圆台 6 边形碰撞 r4 顶 z1.9（南顶点 (0,76)）
- `COL_WindOutpost_Stairs` (12)：y32..36 宽8 斜坡，z0→1.5（12 面楔体；与可视台阶最大高差 0.095m）
- `COL_WindOutpost_Wall_Outer` (88)：外院四周墙盒（南门洞 x±1.6、北台阶口 x±4；含瞭望塔 r3 六棱柱）+ 碰撞清单中的外院墙
- `COL_Wall_Inner` (96)：内院四周墙盒（南口 x±4、北内门口 x±2）+ 走廊两侧墙
- `COL_Pillar_Bell` (12)：遮挡柱 @(0,52) 2×2×6 (z1.5..7.5)
- `COL_Pedestal_01..03` (各12)：3×3×2.0 石台 (z1.5..3.5)
- `COL_Pillars_Boss` (48)：6 根断柱三棱柱 r0.56 (h3.2..6.0)
- `COL_PART_Gate_Inner` (12)：4.0×0.45×4.5，原点 (0,60,1.5)，随闸门同步

验收：可走面最大坡度 20.56° ≤30°；碰撞/可视地面最大高差 0.095m ≤0.10m；14 条关键路径全部通过（走道最小通行宽度 2.4m，Boss 厅内障碍按 1.2m 校核，圆台跳跃 0.40m≤1.0m）。说明：队长厅断墙视觉为圆环残墙，规格碰撞清单未单列 Boss 墙碰撞（可由引擎边界/高度处理）。

### 12.6 玩法/状态机挂钩

1. **入口/出口**：`ANCHOR_entry_WindOutpost` 出发面朝 +Y；`ANCHOR_exit_trigger_WindOutpost` 离开。检查点 `01`→`02`→`03`。
2. **外院战斗**：4 个杂兵（shade_01/02、knight_01/02）及各自 3 个巡逻点；`ANCHOR_diary_WindOutpost_01` 信使桌旁；NE 角断旗杆/褪色信使旗与木桶箱子。
3. **风铃之门试炼（内院）**：门楣 `WO_Gate_Inner_Feathers` 左→右 1/2/3 枚羽毛浮雕 = 吹响顺序；依次命中 `ANCHOR_trigger_bell_01 → _02 → _03` 有效（错序复位）；`PART_Bell_0x` 命中绕局部 X 轴摆动；`PART_Bell_03` 前方 (0,52) 遮挡柱挡住入口直视，需左右走位；正确后隐藏 `OVERLAY_Roots_Gate`，将 `PART_Gate_Inner` 上提 4.5m 并移除/禁用 `COL_PART_Gate_Inner`；`ANCHOR_trigger_gate_inner` 为门触发。
4. **队长厅**：经走廊进入圆心 (0,80) r14；`ANCHOR_enemy_captain_01` (0,90,1.5) 面朝 -Y；演出相机 intro/end；击败队长后隐藏 `OVERLAY_Crystals_Orb`；`ANCHOR_orb` (0,80,3.1) 宝珠交互/奖励；圆台高0.4 需要跳跃。
5. **覆盖层总控**：默认显示全部 OVERLAY（可调 Haze 透明度）；`OVERLAY_Roots_Gate` 解铃后隐藏，`OVERLAY_Crystals_Orb` 击败队长后隐藏；`OVERLAY_Haze_Floor_*` 可按区域显隐；`OVERLAY_Roots_Wall` 可用于环境净化阶段/始终作为污染底景。
6. **动态光**：按 `ANCHOR_light_WindOutpost_01..07` 的 extras 创建 7 盏点光；glb 不含灯光节点。

### 12.7 节点名单

- **静态主体 WO_（21）**：`WO_Ground_Outer, WO_Floor_Inner, WO_Stairs, WO_Wall_Outer, WO_Entry_Arch, WO_Watchtower, WO_WindVent_Frames, WO_WindVent_Recess, WO_Rubble_Outer, WO_DiaryTable, WO_Wall_Inner, WO_Colonnade_Inner, WO_Gate_Inner_Frame, WO_Gate_Inner_Feathers, WO_Corridor_Walls, WO_WindPattern, WO_Wall_Boss, WO_Boss_Dais, WO_Boss_Pillars, WO_Boss_Rubble, WO_BossFloor_Rings`。
- **互动 PART_（8）**：`PART_Pedestal_01..03, PART_Bell_01..03, PART_Gate_Inner, PART_OrbPedestal`。
- **道具 PROP_（8，单个≤150）**：`PROP_BrokenFlagpole, PROP_FadedBanner, PROP_WindOutpost_Barrel_01..03, PROP_Crate_01..03`。
- **覆盖层 OVERLAY_（6）**：`OVERLAY_Haze_Floor_01..03, OVERLAY_Roots_Wall, OVERLAY_Roots_Gate, OVERLAY_Crystals_Orb`。
- **碰撞 COL_（12）**：`COL_Floor_Outer, COL_Floor_Inner, COL_Floor_Boss, COL_WindOutpost_Stairs, COL_WindOutpost_Wall_Outer, COL_Wall_Inner, COL_Pillar_Bell, COL_Pedestal_01..03, COL_Pillars_Boss, COL_PART_Gate_Inner`。
- **锚点 ANCHOR_（38）**：见 §12.4。

> `ThreeTowers.blend` 的 `Scene_WindOutpost` 场景含 93 个 S4 对象 + 3 个预览灯架对象（`PV_Cam`/`PV_Sun_Key`/`PV_Sun_Fill`，集合 `ScenePreview_Rig_WindOutpost`）；**GLB 仅导出 S4 六集合的 93 个对象**。重建 `scripts/build_scene_windwatch.py`，验收/导出 `scripts/finalize_scene_windwatch.py`（幂等）；预览图 `previews/scene_wind_outpost_r4_*` / `r5_clean_*` / `r5_corrupt_*` / `r2_top`。

---

## 13. S2 水车磨坊内部（`export/scene_watermill.glb`，独立室内场景）

> 新增（2026-12-17）：完整 6 轮流程完成，10/10 验收通过并导出。该文件是**独立室内场景**，与外部 `watermill.glb` 无关；外部 9 个 glb 与 §1–§10 接口不变；不涉及 §11/§12 文件。
> 权威报告：`export/scene_watermill_export_report.txt`；独立查看副本：`deliver/S2_Watermill/`。
> 修订（2026-12-17，人形尺度检查）：北道第二跑楼梯原覆盖中歇台北半部（y8..11 段与中歇台重叠，净高仅 0.07..0.78m）→ 中歇台改为 x21.8..23.8 × y4.6..8.0；北道 y8..11 保持 x23.8→15.8（z10.5→14.0），自中歇台东北角起步；测试路线改为 (22.8,6.1)→(23.25,7.5)→(23.3,9.3,10.87)→(16.0,9.5,14.0)；重导 GLB 1,219,084 B / 12,798 三角面；同步修复 `scene_lib.py` 导出选择（跨场景残留选中对象不再泄漏进 GLB）。

### 13.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/scene_watermill.glb`，1,219,084 B（1.18 MB），glTF 2.0 二进制，Y 轴向上，三角化 |
| 节点 | 106（70 网格 + 36 空物体），节点名唯一、无 `.001` 后缀 |
| 网格分类 | 静态主体 `WI_*` 35 / `PART_WatermillInt_*` 6 / `PROP_WatermillInt_*` 8 / `OVERLAY_WatermillInt_*` 9 / `COL_*` 12 / `ANCHOR_*_Watermill` 36（空节点） |
| 三角面 | 本体 7,764 + 互动 1,468 + 道具 724 = **9,956** / 20,000；覆盖层 **2,470** / 4,000；碰撞 **372** / 400；总计 **12,798** |
| 材质 | 4：`M_Stone`、`M_Wood`、`M_Accent`、`M_Corrupt`（无 `M_Roof`/`M_Seal`，无贴图依赖）；`M_Stone/M_Wood/M_Accent` OPAQUE，`M_Corrupt` alphaMode=BLEND（仅 `OVERLAY_WatermillInt_Haze_Floor` 顶点 alpha≈0.28） |
| 顶点属性 | 70/70 网格带 `COLOR_0`（线性 RGB）与 `TEXCOORD_0`；全部 `doubleSided=true` |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画；`PART_*` 由程序按轴心驱动 |
| 灯光/相机 | 不导出 Blender 灯光/相机；7 个动态光由 `ANCHOR_light_Watermill_*` extras 描述，由引擎创建 |

- **放置**：内部场景独立文件，直接放在世界原点 `(0,0,0)` 加载，**不要加外部水车磨坊的 place `(32,-14,10.5)`**。场景原点 = 一层大厅地面中心（Blender z=0）。
- **坐标换算**：与 §2.2 相同，Blender `(x,y,z)` → glTF `(x,z,-y)`；反向 `(x_g,y_g,z_g)` → `(x_b,y_b,z_b) = (x_g,-z_g,y_g)`。节点局部坐标 = 场景局部 = 世界。
- **入口朝向**：`ANCHOR_entry_Watermill` 在 Blender `(0,-7,0)` / glTF `(0,0,7)`，玩家面朝 Blender `+Y` = glTF `-Z`；出口触发 `ANCHOR_exit_trigger_Watermill` 在 `(0,-7.9,0)` `size=[2.6,1.6,3.2]`。
- **命名避让（重要）**：Blender 对象名在工程内全局唯一，本场景沿用 S4 的“保留引擎前缀 + 场景段”做法：PART `PART_WatermillInt_*`；道具 `PROP_WatermillInt_*`；覆盖层 `OVERLAY_WatermillInt_*`；碰撞 `COL_WatermillInt_*` 与 `COL_PART_WatermillInt_*`；锚点后缀 `_Watermill`：`ANCHOR_entry_Watermill`、`ANCHOR_exit_trigger_Watermill`、`ANCHOR_checkpoint_Watermill_01..03`、`ANCHOR_diary_Watermill_01..02`、`ANCHOR_cam_Watermill_boss_intro/end`、`ANCHOR_light_Watermill_01..07`、`ANCHOR_trigger_trough_block_Watermill` 等。引擎按 `PART_`/`OVERLAY_`/`COL_`/`ANCHOR_` 前缀识别即可。
- **空间布局**：L1 长方形大厅 22×16（x -11..11, y -8..8, z=0, 层高 7），+X 端水轮室 8×8（x 13..21, y -4..4，经 2m 厚墙门洞 y±2.2 相连，回水槽 x 15..19, y -3..3, 底 z=-1.5 深 1.5）；L2 长方形 22×16（z=7, 层高 7），东墙（x 11..12.2）门洞 y 4.4..7.6 后接东侧室外楼梯间（x 12.2..23.8, y 1.2..11.0）：两跑各 20 级宽 3.0、升 7m、坡度 23.63°（南道 y4.6..7.6，x13.8→21.8，z7→10.5；中歇台 x21.8..23.8 × y4.6..8.0，z10.5；北道 y8..11，x23.8→15.8，z10.5→14.0，不再压在中歇台上方；顶平台 x12.2..15.8 × y1.2..11，z14），顶平台 z=14 经 Core 东侧门洞（核心墙 r11..12.2 弧，角度 3°..22°）进 Core；Core 圆形 Boss 房内半径 11（z=14，净高 10，天窗半径 3），中央泥池 r4 低于地面 0.5，四周 4 处浅泥坑 r1.2（14.0..14.025）。

### 13.2 可动件 `PART_*`（原点=轴心/运动基准，场景局部坐标）

> 轴换算：Blender X = glTF X；Blender Y = glTF -Z；Blender +Z = glTF +Y。节点无旋转，局部轴=场景轴。

| 节点 | 枢轴 (Blender) | 方式/行程 | 说明 |
|---|---|---|---|
| `PART_WatermillInt_Wheel` | (17, 0, 3.4) | 绕 **X** 旋转（glTF X） | 水轮，直径 6 宽 2，16 桨板 8 辐条，原点=轮轴中心；位于水轮室；污染时卡住，净化后转动 |
| `PART_WatermillInt_FloatPlatform` | (-8, 0, -6.5) | 沿 Blender **+Z** = glTF **+Y** 平移 | 4×4×0.4 木浮台，原点=**顶面中心**；在水井中随水位从 z-6.5 升到 z=7（L2 -X 侧），行程 **+13.5 m** |
| `PART_WatermillInt_PumpWheel` | (2.0, 2.5, 8.6) | 绕 **X** 旋转（glTF X） | 小水车，直径 2.4 宽 1.0，装在两槽间石水管 (y2.5 z8.6) 上；左槽有水时转动 |
| `PART_WatermillInt_FloatCrate` | (6.5, 2.5, 7.2) | 沿 Blender **+Z** = glTF **+Y** 上升 | 1.5m 木箱，原点=**底面中心**，在右槽 Tank_R 内；右槽满水升到顶面 z 10.2 与高台平齐（行程 **+1.5 m**） |
| `PART_WatermillInt_Switch` | (6.5, 6.0, 10.5) | 沿 Blender **-Z** = glTF **-Y** 下压 | 圆形石盘按钮 r0.5，原点=按钮中心；可下压 **0.10 m**；位于高台 (x 4.5..8.5, y 4.5..7.5, 顶 z 10.2) |
| `PART_WatermillInt_Door_Core` | (11.7, 6.0, 7.0) | 沿 Blender **+Z** = glTF **+Y** 上提 | 3.2(沿Y) × 0.4(沿X) × 4.5(高) 石质闸门，原点=**底面中心**；位于 L2 东墙门洞，上提 **4.5 m**（升到 z 11.54..16.0，上方 L2 顶板已有开口）；门后为东侧楼梯间 |

- **同步碰撞**：`COL_PART_WatermillInt_FloatPlatform`、`COL_PART_WatermillInt_FloatCrate`、`COL_PART_WatermillInt_Door_Core` 原点与各自 PART 一致，必须随 PART 当前变换同步更新碰撞体。

### 13.3 覆盖层 `OVERLAY_*`（独立对象，`M_Corrupt`，按谜题分组显隐）

| 分组 | 节点 | 说明 |
|---|---|---|
| 解谜 1 水槽堵塞 | `OVERLAY_WatermillInt_Sludge_Trough_01`、`_02`（主堵塞 6m, 390 面）、`_03` | 一层水槽三段淤泥（槽内 x -8.5..-5.5 / -1.5..4.5 / 5.5..8.5）；冲开后隐藏 |
| 水轮 / 水井 | `OVERLAY_WatermillInt_Sludge_Wheel`、`OVERLAY_WatermillInt_Sludge_Well` | 水轮下部三分之一陷泥（净化后隐藏）；井底淤泥 z -8..-7.0 |
| 解谜 2 联动水槽 | `OVERLAY_WatermillInt_Sludge_Pipe` | 二层石水管堵塞（x 0.8..3.4）；疏通后隐藏 |
| 核心门 | `OVERLAY_WatermillInt_Roots_Door` | 根须封住二层东墙核心门（门西面 x≈11.4）；开门后隐藏 |
| Boss 房 | `OVERLAY_WatermillInt_Sludge_Boss_Pool` | 中央泥池起伏淤泥（r3.9, z 13.5..14.2）；Boss 战阶段显隐由玩法驱动 |
| 全场薄雾 | `OVERLAY_WatermillInt_Haze_Floor` | L1/L2/Core 薄片（顶点 alpha≈0.28，alphaMode BLEND）；不透明度由引擎控制/可随时隐藏 |

- 默认“被污染”状态：显示全部覆盖层；净化/解谜后按分组隐藏。

### 13.4 碰撞代理 `COL_*`（12 个，无材质、不渲染、线框显示，共 372 三角面）

| 节点 | 三角面 | 范围/说明 |
|---|---:|---|
| `COL_WatermillInt_Floor_1` | 60 | L1 大厅地面 (x -11..11, y -8..8 除水井口 x -11..-5, y -3..3) + 通道 x 11..13, y±2.2 + 水轮室地面 x 13..21, y -4..4 (顶 z=0, 含回水槽口) |
| `COL_WatermillInt_Floor_2` | 12 | L2 整块地面盒 x -11..12.2, y -8..8, 顶 z=7.0（浮台开口不挖，按平台通行逻辑处理） |
| `COL_WatermillInt_Floor_Core` | 12 | Core 地面盒 x -11..11, y -11..11, z 13.5..14.0 |
| `COL_WatermillInt_Wall_Outer` | 108 | L1 四壁 + 水轮室三壁 + 水槽障碍盒（9 盒） |
| `COL_WatermillInt_Stairs` | 84 | 核心门后楼梯：底平台 (x12.2..13.8, y4.4..7.6, 顶 7.0) + 南道斜坡 (x13.8→21.8, y4.6..7.6, z 7.0875→10.5875) + 中歇台 (x21.8..23.8, y4.6..8.0, 顶 10.5)（北道 y8..11 自东北角起步，不再重叠）+ 北道斜坡 (x23.8→15.8, y8..11, z 10.5875→14.0875) + 顶平台 (x12.2..15.8, y1.2..11, 顶 14.0) + 过道 tab (x9.3..12.2, y1.0..3.4, 顶 14.0) |
| `COL_WatermillInt_Tank_L` | 12 | 左槽盒 x -4.5..-0.5, y 0.5..4.5, z 7..9.5 |
| `COL_WatermillInt_Tank_R` | 12 | 右槽盒 x 4.5..8.5, y 0.5..4.5, z 7..10.0 |
| `COL_WatermillInt_HighPlatform` | 12 | 高台盒 x 4.5..8.5, y 4.5..7.5, z 7..10.2 |
| `COL_WatermillInt_Well_Rim` | 36 | 水井口 3 段不可见护栏 (东 x -5.0..-4.7, 北 y 3..3.3, 南 y -3.3..-3; z 0..0.4)，防玩家掉入 |
| `COL_PART_WatermillInt_FloatPlatform` | 12 | 随 `PART_WatermillInt_FloatPlatform` 变换（初始 x -10..-6, y±2, z -6.9..-6.5） |
| `COL_PART_WatermillInt_FloatCrate` | 12 | 随 `PART_WatermillInt_FloatCrate` 变换（初始 x 5.75..7.25, y 1.75..3.25, z 7.25..8.75） |
| `COL_PART_WatermillInt_Door_Core` | 12 | 随 `PART_WatermillInt_Door_Core` 变换（x 11.5..11.9, y 4.4..7.6, z 7.04..11.5） |

- 验收：可走面最大坡度 **23.63°**（≤30°）；碰撞/可视地面最大高差 **0.088 m**（≤0.10 m）；4 条关键路径全部通过（最小通行宽度 2.2 m，Boss 房 20 m）。

### 13.5 锚点 `ANCHOR_*`（36 个空节点；坐标=Blender / glTF）

| 分类 | 节点 | Blender 坐标 | extras |
|---|---|---|---|
| 入口/出口 | `ANCHOR_entry_Watermill` | (0, -7, 0) | — |
| 入口/出口 | `ANCHOR_exit_trigger_Watermill` | (0, -7.9, 0) | `size=[2.60, 1.60, 3.20]` |
| 检查点 | `ANCHOR_checkpoint_Watermill_01` | (0, -5.5, 0) | 一层入口 |
| 检查点 | `ANCHOR_checkpoint_Watermill_02` | (12.6, 6, 7) | 核心门后楼梯底平台 |
| 检查点 | `ANCHOR_checkpoint_Watermill_03` | (8.2, 2.3, 14) | 核心层门内 |
| 触发盒 | `ANCHOR_trigger_trough_block_Watermill` | (1.0, 7.2, 2.0) | `size=[3.00, 1.60, 1.60]` 水槽主堵塞 |
| 触发盒 | `ANCHOR_trigger_lift_top_Watermill` | (-8, 0, 7) | `size=[4.00, 4.00, 2.40]` 浮台到 L2 |
| 触发盒 | `ANCHOR_trigger_switch_Watermill` | (6.5, 6.0, 10.5) | `size=[1.20, 1.20, 1.20]` 开关 |
| 触发盒 | `ANCHOR_trigger_door_core_Watermill` | (9.3, 6.0, 7.0) | `size=[2.00, 3.20, 3.00]` 核心门前 2m |
| 水面锚点 | `ANCHOR_water_in_Watermill` | (-10, 4, 1.8) | 一层进水口（西端水盆） |
| 水面锚点 | `ANCHOR_water_wheel_in_Watermill` | (16.4, 0, 6.2) | 水轮顶部落水点 |
| 水面锚点 | `ANCHOR_water_tank_l_Watermill` | (-2.5, 2.5, 7.2) | 左槽水面基准点（槽内底中心） |
| 水面锚点 | `ANCHOR_water_tank_r_Watermill` | (6.5, 2.5, 7.2) | 右槽水面基准点（槽内底中心） |
| 水面锚点 | `ANCHOR_water_well_Watermill_0..7` | (-8, 0, -8) … (-8, 0, -1) | 井中每米水位（8 个） |
| 日记 | `ANCHOR_diary_Watermill_01` | (-7.5, 5.8, 0.7) | 一层水槽旁 |
| 日记 | `ANCHOR_diary_Watermill_02` | (5.4, 6.9, 10.9) | 二层高台 |
| 敌人 | `ANCHOR_enemy_guardian_Watermill_01` | (0, 0, 14) | Boss 房中心/泥沼怪 |
| Boss 发光点 | `ANCHOR_boss_glow_Watermill_01..03` | (4.8, 0, 15.2) / (-2.4, 4.157, 15.2) / (-2.4, -4.157, 15.2) | r=4.8, z=15.2 |
| 演出相机 | `ANCHOR_cam_Watermill_boss_intro` | (8.0, 3.0, 16.5) | 看向 (0,0,15.2) |
| 演出相机 | `ANCHOR_cam_Watermill_boss_end` | (7.5, -7.5, 20.5) | 看向 (0,0,14.8) |
| 动态光 | `ANCHOR_light_Watermill_01` | (0, -5, 4.2) | `color=#8FB6D8, intensity=1.8, radius=9.0`（L1 入口冷蓝） |
| 动态光 | `ANCHOR_light_Watermill_02` | (15.5, 0, 4.2) | `color=#F0A83C, intensity=2.5, radius=9.0`（L1 水轮室暖黄） |
| 动态光 | `ANCHOR_light_Watermill_03` | (2.0, 2.5, 10.5) | `color=#7FC4C0, intensity=1.8, radius=9.0`（L2 水槽冷青） |
| 动态光 | `ANCHOR_light_Watermill_04` | (6.5, 6.0, 12.4) | `color=#F0A83C, intensity=2.0, radius=8.0`（L2 开关暖黄） |
| 动态光 | `ANCHOR_light_Watermill_05` | (0, 0, 22.6) | `color=#CFE3F0, intensity=3.0, radius=14.0`（Core 天窗冷白） |
| 动态光 | `ANCHOR_light_Watermill_06` | (6.5, 0, 15.2) | `color=#6A4C93, intensity=0.8, radius=9.0`（Core 池边微弱紫） |
| 动态光 | `ANCHOR_light_Watermill_07` | (0, 0, 17.0) | `color=#3FA9A4, intensity=1.6, radius=10.0`（Core Boss 周围偏青） |

- glTF 坐标换算：`(x, z, -y)`；例如 `ANCHOR_entry_Watermill` → glTF `(0,0,7)`，`ANCHOR_trigger_lift_top_Watermill` → glTF `(-8,7,0)`，`ANCHOR_water_well_Watermill_0` → glTF `(-8,-8,0)`。extras 在导出中保留（共 26 项）。

### 13.6 玩法/状态机挂钩

1. **入口/出口**：`ANCHOR_entry_Watermill` (0,-7,0) 出发面朝 +Y；`ANCHOR_exit_trigger_Watermill` 离开。检查点 `01`(一层入口) → `02`(楼梯底平台) → `03`(核心层门内)。
2. **谜题 1 · 水槽堵塞（L1）**：水从 `ANCHOR_water_in_Watermill` (-10,4,1.8) 沿 +Y 侧墙石槽（外 x -10.8..10.8, y 6.45..7.95, 槽内底 z 1.2, 槽口 z 2.0）流向水轮室经顶部木水槽 (x 13..16.2, y=0, z 6.45..6.95) 落到水轮顶 `ANCHOR_water_wheel_in_Watermill` (16.4,0,6.2)；`ANCHOR_trigger_trough_block_Watermill` (1.0,7.2,2.0) 触发；冲开 `OVERLAY_WatermillInt_Sludge_Trough_02`（并隐藏 01/03、`OVERLAY_WatermillInt_Sludge_Wheel`），显隐对应分组。
3. **升降水井（L1 西侧）**：井口 x -11..-5, y -3..3，井底 z -8；引擎按水位（`ANCHOR_water_well_Watermill_0..7`）放置水面并驱动 `PART_WatermillInt_FloatPlatform`（顶面 z -6.5 → 7.0）；到顶隐藏 `OVERLAY_WatermillInt_Sludge_Well`，`ANCHOR_trigger_lift_top_Watermill` (-8,0,7) 为到顶触发/落点。
4. **谜题 2 · 联动水槽（L2）**：左槽 Tank_L (x -4.5..-0.5, y 0.5..4.5, 槽口 z 9.5, 槽内底 7.2) / 右槽 Tank_R (x 4.5..8.5, y 0.5..4.5, 槽口 z 10.0)；石水管 y 2.5 z 8.6 连接两槽（r0.3）；`PART_WatermillInt_PumpWheel` 在管上 x=2.0（左槽有水时绕 X 转，把水推向管道，需先冲开 `OVERLAY_WatermillInt_Sludge_Pipe`）；引擎在 `ANCHOR_water_tank_l/r_Watermill` 处放置水面；右槽满水时 `PART_WatermillInt_FloatCrate` 升到顶面 z 10.2 与高台 (顶 z 10.2) 平齐，玩家跳上高台按下 `PART_WatermillInt_Switch`（`ANCHOR_trigger_switch_Watermill`，下压 0.10m）→ 核心门开。
5. **核心门与楼梯**：`ANCHOR_trigger_door_core_Watermill` (9.3,6,7)；`PART_WatermillInt_Door_Core` 上提 4.5m 并隐藏 `OVERLAY_WatermillInt_Roots_Door`；门后东侧楼梯间底平台 (12.2..13.8, 4.4..7.6, z7) → 南道 x13.8→21.8 (z7→10.5) → 中歇台 (21.8..23.8, 4.6..8.0, z10.5) → 北道 (y8..11) x23.8→15.8 (z10.5→14.0) → 顶平台 (12.2..15.8, 1.2..11, z14) → 过道 tab (9.3..12.2, 1.0..3.4, z14) 经 Core 东侧门洞 (角度 3°..22°) 进 Core。
6. **Boss 房（Core）**：`ANCHOR_enemy_guardian_Watermill_01` (0,0,14) 为守护者（泥沼怪）中心；`ANCHOR_boss_glow_Watermill_01..03` 为淤泥壳发光点；`OVERLAY_WatermillInt_Sludge_Boss_Pool` 为中央泥池淤泥；演出相机 `ANCHOR_cam_Watermill_boss_intro/end`。
7. **日记**：`ANCHOR_diary_Watermill_01` (-7.5,5.8,0.7 水槽旁)、`ANCHOR_diary_Watermill_02` (5.4,6.9,10.9 高台)。
8. **动态光照**：按 `ANCHOR_light_Watermill_01..07` 位置/颜色/强度/半径创建 7 盏点光（≤8 预算）；`color` 为 sRGB 十六进制（引擎转线性），`radius` 为衰减半径（米）；glb 内无灯光节点；水面不在模型里，由引擎按 `ANCHOR_water_*` 放置。

### 13.7 节点名单（glb 节点名）

- **静态主体 WI_（35）**：`WI_Floor_L1, WI_Floor_L2, WI_Wall_L1, WI_Wall_L2, WI_Chamber_Walls, WI_Chamber_Roof, WI_Ceiling_L2, WI_Chamber_Pool, WI_Well_Shaft, WI_Well_Scales, WI_Wheel_Guides, WI_Trough, WI_Trough_Basin, WI_Trough_Supports, WI_Flume, WI_Flume_Rods, WI_Tank_L, WI_Tank_R, WI_Pipe, WI_HighPlatform, WI_SwitchBase, WI_DoorFrame_Core, WI_Stairs, WI_Stair_Annex, WI_Core_Floor, WI_Core_PoolBottom, WI_Core_Rim, WI_Core_Walls, WI_Core_Ceiling, WI_Core_Ribs, WI_Core_Reliefs, WI_Core_MudPits, WI_Entry_Frame, WI_Win_Panes, WI_Win_Frames`。
- **互动部件 PART_（6）**：`PART_WatermillInt_Wheel, PART_WatermillInt_FloatPlatform, PART_WatermillInt_PumpWheel, PART_WatermillInt_FloatCrate, PART_WatermillInt_Switch, PART_WatermillInt_Door_Core`。
- **道具 PROP_（8，单个 ≤150）**：`PROP_WatermillInt_Sack_01..03, PROP_WatermillInt_Barrel_01..03, PROP_WatermillInt_Boat, PROP_WatermillInt_Ladder`。
- **覆盖层 OVERLAY_（9）**：`OVERLAY_WatermillInt_Sludge_Trough_01..03, OVERLAY_WatermillInt_Sludge_Wheel, OVERLAY_WatermillInt_Sludge_Well, OVERLAY_WatermillInt_Sludge_Pipe, OVERLAY_WatermillInt_Roots_Door, OVERLAY_WatermillInt_Sludge_Boss_Pool, OVERLAY_WatermillInt_Haze_Floor`。
- **碰撞 COL_（12）**：`COL_WatermillInt_Floor_1, COL_WatermillInt_Floor_2, COL_WatermillInt_Floor_Core, COL_WatermillInt_Wall_Outer, COL_WatermillInt_Stairs, COL_WatermillInt_Tank_L, COL_WatermillInt_Tank_R, COL_WatermillInt_HighPlatform, COL_WatermillInt_Well_Rim, COL_PART_WatermillInt_FloatPlatform, COL_PART_WatermillInt_FloatCrate, COL_PART_WatermillInt_Door_Core`。
- **锚点 ANCHOR_（36）**：见 §13.5 表（entry、exit_trigger、checkpoint×3、trigger×4、water×12、diary×2、enemy×1、boss_glow×3、cam×2、light×7）。

> 备注：`ThreeTowers.blend` 的 `Scene_Watermill` 场景含 106 个 S2 对象 + 预览灯架（集合 `ScenePreview_Rig_Watermill`：`PV_Cam`/`PV_Sun_Key`/`PV_Sun_Fill`），**GLB 仅导出六集合的 106 个对象**。重建 `scripts/build_scene_watermill.py`，验收/导出 `scripts/finalize_scene_watermill.py`（共用 `scripts/scene_lib.py`，幂等）；预览图 `previews/scene_watermill_r2_top*` / `r4_*` / `r5_clean_*` / `r5_corrupt_*`。

---

## 14. S3 烽火塔内部（`export/scene_beacon.glb`，独立室内场景）

> 新增（2026-12-17）：完整 6 轮流程完成，10/10 验收通过并导出。该文件是**独立室内场景**，与外部 `beacon_tower.glb` 无关；外部 9 个 glb 与 §1–§10 接口不变。
> 修订（2026-12-17，方案 A 塔顶楼梯口 + 塔壁封闭）：塔顶平台保持完整 r10，仅南侧 209°..270° r4.7..8.0 开最小弧形楼梯井口并做收口（石质收边 + 0.9m 矮护栏/端柱 + 270° 薄石门槛条），碰撞与可视一致；塔壁 `WB_Shaft_Walls` 南侧门楣以上通高缝已封闭（仅底层正门洞宽 2.4m × 高 3.0m 敞开，上部封墙 z3.02..35.52；墙顶 35.52 嵌入顶板底 35.5 封缝）；文件 2,090,144 B / 22,274 三角面（19,384 + 2,492 + 398），10 项验收仍全部通过。
> 权威报告：`export/scene_beacon_export_report.txt`；独立查看副本：`deliver/S3_Beacon/`。

### 14.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/scene_beacon.glb`，2,090,144 B（1.99 MB），glTF 2.0 二进制，Y 轴向上，三角化 |
| 节点 | 89（59 网格 + 30 空物体），节点名唯一、无 `.001` 后缀 |
| 网格分类 | 静态主体 `WB_*` 15 / `PART_BeaconInt_*` 18 / `PROP_BeaconInt_*` 6 / `OVERLAY_BeaconInt_*` 11 / `COL_*` 9 / `ANCHOR_*` 30（空节点） |
| 三角面 | 本体 14,768 + 互动 4,172 + 道具 444 = **19,384** / 20,000（余 616）；覆盖层 **2,492** / 4,000（余 1,508）；碰撞 **398** / 400（余 2）；总计 **22,274** |
| 材质 | 4：`M_Stone`、`M_Wood`、`M_Accent`、`M_Corrupt`（无贴图依赖）；`M_Accent`/`M_Corrupt` alphaMode=BLEND（`M_Corrupt` 的顶点 alpha≈0.28 仅用于 `OVERLAY_BeaconInt_Haze_Floor`，`Fog_Shaft` alpha≈0.22） |
| 顶点属性 | 59/59 网格带 `COLOR_0`（线性 RGB）与 `TEXCOORD_0`；全部 `doubleSided=true` |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画；`PART_*` 由程序按轴心驱动 |
| 灯光/相机 | 不导出 Blender 灯光/相机；7 个动态光由 `ANCHOR_light_Beacon_*` extras 描述，由引擎创建 |

- **放置**：独立场景，直接放在世界原点 `(0,0,0)` 加载，**不要加外部烽火塔的 place `(20,115,60)`**。场景原点 = 塔底入口地面中心 z=0。
- **坐标换算**：Blender `(x,y,z)` → glTF `(x,z,-y)`；反向 `(x_g,y_g,z_g)` → `(x_b,y_b,z_b) = (x_g,-z_g,y_g)`。节点局部坐标 = 场景局部 = 世界。
- **入口朝向**：`ANCHOR_entry_Beacon` 在 Blender `(0,-7,0)` / glTF `(0,0,7)`，玩家面朝 Blender `+Y` = glTF `-Z`；出口触发 `ANCHOR_exit_trigger_Beacon` 在 `(0,-7.85,0)` `size=[2.6,1.6,3.2]`。
- **命名避让**：本场景沿用“保留引擎前缀 + 场景段/后缀”：`PART_BeaconInt_*`、`PROP_BeaconInt_*`、`OVERLAY_BeaconInt_*`、`COL_BeaconInt_*` / `COL_PART_BeaconInt_*`、锚点后缀 `_Beacon`（`ANCHOR_entry_Beacon`、`ANCHOR_checkpoint_Beacon_01..04`、`ANCHOR_cam_Beacon_boss_intro/end`、`ANCHOR_light_Beacon_01..07`、`ANCHOR_diary_Beacon_01`、`ANCHOR_enemy_guardian_Beacon_01` 等）。
- **空间布局**：圆柱形竖井 内半径 8 总高 40（z0..40，中央空腔 r4.8；塔壁 r8..9 **z0..35.52 全周封闭**：仅南侧 `-Y` 正门洞 -98.63°..-81.37° 宽 2.4m × 高 3.0m（门框 `WB_Entry_Frame` 在外层），门楣以上 z3.02..35.52 为封墙（r8.008..9.008，两端与主墙重叠 0.9°），墙顶 35.52 嵌入顶板底 35.5 封顶缝；顶板 z=35.5..35.99）；螺旋阶梯宽 3.2（r4.8..8.0）每圈升 9m 共四圈（z0→36）：**可视坡面为 6° 细分光滑螺旋坡面 + 防滑横条（r4.9..7.1，每约 1.4m 一条）+ 外缘护缘（r7.74..8.0，高出坡面 0.08m）**，光滑连续无折面；每圈 3/4 位置（角度 150°..195°）有扇形层平台（r3.2..8，顶面 z=6/15/24），平台中央放火盆；第四圈 z27→32.8 到近端平台（42°..72°），缺口 72°..168°（96° 弧长约 10.7m，下方竖井），远端平台 168°..198°，再升至 z36；塔顶 Boss 平台保持完整圆形 r10（z=36，露天，板厚 0.49）：**仅南侧 209°..270° r4.7..8.0 为最小弧形楼梯井口（净高 2.211m @209° = 板底 z35.5 − 坡面 z33.289；209.1°..269° 上方无遮挡）**，井口内弧 r4.76 @209°..267° 与 209° 径向边设石质收边（高 0.23m）+ 0.9m 矮护栏/立柱，270° 为到达口（薄石门槛条 z35.96..36.03、切向宽 0.18m + 内外端柱 r4.76@267° / r7.92@270°，柱顶 z37.0，敞开可上人）；其余平台面全部保留（中央 r<4.67 圆盘 + 中环 r4.70..7.99 @270°..569° + 外圈 r8.01..10 环形平台边），非大扇形挖空；中央火焰徽记、12 垛口（高 1.1 宽 0.8，r≈9.775）、4 座灯座 r8.4 @45/135/225/315°。

### 14.2 可动件 `PART_BeaconInt_*`（原点=轴心/运动基准）

| 节点 | 枢轴 (Blender) | 说明/运动 |
|---|---|---|
| `PART_BeaconInt_Vine_01..03` | r6.4 @30°, z=3.0 / 12.0 / 21.0 | 3.2(径向)×1.2(沿路)×2.5 高黑紫藤蔓横在楼梯上；原点=底面中心；烧毁后由引擎隐藏并移除 `COL_PART_BeaconInt_Vine_0x` |
| `PART_BeaconInt_Brazier_01..03` | r5.6 @172.5°, z=6.0 / 15.0 / 24.0 | 大铁火盆 直径 1.4 高 1.2 三足；原点=盆底中心；层平台中央 |
| `PART_BeaconInt_Fuel_01..03` | 与火盆同 xy，z +1.2（7.2 / 16.2 / 25.2） | 盆中柴与炭块；点燃时引擎替换为火焰（对应 `ANCHOR_flame_01..03`） |
| `PART_BeaconInt_Brazier_Far` | (-5.592, -0.293, 32.8) | 远端平台火盆（同尺寸）；`ANCHOR_flame_far` (-5.592,-0.293,34.5) 在其上方 0.5m |
| `PART_BeaconInt_WindFlag` | (-6.894, -1.216, 32.8) | 风向旗（木杆+青绿旗），对着缺口；原点=旗杆底中心 |
| `PART_BeaconInt_HayStrip` | (3.322, 5.116, 32.8) | 近端平台干草带 宽 2(切向)×长 4(径向)；原点=中心 |
| `PART_BeaconInt_HayRope` | (2.185, 6.724, 33.8) | 横跨缺口的干草绳 长约 10.5m，离地 1.0m（10 束干草+细绳，无碰撞） |
| `PART_BeaconInt_Bridge_Beam` | 近端起点 (2.189, 6.209, 29.78) | 3.2 宽 × 10.0 长石桥（5 段石梁），沿 **Blender +Z = glTF +Y** 升 3.0m 到 z=32.78（桥面比平台低 2cm）；`COL_PART_BeaconInt_Bridge_Beam` 同步 |
| `PART_BeaconInt_Lamp_01..04` | r8.4 @45/135/225/315°, z=36.0 | 塔顶灯座 石柱+铁罩 高 1.8；原点=底面中心；`ANCHOR_lamp_flame_01..04` (±5.939,±5.939, z=38.1) 在罩口上方 0.3m |

### 14.3 覆盖层 `OVERLAY_BeaconInt_*`（独立对象，`M_Corrupt`，按谜题分组）

| 分组 | 节点 | 说明 |
|---|---|---|
| 沿墙藤蔓 | `OVERLAY_BeaconInt_Vines_Wall_01..04` | 每圈一条沿墙藤蔓 |
| 火盆晶簇 | `OVERLAY_BeaconInt_Crystals_Brazier_01..03`、`OVERLAY_BeaconInt_Crystals_Far` | 封住火盆的黑紫晶簇；点燃后隐藏 |
| 远端平台藤蔓 | `OVERLAY_BeaconInt_Vines_Far` | 缠绕远端平台 |
| 全场薄雾 | `OVERLAY_BeaconInt_Haze_Floor` | 底部/层平台/近远端平台/塔顶薄片（顶点 alpha≈0.28；可调/可隐藏） |
| 竖井雾团 | `OVERLAY_BeaconInt_Fog_Shaft` | 竖井中部 4 团半透明深色雾（alpha≈0.22，BLEND），随火盆点亮渐隐 |

- 默认“被污染”状态：显示全部覆盖层；点燃/解开对应谜题后按分组隐藏。

### 14.4 碰撞代理 `COL_*`（9 个，无材质、不渲染、线框显示，共 398 三角面）

| 节点 | 三角面 | 范围/说明 |
|---|---:|---|
| `COL_BeaconInt_Floor_Entry` | 6 | 塔底地面扁平锥 x±8, y±8, 顶 z=0（含入口门槛，apex z=-0.45） |
| `COL_BeaconInt_Spiral` | 240 | 40 个扇形楔体（34 坡面+6 平面，6 三角/个，顶面+底 apex）：三圈 5×48° 坡道(每段升1.2m)+层平台+3×25° 坡道；第四圈 6×22° 坡道(升5.8m)+3×52° 近/远平台与缺口平面+4×18° 坡道(升3.2m)；近似光滑螺旋坡面，路线处与可视坡面高差 ≤0.076m |
| `COL_BeaconInt_Wall_Inner` | 32 | 4 边形筒 内切半径 8.0..8.4，z0..36（竖井边界） |
| `COL_BeaconInt_Railing` | 40 | 5 边形筒 r4.6..4.9，z -0.1..36（中央空腔护栏，近似） |
| `COL_BeaconInt_Floor_Top` | 50 | 塔顶平台碰撞，顶 z=36，带最小楼梯井口：中央 6 边形 (r≈5.2) + 2 环扇（270°..420°、420°..569°，r4.5..10）+ 西南悬挑台两段（209°..240°、240°..270°，r8..10）；不含 209°..270° r4.7..8.0 的楼梯井口（与可视几何一致） |
| `COL_PART_BeaconInt_Vine_01..03` | 各 8 | 随对应藤蔓原点/旋转的三棱柱挡块（底宽 3.2 厚 1.2 高 2.5）；烧毁后移除 |
| `COL_PART_BeaconInt_Bridge_Beam` | 6 | 随桥变换，平顶四棱锥 10.0(x)×3.2(y)×0.62(深)（初始 z 29.78） |

- 验收：可走面最大坡度 **28.34°**（≤30°）；碰撞/可视地面最大高差 **0.077 m**（≤0.10 m，最大处 270° 门槛条：碰撞 z=35.953 / 可视 z=36.030）；5 条关键路径全部通过（最长 193.4 m、最大坡度 19.3°、最小通行宽度 2.0 m，Boss 房 20 m）；12 个关键锚点有碰撞支撑；塔顶井口净高自检 209° 处 **2.211 m**（≥2.0 m），井口段 209.1°..269° 上方无遮挡。

### 14.5 锚点 `ANCHOR_*`（30 个空节点；坐标为 Blender 场景局部）

- 入口/出口：`ANCHOR_entry_Beacon` (0,-7,0)；`ANCHOR_exit_trigger_Beacon` (0,-7.85,0) `size=[2.6,1.6,3.2]`。
- 检查点：`ANCHOR_checkpoint_Beacon_01` (0,-5.5,0) 入口；`_02` (-6.2,2.26,15.0) 二层平台；`_03` (4.24,5.06,32.8) 第四圈近端平台；`_04` (0.8,-5.5,36) 塔顶入口前（井口内侧平台）。
- 触发盒：`ANCHOR_trigger_brazier_01..03` (r5.6@156° = (-5.116,2.278), z=6/15/24) `size=[1.5,1.5,2.0]`；`ANCHOR_trigger_hay` (3.322,5.116,32.8) `size=[2.4,2.6,1.2]`；`ANCHOR_trigger_far` (r6.2@168° = (-6.064,1.289), z=32.8) `size=[1.5,1.5,1.5]`。
- 火焰锚点：`ANCHOR_flame_01..03` (-5.552,0.731, 7.7/16.7/25.7)；`ANCHOR_flame_far` (-5.592,-0.293,34.5)；`ANCHOR_lamp_flame_01..04` (±5.939,±5.939, z=38.1)。
- 敌人/相机/日记：`ANCHOR_enemy_guardian_Beacon_01` (0,0,36)；`ANCHOR_cam_Beacon_boss_intro` (0,-8.6,39.2) 看向 (0,0,37.4)；`ANCHOR_cam_Beacon_boss_end` (7.2,-7.2,39.5) 看向塔外 (24,-24,30)；`ANCHOR_diary_Beacon_01` (-6.575,-0.575,6.0) 第一圈平台。
- 动态光 7 个（≤8，extras `color`/`intensity`/`radius`，glb 内无灯光节点）：

| 节点 | Blender 坐标 | color | intensity | radius | 位置 |
|---|---|---|---:|---:|---|
| `ANCHOR_light_Beacon_01` | (0,-3.5,4.0) | #8FB6D8 | 1.4 | 9 | 第一圈入口冷蓝微弱 |
| `ANCHOR_light_Beacon_02` | (6.06,3.5,13.0) | #CFE3F0 | 1.6 | 10 | 第二圈窗光冷白 |
| `ANCHOR_light_Beacon_03` | (-3.5,6.06,22.0) | #F0D8A8 | 1.8 | 10 | 第三圈窗光偏暖 |
| `ANCHOR_light_Beacon_04` | (3.98,6.12,34.6) | #D9742B | 2.2 | 8 | 第四圈近端壁画暖橙 |
| `ANCHOR_light_Beacon_05` | (-3.2,5.54,35.5) | #CFE3F0 | 2.0 | 9 | 缺口上空冷白 |
| `ANCHOR_light_Beacon_06` | (0,0,41.5) | #F4E8C8 | 3.0 | 14 | 塔顶主光 |
| `ANCHOR_light_Beacon_07` | (0,0,38.2) | #6A4C93 | 1.0 | 10 | 塔顶 Boss 周围偏紫 |

### 14.6 玩法/状态机挂钩

1. **入口/出口**：`ANCHOR_entry_Beacon` (0,-7,0) 出发面朝 +Y；`ANCHOR_exit_trigger_Beacon` 离开；检查点 `01`→`02`→`03`→`04`。
2. **一至三圈谜题**：每圈楼梯由 `PART_Vine_0x` 挡路，层平台火盆 `PART_Brazier_0x`（`ANCHOR_trigger_brazier_0x` 站位）点燃后隐藏对应藤蔓并移除其碰撞体（`COL_PART_BeaconInt_Vine_0x`）；`PART_Fuel_0x` 在点燃时替换为火焰，引擎可在 `ANCHOR_flame_0x` 加暖黄光/粒子；对应隐藏 `OVERLAY_..._Crystals_Brazier_0x`（可同时隐藏 `OVERLAY_..._Vines_Wall_0x`）。
3. **第四圈风加火**：近端平台 `PART_HayStrip`（`ANCHOR_trigger_hay`）点燃 → 火焰沿 `PART_HayRope` 从近端蔓延到远端 → 命中/点燃远端火盆 `PART_Brazier_Far`（`ANCHOR_trigger_far`，`ANCHOR_flame_far` 加光）→ 隐藏 `OVERLAY_..._Crystals_Far` / `Vines_Far` → `PART_Bridge_Beam` 从 z=29.78 沿 +Z 升 3.0m 到 32.78（碰撞体 `COL_PART_BeaconInt_Bridge_Beam` 同步；桥面比平台低 2cm 不影响行走）→ 过桥沿剩余阶梯上塔顶；壁画 `WB_Mural`（近端平台墙面）+ `PART_WindFlag` 为风向提示。
4. **塔顶 Boss**：`ANCHOR_enemy_guardian_Beacon_01` (0,0,36) 灰烬守卫；4 灯座 `PART_Lamp_01..04`（`ANCHOR_lamp_flame_01..04`）；演出相机 `ANCHOR_cam_Beacon_boss_intro/end`；完成后可隐藏 `OVERLAY_..._Fog_Shaft` / `Vines_Far` 等。
5. **动态光**：按 `ANCHOR_light_Beacon_01..07` extras 创建 7 盏点光；`OVERLAY_Haze_Floor`/`Fog_Shaft` 的顶点 alpha 可由引擎材质控制。

### 14.7 节点名单

- **静态主体 WB_（15）**：`WB_Floor_Entry, WB_Spiral_Ramp, WB_Landings, WB_Stair_Rail, WB_Shaft_Walls, WB_Entry_Frame, WB_Shaft_Bands, WB_Window_Panes, WB_Window_Frames, WB_Landing_Corbels, WB_Mural, WB_Top_Floor, WB_Top_Parapet, WB_Top_Merlons, WB_Top_Emblem`。
- **互动 PART_（18）**：`PART_BeaconInt_Vine_01..03, PART_BeaconInt_Brazier_01..03, PART_BeaconInt_Fuel_01..03, PART_BeaconInt_Brazier_Far, PART_BeaconInt_WindFlag, PART_BeaconInt_HayStrip, PART_BeaconInt_HayRope, PART_BeaconInt_Bridge_Beam, PART_BeaconInt_Lamp_01..04`。
- **道具 PROP_（6，单个 ≤150）**：`PROP_BeaconInt_Barrel_01..03, PROP_BeaconInt_Ladder_Broken, PROP_BeaconInt_HayBundle_01..02`。
- **覆盖层 OVERLAY_（11）**：`OVERLAY_BeaconInt_Vines_Wall_01..04, OVERLAY_BeaconInt_Crystals_Brazier_01..03, OVERLAY_BeaconInt_Crystals_Far, OVERLAY_BeaconInt_Vines_Far, OVERLAY_BeaconInt_Haze_Floor, OVERLAY_BeaconInt_Fog_Shaft`。
- **碰撞 COL_（9）**：`COL_BeaconInt_Floor_Entry, COL_BeaconInt_Spiral, COL_BeaconInt_Wall_Inner, COL_BeaconInt_Railing, COL_BeaconInt_Floor_Top, COL_PART_BeaconInt_Vine_01..03, COL_PART_BeaconInt_Bridge_Beam`。
- **锚点 ANCHOR_（30）**：见 §14.5（entry/exit、checkpoint×4、trigger×5、flame×4、lamp_flame×4、enemy×1、cam×2、diary×1、light×7）。

> `ThreeTowers.blend` 的 `Scene_Beacon` 场景含 89 个 S3 对象 + 3 个预览灯架对象（集合 `ScenePreview_Rig_Beacon`），**GLB 仅导出 S3 六集合的 89 个对象**。重建 `scripts/build_scene_beacon.py`，验收/导出 `scripts/finalize_scene_beacon.py`（共用 `scripts/scene_lib.py`，幂等）。

---

## 15. S5 潮闸堡内部（`export/scene_tide_fort.glb`，独立室内/半露天场景）

> 新增（2026-12-17）：完整 6 轮流程完成，10/10 验收通过并导出。该文件是**独立场景**，与外部 `tidegate.glb` 无关；外部 9 个 glb 与 §1–§10 接口不变。
> 权威报告：`export/scene_tide_fort_export_report.txt`；独立查看副本：`deliver/S5_TideFort/`。

### 15.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/scene_tide_fort.glb`，1,058,632 B（1.01 MB），glTF 2.0 二进制，Y 轴向上，三角化 |
| 节点 | 89（44 网格 + 45 空物体），节点名唯一、无 `.001` 后缀 |
| 网格分类 | 静态主体 `TF_*` 17 / `PART_TideFortInt_*` 6 / `PROP_TideFortInt_*` 4 / `OVERLAY_TideFortInt_*` 7 / `COL_*` 10 / `ANCHOR_*_TideFort` 45（空节点） |
| 三角面 | 本体 8,044 + 互动 992 + 道具 336 = **9,372** / 30,000；覆盖层 **1,366** / 4,000；碰撞 **360** / 400；总计 **11,098** |
| 材质 | 4：`M_Stone`、`M_Wood`、`M_Accent`、`M_Corrupt`（无贴图依赖）；`M_Corrupt` alphaMode=BLEND（`OVERLAY_..._Haze_Floor_*` alpha≈0.28，`DarkWater_Pool` alpha≈0.55） |
| 顶点属性 | 44/44 网格带 `COLOR_0`（线性 RGB）与 `TEXCOORD_0`；全部 `doubleSided=true` |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画；`PART_*` 由程序按轴心驱动 |
| 灯光/相机 | 不导出 Blender 灯光/相机；7 个动态光由 `ANCHOR_light_TideFort_*` extras 描述 |

- **放置**：独立场景，放在世界原点 `(0,0,0)`，**不要加外部潮闸堡的 place `(78,-98,6)`**。场景原点 = 外院入口地面中心 z=0。
- **入口朝向**：`ANCHOR_entry_TideFort` (0,2,0) / glTF (0,0,-2)，面朝 +Y / glTF -Z；`ANCHOR_exit_trigger_TideFort` (0,-1.1,0) `size=[2.6,1.6,3.2]`。
- **命名避让**：`TF_*`；`PART_TideFortInt_*`、`PROP_TideFortInt_*`、`OVERLAY_TideFortInt_*`、`COL_TideFortInt_*` / `COL_PART_TideFortInt_*`；锚点带 `_TideFort` 段/后缀（`ANCHOR_enemy_shade_TideFort_01..02`、`ANCHOR_patrol_shade01_TideFort_01..03`、`ANCHOR_orb_TideFort`、`ANCHOR_water_ditch_TideFort_0..4` 等）。
- **空间布局**：外院 x[-20,20] y[0,30] z=0（中央下沉水池 x[-12,12] y[8,26] 池底 z=-0.8，周围石岸道，池中 4 半沉石墩 (-6,13)/(6,15)/(-5.5,20.5)/(6,22) 顶 z≈0.05）→ 台阶 y30..34 宽 8（6 级升 0.9m，坡度 12.7°；可视=缓坡+防滑路缘）→ 内院 x[-12,12] y[34,62] z=0.9（深沟 x[-12,12] y[44,52] 宽 8 深 4.0 沟底 z=-3.1；南北石岸）→ 内门 y=62（宽 4 高 4.5 石闸门，+Z 4.5m）→ 短走廊 y62..68 宽 ~4.8 → 深处圆形水厅 圆心 (0,82) 内半径 14 z=0.9（中央下沉小水盆 r2.5 深 0.4 盆底 z=0.5，4 条放射水槽在 45/135/225/315°，6 根断柱 r10.4，中央圆台/宝珠台）。
- **水位规则（引擎）**：水位 0..4 格，相对内院地面 z=0.9 的高度 -2.2/-1.2/-0.2/+0.8/+1.8 m → 水面 z = **-1.3 / -0.3 / 0.7 / 1.7 / 2.7**（`ANCHOR_water_ditch_TideFort_0..4`）；2 格时 `PART_Bridge` 升到 z=0.90 与内院地面齐平可通行；≥3 格桥头被淹。外院池水面锚点 `ANCHOR_water_pool_TideFort_01` (0,17,-0.3)。水面不在模型里。

### 15.2 可动件 `PART_TideFortInt_*`

| 节点 | 原点 (Blender) | 说明/运动 |
|---|---|---|
| `PART_TideFortInt_Bridge` | (0, 48, -2.42) | 2.4(x)×7.96(y)×0.3 木板浮桥 + 4 浮筒，原点=桥面中心(顶面)；初始沉在沟底 z=-2.42；沿 **+Z (glTF +Y)** 升 **3.32m** 到 z=0.90；`COL_PART_TideFortInt_Bridge` 同步 |
| `PART_TideFortInt_Valve_Fill` | (-9.58, 43.1, 2.05) | 注水阀转轮 直径 1.2，轮面 YZ，**绕 X 轴旋转**；阀屋石质 1.6×1.6×1.8 在 (x -11.4..-9.8, y 42.3..43.9) |
| `PART_TideFortInt_Valve_Drain` | (9.58, 52.9, 2.05) | 排水阀转轮 直径 1.2，绕 X 轴旋转；阀屋 (x 9.8..11.4, y 52.1..53.7) |
| `PART_TideFortInt_Gauge` | (2.5, 53.0, 0.9) | 水位刻度柱 0.5×0.5×4.5，5 条刻度线（自下而上，第 2 条金色高亮 = 正确水位 2 格）；原点=底面中心 |
| `PART_TideFortInt_Gate_Inner` | (0, 62, 0.9) | 4.0(x)×0.5(y)×4.5(z) 石闸门（内门）；原点=底面中心；沿 **+Z** 上提 4.5m；`COL_PART_TideFortInt_Gate_Inner` 同步 |
| `PART_TideFortInt_OrbPedestal` | (0, 82, 0.5) | 石质宝珠台 直径 1.2 高 1.2 顶部凹坑，位于盆底 z=0.5 中心；`ANCHOR_orb_TideFort` (0,82,2.0) 在坑口上方 |

### 15.3 覆盖层 `OVERLAY_TideFortInt_*`（独立对象，`M_Corrupt`）

| 节点 | 说明 |
|---|---|
| `OVERLAY_TideFortInt_Haze_Floor_01` / `_02` / `_03` | 外院 / 内院 / 走廊+深处 薄雾片（alpha≈0.28，BLEND；可逐对象控制） |
| `OVERLAY_TideFortInt_DarkWater_Pool` | 外院水池发黑死水（半透明黑水面片，alpha≈0.55；引擎可替换/隐藏） |
| `OVERLAY_TideFortInt_Sludge_Ditch` | 深沟淤泥+枯草（沟底 z≈-2.88..-3.09） |
| `OVERLAY_TideFortInt_Roots_Wall` | 沿外院/内院/走廊/水厅墙面的黑紫根须 |
| `OVERLAY_TideFortInt_Crystals_Orb` | 宝珠台/水盆周围紫色晶簇，队长被击败后隐藏 |

### 15.4 碰撞代理 `COL_*`（10 个，无材质、不渲染、线框显示，共 360 三角面）

| 节点 | 三角面 | 范围/说明 |
|---|---:|---|
| `COL_TideFortInt_Floor_Outer` | 24 | 外院前沿地面 y0..8 x±20 + 入口门槛 x±1.6 y -1.3..0，z -0.2..0 |
| `COL_TideFortInt_Bank_Outer` | 36 | 外院水池周围岸道：西 (x -20..-12, y8..26)、东 (x12..20, y8..26)、北 (y26..30, x±20)，顶 z=0 |
| `COL_TideFortInt_Floor_Inner` | 24 | 内院南岸 (y34..44) + 北岸 (y52..62) 地面，x±12，顶 z=0.9 |
| `COL_TideFortInt_Ditch_Wall` | 24 | 深沟南北壁盒（y43.7..44 与 y52..52.3，z -3.1..0.9） |
| `COL_TideFortInt_Floor_Boss` | 60 | 走廊地面 (x±2.4, y62..68，含 y66..70 衔接盒) + 水厅 12 边形地面 r14，顶 z=0.9 |
| `COL_TideFortInt_Stairs` | 12 | 台阶坡面 y30..34 x±4，z 0→0.9（楔形坡） |
| `COL_TideFortInt_Wall_Outer` | 72 | 外院四周墙盒 6 个（南门 x±1.6、北台阶口 x±4） |
| `COL_TideFortInt_Pillars_Boss` | 72 | 水厅 6 根断柱盒 (r10.4 @0/60/120/180/240/300°，1.1×1.1) |
| `COL_PART_TideFortInt_Bridge` | 12 | 随桥变换，2.4×7.96×0.62 盒（初始 z -3.04..-2.42） |
| `COL_PART_TideFortInt_Gate_Inner` | 12 | 随内门变换，x±1.95, y 61.75..62.25, z 3.24..5.4 |

- 说明：外院水池与深沟为不可走危险区（无地面碰撞，由引擎按水位/落水逻辑处理）；水厅中央水盆/水槽在碰撞上按平地 z=0.9 处理（路径绕开盆体）。
- 验收：可走面最大坡度 **12.68°**；碰撞/可视地面最大高差 **0.040 m**；4 条关键路径全部通过（最大坡度 12.7°，最小通行宽度 2.40 m，水厅 28 m）；6 个关键锚点有碰撞支撑。

### 15.5 锚点 `ANCHOR_*`（45 个空节点；坐标为 Blender 场景局部）

- 入口/出口：`ANCHOR_entry_TideFort` (0,2,0)；`ANCHOR_exit_trigger_TideFort` (0,-1.1,0) `size=[2.6,1.6,3.2]`。
- 检查点：`01` (0,4,0) 外院入口；`02` (0,38,0.9) 内院南岸；`03` (0,70,0.9) 深处水厅入口。
- 敌人：`ANCHOR_enemy_shade_TideFort_01` (-6,14,0)、`_02` (6,20,0)（水池中）；`ANCHOR_enemy_knight_TideFort_01` (-14,18,0)、`_02` (14,22,0)（岸道）；`ANCHOR_enemy_captain_TideFort_01` (0,92,0.9) 面朝 -Y。
- 巡逻（各 3 点）：`ANCHOR_patrol_shade01_TideFort_01..03` (-7,12,0)/(-6,17,0)/(-2,19,0)；`shade02` (6,17,0)/(7,22,0)/(2,21,0)；`knight01` (-16,10,0)/(-16,19,0)/(-16,27,0)；`knight02` (16,10,0)/(16,22,0)/(16,27,0)。
- 谜题触发：`ANCHOR_trigger_valve_fill_TideFort` (-9.58,43.1,2.05)、`ANCHOR_trigger_valve_drain_TideFort` (9.58,52.9,2.05)（各 `size=[1.4,1.4,1.4]`）；`ANCHOR_trigger_gauge_TideFort` (2.5,53,2.9) `size=[1.2,1.2,1.2]`；`ANCHOR_trigger_bridge_TideFort` (0,48,1.0) `size=[2.4,7.6,1.2]`；`ANCHOR_trigger_gate_inner_TideFort` (0,62,2.9) `size=[4.4,1.2,4.8]`。
- 水面：`ANCHOR_water_pool_TideFort_01` (0,17,-0.3)；`ANCHOR_water_ditch_TideFort_0..4` (0,48, **-1.3 / -0.3 / 0.7 / 1.7 / 2.7**)。
- 宝珠/日记/相机：`ANCHOR_orb_TideFort` (0,82,2.0)；`ANCHOR_diary_TideFort_01` (-16,28,0.95)、`_02` (10,38,1.6)；`ANCHOR_cam_TideFort_boss_intro` (0,66.5,3.6) 看向 (0,90,2.2)；`ANCHOR_cam_TideFort_boss_end` (4.5,74.5,4.0) 看向 (0,82,2.0)。
- 动态光 7 个：

| 节点 | Blender 坐标 | color | intensity | radius | 位置 |
|---|---|---|---:|---:|---|
| `ANCHOR_light_TideFort_01` | (0,3,6.5) | #CFE3F0 | 1.4 | 12 | 外院入口冷白 |
| `ANCHOR_light_TideFort_02` | (0,17,6.0) | #7FC4C0 | 2.4 | 16 | 外院水池反光冷青 |
| `ANCHOR_light_TideFort_03` | (3.6,52.4,6.0) | #F0A83C | 2.4 | 10 | 内院刻度柱暖金 |
| `ANCHOR_light_TideFort_04` | (0,48,5.0) | #8FB6D8 | 1.8 | 12 | 深沟冷蓝 |
| `ANCHOR_light_TideFort_05` | (0,82,13.5) | #F4E8C8 | 3.2 | 20 | 深处顶部主光 |
| `ANCHOR_light_TideFort_06` | (0,82,2.6) | #3B7FC4 | 1.6 | 7 | 水盆冷蓝 |
| `ANCHOR_light_TideFort_07` | (0,82,4.6) | #F0A83C | 2.2 | 10 | 宝珠台暖金 |

### 15.6 玩法/状态机挂钩

1. **入口/出口**：`ANCHOR_entry_TideFort` (0,2,0) 出发面朝 +Y；`ANCHOR_exit_trigger_TideFort` 离开；检查点 `01`→`02`→`03`。
2. **外院战斗**：蚀影 `shade_01/02` 于水池 (-6,14)/(6,20)（从水中浮出，z=0 为水面基准），空甲骑士 `knight_01/02` 于岸道 (-14,18)/(14,22)；巡逻点见上；`diary_01` 在 (-16,28,0.95)。
3. **内院试炼（闸门与浮桥）**：命中 `ANCHOR_trigger_valve_fill_TideFort` 水位 +1、`ANCHOR_trigger_valve_drain_TideFort` 水位 -1，clamp 0..4；按 §15.1 水位表放置沟内水面（`ANCHOR_water_ditch_TideFort_0..4`）；水位=2 时 `PART_Bridge` 从 z=-2.42 沿 +Z 升 3.32m 到 z=0.90 与地面齐平（`COL_PART_TideFortInt_Bridge` 同步），可经桥面通过深沟；≥3 格桥头被淹（引擎判定落水/重置）；`PART_Gauge` 刻度柱第 2 条金线 = 正确水位；`ANCHOR_trigger_gauge_TideFort` 触发点。
4. **内门与深处**：`PART_Gate_Inner` (0,62,0.9) 上提 4.5m（`ANCHOR_trigger_gate_inner_TideFort`，`COL_PART_TideFortInt_Gate_Inner` 同步/禁用）；走廊 y62..68 → 水之圆厅 (0,82) r14。
5. **Boss**：`ANCHOR_enemy_captain_TideFort_01` (0,92,0.9) 治水官；`ANCHOR_orb_TideFort` (0,82,2.0) 宝珠；击败后隐藏 `OVERLAY_..._Crystals_Orb`；演出相机 `ANCHOR_cam_TideFort_boss_intro/end`。
6. **日记**：`ANCHOR_diary_TideFort_01` (-16,28,0.95)、`_02` (10,38,1.6)。
7. **动态光**：按 `ANCHOR_light_TideFort_01..07` extras 创建 7 盏点光；`OVERLAY_DarkWater_Pool` 可由引擎在 `ANCHOR_water_pool_TideFort_01` 用真实水面替换。

### 15.7 节点名单

- **静态主体 TF_（17）**：`TF_Outer_Ground, TF_Outer_Rim, TF_Piers, TF_Outer_Walls, TF_Entry_Arch, TF_Outer_Decor, TF_Stairs, TF_Inner_Ground, TF_Inner_Walls, TF_Bridgeheads, TF_Valve_Houses, TF_Ditch_Scales, TF_Corridor, TF_Boss_Floor, TF_Boss_Walls, TF_Boss_Pillars, TF_NetRack`。
- **互动 PART_（6）**：`PART_TideFortInt_Bridge, PART_TideFortInt_Valve_Fill, PART_TideFortInt_Valve_Drain, PART_TideFortInt_Gauge, PART_TideFortInt_Gate_Inner, PART_TideFortInt_OrbPedestal`。
- **道具 PROP_（4，单个 ≤150）**：`PROP_TideFortInt_Barrel_01..03, PROP_TideFortInt_Crate_01`。
- **覆盖层 OVERLAY_（7）**：`OVERLAY_TideFortInt_Haze_Floor_01..03, OVERLAY_TideFortInt_DarkWater_Pool, OVERLAY_TideFortInt_Sludge_Ditch, OVERLAY_TideFortInt_Roots_Wall, OVERLAY_TideFortInt_Crystals_Orb`。
- **碰撞 COL_（10）**：`COL_TideFortInt_Floor_Outer, COL_TideFortInt_Bank_Outer, COL_TideFortInt_Floor_Inner, COL_TideFortInt_Ditch_Wall, COL_TideFortInt_Floor_Boss, COL_TideFortInt_Stairs, COL_TideFortInt_Wall_Outer, COL_TideFortInt_Pillars_Boss, COL_PART_TideFortInt_Bridge, COL_PART_TideFortInt_Gate_Inner`。
- **锚点 ANCHOR_（45）**：见 §15.5。

> `ThreeTowers.blend` 的 `Scene_TideFort` 场景含 89 个 S5 对象 + 3 个预览灯架对象（集合 `ScenePreview_Rig_TideFort`），**GLB 仅导出 S5 六集合的 89 个对象**。重建 `scripts/build_scene_tidefort.py`，验收/导出 `scripts/finalize_scene_tidefort.py`（共用 `scripts/scene_lib.py`，幂等）。

---

## 16. S6 余烬岗内部（`export/scene_cinder_ridge.glb`，独立室内/半露天场景）

> 新增（2026-12-17）：完整 6 轮流程完成，10/10 验收通过并导出。该文件是**独立场景**，与外部 `emberhold.glb` 无关；外部 9 个 glb 与 §1–§10 接口不变。
> 权威报告：`export/scene_cinder_ridge_export_report.txt`；独立查看副本：`deliver/S6_CinderRidge/`。
> 修订（2026-12-17，人形尺度检查）：内院圆形地面（r12 z2.9..3.2，圆心 (0,44)）原圆边南沿 y=32 盖住台阶顶部 2m（y32..34 净高 0.07..0.31m）→ 地面与碰撞改为圆盘在南侧 x±4.9、y<34 开台阶缺口（弦切主片 236.44°..303.56° + 两侧翼三角片），台阶（x±4，y30..34，z2.0→3.2）在 y=34 与内院地面齐平相接；重导 GLB 1,309,020 B / 13,688 三角面（本体 8,812 + 互动 1,812 + 道具 1,240 = 11,864；覆盖层 1,456；碰撞 368），10/10 通过。

### 16.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/scene_cinder_ridge.glb`，1,309,020 B（1.24 MB），glTF 2.0 二进制，Y 轴向上，三角化 |
| 节点 | 95（51 网格 + 44 空物体），节点名唯一、无 `.001` 后缀 |
| 网格分类 | 静态主体 `CR_*` 13 / `PART_CinderRidgeInt_*` 7 / `PROP_CinderRidgeInt_*` 10 / `OVERLAY_CinderRidgeInt_*` 10 / `COL_*` 11 / `ANCHOR_*` 44（空节点） |
| 三角面 | 本体 8,812 + 互动 1,812 + 道具 1,240 = **11,864** / 30,000；覆盖层 **1,456** / 4,000；碰撞 **368** / 400；总计 **13,688** |
| 材质 | 4：`M_Stone`、`M_Wood`、`M_Accent`、`M_Corrupt`（无贴图依赖）；`M_Corrupt` alphaMode=BLEND（仅 `OVERLAY_..._Haze_Floor_*` alpha≈0.28） |
| 顶点属性 | 51/51 网格带 `COLOR_0`（线性 RGB）与 `TEXCOORD_0`；全部 `doubleSided=true` |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画；`PART_*` 由程序按轴心驱动 |
| 灯光/相机 | 不导出 Blender 灯光/相机；7 个动态光由 `ANCHOR_light_CinderRidge_*` extras 描述 |

- **放置**：独立场景，放在世界原点 `(0,0,0)`，**不要加外部余烬岗的 place `(55,95,36)`**。场景原点 = 外院入口地面中心 z=0。
- **入口朝向**：`ANCHOR_entry_CinderRidge` (0,2,0) / glTF (0,0,-2)，面朝 +Y；`ANCHOR_exit_trigger_CinderRidge` (0,-1.1,0) `size=[2.6,1.6,3.2]`。
- **命名避让**：`CR_*`；`PART_CinderRidgeInt_*`、`PROP_CinderRidgeInt_*`、`OVERLAY_CinderRidgeInt_*`、`COL_CinderRidgeInt_*` / `COL_PART_CinderRidgeInt_*`；锚点带 `_CinderRidge` 段/后缀（`ANCHOR_trigger_brazier_CinderRidge_01..04`、`ANCHOR_flame_CinderRidge_01..04`、`ANCHOR_orb_CinderRidge` 等）。
- **空间布局**：外院三层台地 x[-20,20] y[0,30]：T1 y0..9 z=0；缓坡1 y9..11 宽 6（x±3）升 1m；T2 y11..19 z=1；缓坡2 y19..21 宽 6 升 1m；T3 y21..30 z=2（台地外侧为岩壁/悬崖，岩壁高 4.6..6.6）→ 台阶 y30..34 宽 8（8 级升 1.2m，坡度 16.7°，可视=缓坡+防滑路缘）→ 内院圆形 圆心 (0,44) 半径 12 z=3.2（南侧 x±4.9、y<34 开台阶缺口，台阶在 y=34 与地面齐平相接；北侧岩壁+门洞+壁画；地面有火焰纹镶嵌）→ 岩洞走廊 y56..65 宽 4.1（x±2.05，带顶）→ 深处队长厅 圆心 (0,78) 内半径 13 z=3.2（中央圆台 r4 高 0.4 顶 3.6、宝珠台、5 根焦黑石柱 r9.6 @0/72/144/216/288°、地面 6 道暗红裂缝、露天残墙）。

### 16.2 可动件 `PART_CinderRidgeInt_*`

| 节点 | 原点 (Blender) | 说明/运动 |
|---|---|---|
| `PART_CinderRidgeInt_Brazier_01..04` | (0,36) / (8,44) / (-8,44) / (0,52)，z=3.2 | 内院火盆圈 r8：大铁火盆 直径 1.4 高 1.2 三足，原点=盆底中心；按 1→2→3→4（先近后远）点燃 |
| `PART_CinderRidgeInt_Mural` | (0, 55.68, 5.5) | 北岩壁浮雕壁画 宽 6 高 3（面板 y 55.60..55.74，法线朝 -Y）：4 团火焰由左到右由小到大 + 下方 1/2/3/4 圆点；原点=壁画中心 |
| `PART_CinderRidgeInt_Gate_Inner` | (0, 56, 3.2) | 4.0(x)×0.5(y)×4.5(z) 岩石闸门（x±1.95）；原点=底面中心；沿 **+Z (glTF +Y)** 上提 4.5m；`COL_PART_CinderRidgeInt_Gate_Inner` 同步 |
| `PART_CinderRidgeInt_OrbPedestal` | (0, 78, 3.6) | 石质宝珠台 直径 1.2 高 1.2 顶部凹坑，位于中央圆台顶面中心；`ANCHOR_orb_CinderRidge` (0,78,4.8) 在台顶 |

### 16.3 覆盖层 `OVERLAY_CinderRidgeInt_*`（独立对象，`M_Corrupt`）

| 节点 | 说明 |
|---|---|
| `OVERLAY_CinderRidgeInt_Haze_Floor_01` / `_02` / `_03` | 外院（三层台地各一片）/ 内院 / 走廊+队长厅 薄雾片（alpha≈0.28，BLEND） |
| `OVERLAY_CinderRidgeInt_Ash_Brazier_01..04` | 四只火盆里的黑色灰烬堆；点燃后隐藏 |
| `OVERLAY_CinderRidgeInt_Roots_Wall` | 沿岩壁/廊壁/队长厅墙面的黑紫根须 |
| `OVERLAY_CinderRidgeInt_Crystals_Orb` | 宝珠台/圆台周围紫色晶簇，队长被击败后隐藏 |
| `OVERLAY_CinderRidgeInt_Roots_Gate` | 石门下部与走廊口的根须，火盆试炼完成/石门升起后隐藏 |

### 16.4 碰撞代理 `COL_*`（11 个，无材质、不渲染、线框显示，共 368 三角面）

| 节点 | 三角面 | 范围/说明 |
|---|---:|---|
| `COL_CinderRidgeInt_Floor_Outer_01` | 24 | T1 地面盒 x±20, y0..9, z -0.2..0 + 入口门槛 x±1.6 y -1.3..0 |
| `COL_CinderRidgeInt_Floor_Outer_02` | 12 | T2 地面盒 x±20, y11..19, z 0.8..1.0 |
| `COL_CinderRidgeInt_Floor_Outer_03` | 12 | T3 地面盒 x±20, y21..30, z 1.8..2.0 |
| `COL_CinderRidgeInt_Slope_01` | 12 | 缓坡1 x±3, y9..11, 顶面 z0→1（楔形坡，坡度 26.57°） |
| `COL_CinderRidgeInt_Slope_02` | 12 | 缓坡2 x±3, y19..21, 顶面 z1→2（楔形坡） |
| `COL_CinderRidgeInt_Cliff_Edge` | 24 | 外院外侧悬崖边缘护栏盒（x -20.5..-20 与 20..20.5，y0..30，z0..1.6） |
| `COL_CinderRidgeInt_Floor_Inner` | 68 | 内院 12 边形地面（圆心 0,44，顶 z=3.2；南侧 x±4.9、y<34 台阶缺口：11 边形弦切主片 40 面 + 两侧翼三角各 8 面 = 56 面）+ 台阶坡面 x±4, y30..34, z2→3.2（12 面） |
| `COL_CinderRidgeInt_Floor_Boss` | 60 | 走廊地面 x±2.4, y55..66.5 + 队长厅 12 边形地面 r13（圆心 0,78），顶 z=3.2 |
| `COL_CinderRidgeInt_Wall_Outer` | 72 | 外围岩壁/墙盒 6 个（南门 x±1.6、北台阶口 x±4） |
| `COL_CinderRidgeInt_Pillars_Boss` | 60 | 队长厅 5 根焦黑石柱盒 (r9.6 @0/72/144/216/288°，1.1×1.1，z 3.2..8.2) |
| `COL_PART_CinderRidgeInt_Gate_Inner` | 12 | 随石门变换，x±1.95, y 55.75..56.25, z 3.24..7.7 |

- 说明：台地间缓坡与台阶为坡面；台地落差边缘（y9..11、y19..21 的 |x|>3 段）为悬崖不可走（无碰撞）；内院南侧 x±4.9、y<34 缺口与台阶/内院地面在 y=34、z=3.2 齐平相接（碰撞与可视一致）；队长厅中央圆台 r4 高 0.4 在碰撞上按平地 z=3.2 处理（路线绕行 r≥5.4），引擎可按需补 0.4 台阶碰撞。
- 验收：可走面最大坡度 **26.57°**；碰撞/可视地面最大高差 **0.047 m**；4 条关键路径全部通过（最大坡度 26.6°，最小通行宽度 2.40 m，队长厅 26 m）；7 个关键锚点有碰撞支撑。

### 16.5 锚点 `ANCHOR_*`（44 个空节点；坐标为 Blender 场景局部）

- 入口/出口：`ANCHOR_entry_CinderRidge` (0,2,0)；`ANCHOR_exit_trigger_CinderRidge` (0,-1.1,0) `size=[2.6,1.6,3.2]`。
- 检查点：`01` (0,4,0) 外院入口；`02` (0,38,3.2) 内院；`03` (0,66,3.2) 走廊尽头队长厅入口。
- 敌人：`ANCHOR_enemy_shade_CinderRidge_01` (-10,14,1.0)、`_02` (10,16,1.0)（第二层台地）；`ANCHOR_enemy_knight_CinderRidge_01` (-8,26,2.0)、`_02` (8,28,2.0)（第三层台地）；`ANCHOR_enemy_captain_CinderRidge_01` (0,88,3.2) 面朝 -Y。
- 巡逻（各 3 点）：`shade01` (-12,13,1)/(-10,16,1)/(-6,15,1)；`shade02` (6,13,1)/(10,16,1)/(8,18,1)；`knight01` (-12,24,2)/(-8,27,2)/(-4,28,2)；`knight02` (4,23,2)/(8,28,2)/(12,26,2)（节点前缀 `ANCHOR_patrol_<组>_CinderRidge_01..03`）。
- 试炼触发：`ANCHOR_trigger_brazier_CinderRidge_01..04` (0,36)/(8,44)/(-8,44)/(0,52)，z=4.9（盆口中心），各 `size=[1.5,1.5,1.5]`；`ANCHOR_flame_CinderRidge_01..04` 同坐标（火焰/暖光点）；`ANCHOR_trigger_mural_CinderRidge` (0,53,3.2) `size=[2.0,2.0,2.0]`；`ANCHOR_trigger_gate_inner_CinderRidge` (0,56,5.45) `size=[4.4,1.2,4.8]`。
- 宝珠/日记/相机：`ANCHOR_orb_CinderRidge` (0,78,4.8)；`ANCHOR_diary_CinderRidge_01` (14,8,0.95)、`_02` (10,40,3.9)；`ANCHOR_cam_CinderRidge_boss_intro` (0,62.5,6.0) 看向 (0,86,4.6)；`ANCHOR_cam_CinderRidge_boss_end` (-4.2,70.5,5.6) 看向 (0,78,4.4)。
- 动态光 7 个：

| 节点 | Blender 坐标 | color | intensity | radius | 位置 |
|---|---|---|---:|---:|---|
| `ANCHOR_light_CinderRidge_01` | (0,4,6.0) | #CFE3F0 | 1.4 | 12 | 外院入口冷白 |
| `ANCHOR_light_CinderRidge_02` | (0,24,6.5) | #C98A50 | 1.8 | 14 | 第三台地微弱暖橙 |
| `ANCHOR_light_CinderRidge_03` | (0,52.5,6.4) | #D9742B | 2.4 | 10 | 内院壁画暖橙 |
| `ANCHOR_light_CinderRidge_04` | (0,44,7.2) | #CFE3F0 | 1.6 | 10 | 内院中央冷白 |
| `ANCHOR_light_CinderRidge_05` | (0,78,13.0) | #F4E8C8 | 3.2 | 20 | 队长厅顶部主光 |
| `ANCHOR_light_CinderRidge_06` | (0,78,4.2) | #B8683C | 1.6 | 9 | 地面裂缝暗红 |
| `ANCHOR_light_CinderRidge_07` | (0,78,5.8) | #F0A83C | 2.2 | 10 | 宝珠台暖金 |

### 16.6 玩法/状态机挂钩

1. **入口/出口**：`ANCHOR_entry_CinderRidge` (0,2,0) 出发面朝 +Y；`ANCHOR_exit_trigger_CinderRidge` 离开；检查点 `01`→`02`→`03`。
2. **外院战斗**：蚀影 `shade_01/02` 第二层台地 (-10,14)/(10,16)（z=1），空甲骑士 `knight_01/02` 第三层台地 (-8,26)/(8,28)（z=2）；台下 8 只焦黑火盆道具 `PROP_CinderRidgeInt_BrazierDead_01..08` 作“这是火盆”的视觉参考；`diary_01` (14,8,0.95)。
3. **内院试炼（传信火盆）**：按 1→2→3→4（先近后远：近南侧 01→02，远北侧 03→04）依次命中 `ANCHOR_trigger_brazier_CinderRidge_01..04`；顺序错则复位全部；每次命中隐藏对应 `OVERLAY_..._Ash_Brazier_0x` 并在 `ANCHOR_flame_CinderRidge_0x` 加暖黄光/火焰；全部正确后隐藏 `OVERLAY_CinderRidgeInt_Roots_Gate` 并将 `PART_Gate_Inner` 上提 4.5m（`COL_PART_CinderRidgeInt_Gate_Inner` 同步/禁用）；壁画 `PART_Mural` 提示顺序（4 火焰由小到大 + 1/2/3/4 圆点），`ANCHOR_trigger_mural_CinderRidge` (0,53,3.2) 为壁画前站位。
4. **深处 Boss**：岩洞走廊 → 队长厅 (0,78) r13；`ANCHOR_enemy_captain_CinderRidge_01` (0,88,3.2) 空甲守夜长；中央圆台需跳 0.4m 上；`ANCHOR_orb_CinderRidge` (0,78,4.8) 宝珠台；击败后隐藏 `OVERLAY_..._Crystals_Orb`；演出相机 `ANCHOR_cam_CinderRidge_boss_intro/end`。
5. **日记/动态光**：`diary_CinderRidge_01/02`；按 `ANCHOR_light_CinderRidge_01..07` extras 创建 7 盏点光。

### 16.7 节点名单

- **静态主体 CR_（13）**：`CR_Outer_Terraces, CR_Outer_Cliffs, CR_Entry_Arch, CR_Outer_Decor, CR_Stairs, CR_Inner_Ground, CR_Inner_Walls, CR_Corridor_Floor, CR_Boss_Floor, CR_Boss_Dais, CR_Boss_Walls, CR_Boss_Pillars, CR_Inner_Rune`。
- **互动 PART_（7）**：`PART_CinderRidgeInt_Brazier_01..04, PART_CinderRidgeInt_Mural, PART_CinderRidgeInt_Gate_Inner, PART_CinderRidgeInt_OrbPedestal`。
- **道具 PROP_（10，单个 ≤150）**：`PROP_CinderRidgeInt_BrazierDead_01..08, PROP_CinderRidgeInt_CharredStakes_01, PROP_CinderRidgeInt_BrokenShieldRack_01`。
- **覆盖层 OVERLAY_（10）**：`OVERLAY_CinderRidgeInt_Haze_Floor_01..03, OVERLAY_CinderRidgeInt_Ash_Brazier_01..04, OVERLAY_CinderRidgeInt_Roots_Wall, OVERLAY_CinderRidgeInt_Crystals_Orb, OVERLAY_CinderRidgeInt_Roots_Gate`。
- **碰撞 COL_（11）**：`COL_CinderRidgeInt_Floor_Outer_01..03, COL_CinderRidgeInt_Slope_01..02, COL_CinderRidgeInt_Cliff_Edge, COL_CinderRidgeInt_Floor_Inner, COL_CinderRidgeInt_Floor_Boss, COL_CinderRidgeInt_Wall_Outer, COL_CinderRidgeInt_Pillars_Boss, COL_PART_CinderRidgeInt_Gate_Inner`。
- **锚点 ANCHOR_（44）**：见 §16.5。

> `ThreeTowers.blend` 的 `Scene_CinderRidge` 场景含 95 个 S6 对象 + 3 个预览灯架对象（集合 `ScenePreview_Rig_CinderRidge`），**GLB 仅导出 S6 六集合的 95 个对象**。重建 `scripts/build_scene_cinderridge.py`，验收/导出 `scripts/finalize_scene_cinderridge.py`（共用 `scripts/scene_lib.py`，幂等）。

---

## 17. 敌人 · 阶段 A 静态网格（`export/Knight.glb`，空甲骑士 Knight · 杂兵）

> 新增（2026-12-18）：`敌人与Boss建模需求.md` §2.2 的样板资产，阶段 A 只做静态网格 + 顶点色 + 锚点 + 碰撞；阶段 B 蒙皮动画已交付（对应 `export/<EnemyID>_anim.glb`，见 §26）。权威报告：`export/Knight_export_report.txt`；预览：`previews/Knight_r1_*.png`；独立查看副本：`deliver/Enemy_Knight/Enemy_Knight.blend`（单场景，模型在原点，含查看灯架 `ViewRig_Knight`；主工程 `ThreeTowers.blend` 仍在 `Scene` 的 (0,-16,10)）。

### 17.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/Knight.glb`，423,548 B，glTF 2.0 二进制，Y 向上，米，三角化 |
| 节点 | 11（8 网格 + 3 空物体），名称唯一、无 `.001` |
| 分类 | 静态主体 `Knight_*` 5 / 可动 `PART_*` 2 / 碰撞 `COL_*` 1 / 锚点 `ANCHOR_*` 3 |
| 三角面 | 静态 3,266 + PART 884 = **4,150**（需求预算 3,000–5,000）+ 碰撞 32（不计入） |
| 材质 | 2：`M_Accent`（铁/钢/青铜，OPAQUE）、`M_Corrupt`（甲缝内空/黯蚀锈迹，glb alphaMode=BLEND 但顶点 alpha=1 实际不透明）；`COLOR_0` 线性顶点色，无贴图，doubleSided |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画（阶段 A）；`PART_*` 由程序按轴心驱动 |
| 尺寸 | 高 1.847 m（≈1.85，略高于 Nexo 1.701 m）；肩宽 0.822 m（≈0.80）；盾 0.78×0.52×0.10 m；剑全长 0.99 m |

- **放置**：独立 glb，原点=地面中心；正面朝 Blender -Y（glb 中朝 +Z）；缩放 1；直接放到对应场景的 `ANCHOR_enemy_knight_*` / `ANCHOR_patrol_knight*`（风语哨垒 `ANCHOR_enemy_knight_01/02` (-8,24,0)/(8,26,0)；潮闸堡 `ANCHOR_enemy_knight_TideFort_01/02` (-14,18,0)/(14,22,0)；余烬岗 `ANCHOR_enemy_knight_CinderRidge_01/02` (-8,26,2)/(8,28,2)）。角色右手（-X）持剑、左手（+X）持盾。
- **节点名单**：静态 `Knight_Helmet, Knight_Cuirass, Knight_Pauldrons, Knight_Gauntlets, Knight_Greaves`；可动 `PART_Sword, PART_Shield`；碰撞 `COL_Knight`；锚点 `ANCHOR_sword_tip, ANCHOR_shield, ANCHOR_weak`。

### 17.2 可动件 `PART_*`（原点=枢轴，相对地面中心 Blender 坐标）

| 节点 | 枢轴 | 说明/建议 |
|---|---|---|
| `PART_Sword` | (-0.425, -0.235, 0.885)（右手握点） | 剑身局部 -Z 斜向下/前/外；待机剑尖约 (-0.486, -0.345, 0.054)。绕握点旋转；`Attack_Slash` 时把剑尖扫过 `ANCHOR_sword_tip` |
| `PART_Shield` | (0.375, -0.200, 1.115)（左前臂臂轴中点） | 盾心在 (0.315, -0.375, 1.100)，盾面朝 -Y 略偏 +X/上。风破盾时绕前臂轴（肘→腕方向）旋转表现被吹偏 |

### 17.3 锚点 / 碰撞

- 锚点（相对地面中心；glb 中 `translation=(x, z, -y)`）：`ANCHOR_sword_tip (-0.080, -0.920, 1.050)` 劈砍命中点；`ANCHOR_shield (0.328, -0.471, 1.152)` 盾心（挡正面水火判定）；`ANCHOR_weak (0.000, 0.245, 1.220)` 背部弱点（空节点，PLAIN_AXES 0.5）。
- 碰撞：`COL_Knight`（八边棱柱，内切圆 r=0.5、宽/深 1.00 m、高 1.90 m，z 0..1.90；32 三角面，无材质，不渲染）。

### 17.4 玩法挂钩

- 杂兵：HP4；`PART_Shield` 在正面 = 挡水火（用 `ANCHOR_shield` 做正面判定）；风破盾 → 盾偏转（绕臂轴旋转）+ 硬直 1.5 s；`PART_Sword` 劈砍（前摇 0.8 s）命中点用 `ANCHOR_sword_tip`；背部受击/弱点参考 `ANCHOR_weak`。
- 三变体（风信使徽记 / 水水锈 / 火烧红）可用顶点色或额外小件由程序/后续资产区分；本 glb 为通用空甲骑士。
- 阶段 B 动画片段见 `敌人动画设计.md` §2.2（Idle/Move/Attack_Slash/Hurt/Death）；**阶段 A 静态 glb** 不含皮肤与动画，**阶段 B 蒙皮 glb** `export/<EnemyID>_anim.glb` 已交付（见 §26）。

---

## 18. 敌人 · 阶段 A 静态网格（`export/CaptainMessenger.glb`，空甲信使长 · 风 · 堡垒 Boss）

> 新增（2026-12-18）：`敌人与Boss建模需求.md` §3 的三位队长共用铠甲底座的第一个（风 · 信使长）；阶段 A 只做静态网格 + 顶点色 + 覆盖层 + 锚点 + 碰撞；阶段 B 蒙皮动画已交付（对应 `export/<EnemyID>_anim.glb`，见 §26）。权威报告：`export/CaptainMessenger_export_report.txt`；预览：`previews/CaptainMessenger_r1_*.png`；独立查看副本：`deliver/Enemy_CaptainMessenger/Enemy_CaptainMessenger.blend`（单场景、模型在原点、含背面补光；主工程在 `Scene` (3.2,-16,10)）。

### 18.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/CaptainMessenger.glb`，483,644 B，glTF 2.0 二进制，Y 向上，米，三角化 |
| 节点 | 13（10 网格 + 3 空物体），名称唯一、无 `.001` |
| 分类 | 静态主体 `CaptainMessenger_*` 5 / 可动 `PART_*` 2 / 覆盖层 `OVERLAY_*` 2 / 碰撞 `COL_*` 1 / 锚点 `ANCHOR_*` 3 |
| 三角面 | 静态 3,684 + PART 624 = **4,308**（需求预算 4,000–6,000）+ 覆盖层 400（预算 900）+ 碰撞 32（不计入）= 4,740 |
| 材质 | 2：`M_Accent`（铁/钢/青铜/布料/青绿珐琅）、`M_Corrupt`（甲缝内空 + 黯蚀痕迹覆盖层，glb alphaMode=BLEND 但顶点 alpha=1 实际不透明）；`COLOR_0` 线性顶点色，无贴图，doubleSided |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画（阶段 A）；`PART_*` 由程序按轴心驱动 |
| 尺寸 | 高 2.093 m（≈2.10，比 Knight 1.85 m 高大一圈）；肩宽 0.938 m（≈0.94）；信使长剑 1.13 m；残破披风高 1.38 m（下摆 z≈0.29..0.43 锯齿撕裂） |

- **放置**：独立 glb，原点=地面中心；正面朝 Blender -Y（glb 中朝 +Z）；缩放 1；角色右手（-X）持信使长剑、左手（+X）下垂。队长厅站位：风语哨垒内部 `ANCHOR_enemy_captain_01` (0,90,1.5)（§12）；潮闸堡 `ANCHOR_enemy_captain_TideFort_01` (0,92,0.9)（§15）；余烬岗 `ANCHOR_enemy_captain_CinderRidge_01` (0,88,3.2)（§16）。
- **节点名单**：静态 `CaptainMessenger_Helmet, _Cuirass, _Pauldrons, _Gauntlets, _Greaves`；可动 `PART_Weapon, PART_Cape`；覆盖层 `OVERLAY_Corruption_Armor, OVERLAY_Corruption_Cape`；碰撞 `COL_CaptainMessenger`；锚点 `ANCHOR_weak, ANCHOR_fx_skill, ANCHOR_drop_orb`。
- **命名说明**：主工程 `ThreeTowers.blend` 中锚点对象名为 `ANCHOR_weak_CaptainMessenger` / `ANCHOR_fx_skill_CaptainMessenger` / `ANCHOR_drop_orb_CaptainMessenger`（避免与 Knight 的 `ANCHOR_weak` 全局重名）；导出 glb 时临时改回规范名，glb 内为 `ANCHOR_weak` / `ANCHOR_fx_skill` / `ANCHOR_drop_orb`。

### 18.2 可动件与覆盖层

| 节点 | 类型 | 原点/说明 |
|---|---|---|
| `PART_Weapon` | 可动 · 信使长剑（276 面） | 原点=右握点 (-0.480, -0.295, 1.000)；局部 -Z 为剑身方向（斜向下/前/外），待机剑尖接近地面；前摇/冲刺可绕握点旋转或整体平移 |
| `PART_Cape` | 可动 · 残破披风（348 面） | 原点=肩背挂点 (0.000, 0.185, 1.660)（披风上沿中心）；整条披风绕肩线微摆（Idle 微飘 / Move 摆动 / 冲刺向后吹起）；9 列下摆参差撕裂、青绿滚边 |
| `OVERLAY_Corruption_Armor` | 覆盖层 · `M_Corrupt`（288 面） | 胸/肩/腰/右腿/盔侧的黯蚀根须 + 5 根晶刺；Boss 战前显示，击败后隐藏 |
| `OVERLAY_Corruption_Cape` | 覆盖层 · `M_Corrupt`（112 面） | 披风背面两条黯蚀根须 + 2 根晶刺；Boss 战前显示，击败后隐藏 |

### 18.3 锚点 / 碰撞

- 锚点（相对地面中心；glb `translation=(x, z, -y)`）：`ANCHOR_weak (0.000, 0.280, 1.420)` 背部弱点；`ANCHOR_fx_skill (-0.100, -0.800, 1.200)` 冲刺突击出手点（身前）；`ANCHOR_drop_orb (0.000, -0.500, 0.350)` 击败后宝珠落点（脚前）。
- 碰撞：`COL_CaptainMessenger`（八边棱柱，内切圆 r=0.55、宽/深 1.10 m、高 2.10 m，z 0..2.10；32 三角面，无材质，不渲染）。

### 18.4 玩法挂钩（风 · 空甲信使长）

- HP20 / 伤害 1 心 / 二阶段分界 50%；青绿徽记 `#2E9C8B`；独特技能 **冲刺突击**（前摇 1 s 直线冲，出手点 `ANCHOR_fx_skill`，位移由代码）；二阶段召唤 2–3 蚀影 + 冲刺加快（`Skill_Summon` 可选）。
- 击败后铠甲散成铁片 → 露出宝珠与日记：在 `ANCHOR_drop_orb` 生成宝珠；隐藏 `OVERLAY_Corruption_Armor` / `OVERLAY_Corruption_Cape`（黯蚀痕迹，Boss 战前显示）。
- 阶段 B 动画片段见 `敌人动画设计.md` §2.3（Idle/Move/Attack_Slash/Skill_Charge/Hurt/Death，可选 Skill_Summon）；**阶段 A 静态 glb** 不含皮肤与动画，**阶段 B 蒙皮 glb** `export/<EnemyID>_anim.glb` 已交付（见 §26）。

---

## 19. 敌人 · 阶段 A 静态网格（`export/CaptainWarden.glb`，空甲治水官 · 水 · 堡垒 Boss）

> 新增（2026-12-18）：三位队长共用铠甲底座的第二个（水 · 治水官），与信使长同尺寸 2.1m；阶段 A 只做静态网格 + 顶点色 + 覆盖层 + 锚点 + 碰撞；阶段 B 蒙皮动画已交付（对应 `export/<EnemyID>_anim.glb`，见 §26）。权威报告：`export/CaptainWarden_export_report.txt`；预览：`previews/CaptainWarden_r1_*.png`；独立查看副本：`deliver/Enemy_CaptainWarden/Enemy_CaptainWarden.blend`（单场景、模型在原点、含背面补光；主工程在 `Scene` (6.4,-16,10)）。

### 19.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/CaptainWarden.glb`，570,160 B，glTF 2.0 二进制，Y 向上，米，三角化 |
| 节点 | 13（10 网格 + 3 空物体），名称唯一、无 `.001` |
| 分类 | 静态主体 `CaptainWarden_*` 5 / 可动 `PART_*` 2 / 覆盖层 `OVERLAY_*` 2 / 碰撞 `COL_*` 1 / 锚点 `ANCHOR_*` 3 |
| 三角面 | 静态 4,132 + PART 974 = **5,106**（需求预算 4,000–6,000）+ 覆盖层 400（预算 900）+ 碰撞 32（不计入）= 5,538 |
| 材质 | 2：`M_Accent`（铁/钢/青铜/布料/水蓝珐琅）、`M_Corrupt`（灌缝黑水/暗腔 + 黯蚀痕迹覆盖层，glb alphaMode=BLEND 但顶点 alpha=1 实际不透明）；`COLOR_0` 线性顶点色，无贴图，doubleSided |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画（阶段 A）；`PART_*` 由程序按轴心驱动 |
| 尺寸 | 高 2.088 m（≈2.10）；肩宽 0.938 m（≈0.94）；治水权杖高 2.01 m（杖尾触地 z≈0.07）；短水纹后摆高 0.97 m |

- **放置**：独立 glb，原点=地面中心；正面朝 Blender -Y（glb 中朝 +Z）；缩放 1；角色右手（-X）拄治水权杖、左手（+X）下垂。潮闸堡内部水厅队长站位 `ANCHOR_enemy_captain_TideFort_01` (0,92,0.9)（§15）。
- **节点名单（glb 规范名）**：静态 `CaptainWarden_Helmet, _Cuirass, _Pauldrons, _Gauntlets, _Greaves`；可动 `PART_Weapon, PART_Cape`；覆盖层 `OVERLAY_Corruption_Armor, OVERLAY_Corruption_Cape`；碰撞 `COL_CaptainWarden`；锚点 `ANCHOR_weak, ANCHOR_fx_skill, ANCHOR_drop_orb`。
- **命名说明**：主工程 `ThreeTowers.blend` 中可动件/覆盖层/锚点对象名带 `_CaptainWarden` 后缀（`PART_Weapon_CaptainWarden` / `PART_Cape_CaptainWarden` / `OVERLAY_Corruption_Armor_CaptainWarden` / `OVERLAY_Corruption_Cape_CaptainWarden` / `ANCHOR_*_CaptainWarden`），避免与信使长/Knight 全局重名；导出 glb 时临时改回规范名。

### 19.2 可动件与覆盖层

| 节点 | 类型 | 原点/说明 |
|---|---|---|
| `PART_Weapon` | 可动 · 治水权杖（746 面） | 原点=右握点 (-0.478, -0.240, 1.050)；局部 +Z 为杖身向上（杖尾触地 z≈0.07，潮汐圆环+水蓝宝珠+3 浪峰尖在杖首）；`Skill_WaterRing` 砸地：绕握点前倾/下砸，水圈特效在 `ANCHOR_fx_skill` 地面处生成 |
| `PART_Cape` | 可动 · 短水纹披肩/后摆（228 面） | 原点=肩背挂点 (0.000, 0.185, 1.660)；下摆左长右短 z≈0.70..0.94 参差撕裂；绕肩线微摆 / 随水波起伏 |
| `OVERLAY_Corruption_Armor` | 覆盖层 · `M_Corrupt`（288 面） | 胸/肩/腰/右腿/盔侧的黯蚀根须 + 5 根晶刺；Boss 战前显示，击败后隐藏 |
| `OVERLAY_Corruption_Cape` | 覆盖层 · `M_Corrupt`（112 面） | 后摆背面两条黯蚀根须 + 2 根晶刺；Boss 战前显示，击败后隐藏 |

### 19.3 锚点 / 碰撞

- 锚点（相对地面中心；glb `translation=(x, z, -y)`）：`ANCHOR_weak (0.000, 0.280, 1.420)` 背部弱点；`ANCHOR_fx_skill (-0.150, -0.550, 0.120)` 水波地面扩散水圈中心（脚前）；`ANCHOR_drop_orb (0.000, -0.500, 0.350)` 击败后宝珠落点（脚前）。
- 碰撞：`COL_CaptainWarden`（八边棱柱，内切圆 r=0.55、宽/深 1.10 m、高 2.10 m，z 0..2.10；32 三角面，无材质，不渲染）。

### 19.4 玩法挂钩（水 · 空甲治水官）

- HP20 / 伤害 1 心 / 二阶段分界 50%；水蓝徽记 `#3B7FC4`；铠甲缝隙黑水/水锈/水渍（水属性视觉）；独特技能 **水波**（`Skill_WaterRing`：前摇 0.8s 举杖聚水 → 砸地，地面扩散水圈由代码/特效在 `ANCHOR_fx_skill` (-0.15,-0.55,0.12) 处生成）；二阶段水圈增多 + 地面留水洼（由代码驱动）。
- 击败后铠甲散成铁片 → 在 `ANCHOR_drop_orb` 生成宝珠/日记；隐藏 `OVERLAY_Corruption_Armor` / `OVERLAY_Corruption_Cape`。
- 阶段 B 动画片段见 `敌人动画设计.md` §2.4（Idle/Move/Attack_Swing/Skill_WaterRing/Hurt/Death，可选 Skill_Summon）；**阶段 A 静态 glb** 不含皮肤与动画，**阶段 B 蒙皮 glb** `export/<EnemyID>_anim.glb` 已交付（见 §26）。

---

## 20. 敌人 · 阶段 A 静态网格（`export/CaptainNightwatch.glb`，空甲守夜长 · 火 · 堡垒 Boss）

> 新增（2026-12-18）：三位队长共用铠甲底座的第三个 / 最后一个（火 · 守夜长），与信使长/治水官同尺寸 2.1m；阶段 A 只做静态网格 + 顶点色 + 覆盖层 + 锚点 + 碰撞；阶段 B 蒙皮动画已交付（对应 `export/<EnemyID>_anim.glb`，见 §26）。权威报告：`export/CaptainNightwatch_export_report.txt`；预览：`previews/CaptainNightwatch_r1_*.png`；独立查看副本：`deliver/Enemy_CaptainNightwatch/Enemy_CaptainNightwatch.blend`（单场景、模型在原点、含背面补光；主工程在 `Scene` (9.6,-16,10)）。

### 20.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/CaptainNightwatch.glb`，519,392 B，glTF 2.0 二进制，Y 向上，米，三角化 |
| 节点 | 13（10 网格 + 3 空物体），名称唯一、无 `.001` |
| 分类 | 静态主体 `CaptainNightwatch_*` 5 / 可动 `PART_*` 2 / 覆盖层 `OVERLAY_*` 2 / 碰撞 `COL_*` 1 / 锚点 `ANCHOR_*` 3 |
| 三角面 | 静态 3,844 + PART 776 = **4,620**（需求预算 4,000–6,000）+ 覆盖层 400（预算 900）+ 碰撞 32（不计入）= 5,052 |
| 材质 | 2：`M_Accent`（焦黑甲面/余烬红裂隙/青铜/布料）、`M_Corrupt`（余烬发光：眼口缝/火冠/火盆徽记/裂隙管/肩顶火舌/枪刃侧钩/束环宝石 + 颈部暗腔 + 黯蚀痕迹覆盖层，glb alphaMode=BLEND 但顶点 alpha=1 实际不透明）；`COLOR_0` 线性顶点色，无贴图，doubleSided |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画（阶段 A）；`PART_*` 由程序按轴心驱动 |
| 尺寸 | 高 2.160 m（火冠顶，规格 2.10 +2.9%；盔顶 2.06）；肩宽 0.938 m（≈0.94）；守夜长枪高 2.10 m（枪尾触地 z≈0.07，枪尖 z≈2.17）；焦黑残破短披风高 1.11 m（下摆 z≈0.56..0.88） |

- **放置**：独立 glb，原点=地面中心；正面朝 Blender -Y（glb 中朝 +Z）；缩放 1；角色右手（-X）持守夜长枪、左手（+X）自然下垂。余烬岗内部队长厅队长站位 `ANCHOR_enemy_captain_CinderRidge_01` (0,88,3.2)（§16）。
- **节点名单（glb 规范名）**：静态 `CaptainNightwatch_Helmet, _Cuirass, _Pauldrons, _Gauntlets, _Greaves`；可动 `PART_Weapon, PART_Cape`；覆盖层 `OVERLAY_Corruption_Armor, OVERLAY_Corruption_Cape`；碰撞 `COL_CaptainNightwatch`；锚点 `ANCHOR_weak, ANCHOR_fx_skill, ANCHOR_drop_orb`。
- **命名说明**：主工程 `ThreeTowers.blend` 中可动件/覆盖层/锚点对象名带 `_CaptainNightwatch` 后缀（`PART_Weapon_CaptainNightwatch` / `PART_Cape_CaptainNightwatch` / `OVERLAY_Corruption_Armor_CaptainNightwatch` / `OVERLAY_Corruption_Cape_CaptainNightwatch` / `ANCHOR_*_CaptainNightwatch`），避免与信使长/治水官/Knight 全局重名；导出 glb 时临时改回规范名。

### 20.2 可动件与覆盖层

| 节点 | 类型 | 原点/说明 |
|---|---|---|
| `PART_Weapon` | 可动 · 守夜长枪（500 面） | 原点=右握点 (-0.478, -0.240, 1.050)；局部 +Z 为枪身向上（枪尾触地 z≈0.07，枪尖 z≈2.17，菱形长叶枪刃在局部 XZ 面展开，热刃边/枪尖余烬/2 侧钩余烬/束环余烬宝石）；`Skill_FireRing` 横扫/前刺：绕握点旋转驱动，火焰环在脚下 `ANCHOR_fx_skill` 处生成 |
| `PART_Cape` | 可动 · 焦黑残破短披风（276 面） | 原点=肩背挂点 (0.000, 0.185, 1.660)；9 列深锯齿下摆 z≈0.56..0.88，余烬红滚边 + 灰烬火星边 + 余烬裂纹；绕肩线微摆 |
| `OVERLAY_Corruption_Armor` | 覆盖层 · `M_Corrupt`（288 面） | 胸/肩/腰/右腿/盔侧的黯蚀根须 + 5 根晶刺；Boss 战前显示，击败后隐藏 |
| `OVERLAY_Corruption_Cape` | 覆盖层 · `M_Corrupt`（112 面） | 披风背面两条黯蚀根须 + 2 根晶刺；Boss 战前显示，击败后隐藏 |

### 20.3 锚点 / 碰撞

- 锚点（相对地面中心；glb `translation=(x, z, -y)`）：`ANCHOR_weak (0.000, 0.280, 1.420)` 背部弱点；`ANCHOR_fx_skill (0.000, 0.000, 0.100)` 火圈中心（脚下地面，周身火焰环由代码/特效以此为中心生成）；`ANCHOR_drop_orb (0.000, -0.500, 0.350)` 击败后宝珠落点（脚前）。
- 碰撞：`COL_CaptainNightwatch`（八边棱柱，内切圆 r=0.55、宽/深 1.10 m、高 2.10 m，z 0..2.10；32 三角面，无材质，不渲染）。

### 20.4 玩法挂钩（火 · 空甲守夜长）

- HP20 / 伤害 1 心 / 二阶段分界 50%；余烬红徽记 `#D9742B`；焦黑甲面 + 暗红余烬裂隙（火属性视觉）；独特技能 **火圈**（`Skill_FireRing`：前摇 0.8s 横枪蓄火 → 横扫，周身火焰环由代码/特效在 `ANCHOR_fx_skill` (0,0,0.10) 脚下地面生成）；二阶段火圈外扩 + 地面留燃烧区域（由代码驱动）。
- 击败后铠甲散成焦铁片 → 在 `ANCHOR_drop_orb` 生成宝珠/日记；隐藏 `OVERLAY_Corruption_Armor` / `OVERLAY_Corruption_Cape`。
- 阶段 B 动画片段见 `敌人动画设计.md` §2.5（Idle/Move/Attack_Thrust/Skill_FireRing/Hurt/Death，可选 Skill_Summon）；**阶段 A 静态 glb** 不含皮肤与动画，**阶段 B 蒙皮 glb** `export/<EnemyID>_anim.glb` 已交付（见 §26）。

---

## 21. 敌人 · 阶段 A 静态网格（`export/Shade.glb`，蚀影 · 杂兵 · 风/水/火三变体）

> 新增（2026-12-18）：第五个敌人资产，首个杂兵（蚀影），无面孔紫黑半透明影子；同一 glb 内提供 3 个可互换主体变体（风/水/火），引擎按所在地堡垒只显示其中一个并隐藏另外两个；无骨骼/动画（阶段 B 由 shader 顶点摆动）。权威报告：`export/Shade_export_report.txt`；预览：`previews/Shade_r1_*.png`；独立查看副本：`deliver/Enemy_Shade/Enemy_Shade.blend`（单场景、三变体横排于原点附近、含背面补光；主工程在 `Scene` (-3.6,-16,10) 三变体左右排开）。

### 21.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/Shade.glb`，131,936 B，glTF 2.0 二进制，Y 向上，米，三角化 |
| 节点 | 5（4 网格 + 1 空物体）：`Shade_Body`、`Shade_Body_Tide`、`Shade_Body_Cinder`、`COL_Shade`、`ANCHOR_contact`；名称唯一、无 `.001`；三个主体节点 translation 均为 (0,0,0) |
| 三角面 | 主体三变体合计 1,276（风 492 + 水 440 + 火 344；需求预算 800–1,500）+ 碰撞 32（不计入）= 1,308 |
| 材质 | 1：`M_Corrupt`（glb alphaMode=**BLEND**，doubleSided）；`COLOR_0` 为 **VEC4（线性 RGBA，含 alpha）**；无贴图 |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画；无 `PART_*` 可动件，无 `OVERLAY_*` |
| 尺寸 | 风 高 1.812 m（Y -0.24..+0.99，飘散旗尾向 +Y）；水 高 1.730 m（Y -0.35..+0.46）；火 高 1.860 m（Y -0.30..+0.58）；均悬浮不触地（底缘 z 0.06~0.16） |

- **变体选用**：风语哨垒 → `Shade_Body`（风 · 撕碎旗影）；潮闸堡 → `Shade_Body_Tide`（水 · 水草泥团）；余烬岗 → `Shade_Body_Cinder`（火 · 黑烟）。三个主体各自原点=自身地面中心，正面（无面孔暗腔）朝 Blender -Y = glTF +Z。
- **半透明渲染**：顶点色 alpha 均值 0.47 / 0.47 / 0.50（主体/核心 0.5~0.6；边缘/尾尖 0.17~0.30 更透；无面孔暗腔 0.68 更实）。glb 材质 `M_Corrupt` 的 alphaMode=BLEND，引擎需按其 `COLOR_0.a` 做 alpha 混合（建议半透明通道、不写深度或按距离排序；`M_Corrupt` 对其它资产仍按原不透明路径亦可，因它们 alpha=1）。
- **命名**：`Shade_Body*` 为 `<EnemyID>_*` 静态主体变体；碰撞 `COL_Shade`（无材质不渲染）；锚点 `ANCHOR_contact`。主工程对象名即规范名（无后缀）。

### 21.2 变体造型与数据

| 节点 | 变体 | 三角面 | 高度 | 底缘 z | 顶点 alpha 均值 [min..max] | 造型要点 |
|---|---|---|---|---|---|---|
| `Shade_Body` | 风（风语哨垒）· 撕碎旗影 | 492 | 1.812 m | 0.16 | 0.47 [0.19..0.68] | 无面孔兜帽撕影 + 后垂尖 + 5 条向后甩出的破旗尾 + 2 条底部残须 |
| `Shade_Body_Tide` | 水（潮闸堡）· 水草泥团 | 440 | 1.730 m | 0.06 | 0.47 [0.17..0.68] | 从水中冒出的黑色泥团 + 顶团 + 3 条垂落泥裙 + 6 缕水草（水草尖带暗青 `#17252C`） |
| `Shade_Body_Cinder` | 火（余烬岗）· 黑烟 | 344 | 1.860 m | 0.12 | 0.50 [0.18..0.68] | 无火焰的黑烟：6 团 S 形上升烟球 + 4 条飘散烟尾（无火焰色，烟边灰紫 `#3C3844`） |

### 21.3 锚点 / 碰撞

- `ANCHOR_contact (0.000, 0.000, 1.000)` —— 接触伤害中心（约离地 1.0 m）；相对各变体自身地面中心，glb `translation=(0, 1.0, 0)`。
- `COL_Shade`：八边棱柱，内切圆 r=0.45（宽/深 0.90 m）、高 1.80 m（z 0..1.80）；32 三角面，无材质，不渲染。

### 21.4 玩法挂钩（蚀影 · 杂兵）

- HP1 / 移动 3 m/s / 接触 0.5 心 / 无远程；碰到玩家以 `ANCHOR_contact`（离地 1.0 m）作接触判定中心。
- 风语哨垒 / 潮闸堡 / 余烬岗各用对应变体（水变体从水中浮出时 z=0 为水面基准，可按场景需要整体抬高/从水下升起）；风变体旗尾向 +Y 飘、水变体带水草、火变体为无焰黑烟。
- 阶段 B 不动骨骼：飘动/追击用 shader 顶点摆动（`敌人动画设计.md` §2.1），受击/消散用 shader 透明度/缩放；Shade 无阶段 B 蒙皮 glb（保持阶段 A 静态 glb + shader 摆动，见 §26）。

---

## 22. 敌人 · 阶段 A 静态网格（`export/Millstone.glb`，老磨盘 · 建筑 Boss · 风 · 风车磨坊核心层守护者）

> 新增（2026-12-18）：第六个敌人资产 / 首个建筑 Boss（守护者）。阶段 A 只做静态网格 + 顶点色 + 覆盖层 + 可动件 + 锚点 + 碰撞；阶段 B 蒙皮动画已交付（对应 `export/<EnemyID>_anim.glb`，见 §26）。权威报告：`export/Millstone_export_report.txt`；预览：`previews/Millstone_r1_*.png`；独立查看副本：`deliver/Enemy_Millstone/Enemy_Millstone.blend`（单场景、模型在原点、含背面补光；主工程在 `Scene` (-7.6,-16,10)）。

### 22.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/Millstone.glb`，525,056 B，glTF 2.0 二进制，Y 向上，米，三角化 |
| 节点 | 13（9 网格 + 4 空物体），名称唯一、无 `.001`；glb 节点名与主工程一致（无后缀） |
| 分类 | 静态 `Millstone_Body`（木傀儡）/ `Millstone_Mill`（下磨盘+石槽+石托）；可动 `PART_Mill` / `PART_Arm_L` / `PART_Arm_R`；覆盖层 `OVERLAY_Roots_01/02/03`；碰撞 `COL_Millstone`；锚点 `ANCHOR_root_01/02/03` + `ANCHOR_fx_impact` |
| 三角面 | 静态 3,020（Body 2,800 + Mill 220）+ PART 1,476（PART_Mill 484 + Arm_L 496 + Arm_R 496）= **4,496**（需求预算 4,000–6,000）+ 覆盖层 480（预算 900）+ 碰撞 32（不计入）= 5,008 |
| 材质 | 4（均现有）：`M_Wood`（木傀儡/料斗/木臂/粮袋/麻绳/推杆/余粮）、`M_Stone`（上下磨盘/石槽/石托/石齿）、`M_Accent`（铁箍/铁钉/铁包/铁帽）、`M_Corrupt`（三团黑紫根须覆盖层）；`COLOR_0` 线性，无贴图，doubleSided |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画（阶段 A）；`PART_*` 由程序按枢轴驱动 |
| 尺寸 | 高 2.630 m（料斗口铁箍，规格 2.6 +1.2%）；主体宽 1.80 m（肩木 X）；含双臂整体宽 2.135 m（规格 2.0 +6.8%）；上磨盘直径 1.72 m、下磨盘直径 1.80 m；脚底 z=0 贴地 |

- **放置**：独立 glb，静态/覆盖层/碰撞原点=地面中心；正面（料斗口/胸板/出粉槽）朝 Blender -Y（glb 中朝 +Z）；缩放 1。风车磨坊核心层 Boss 房中心 `ANCHOR_enemy_guardian_01` (0,0,14)（§11）。

### 22.2 可动件与覆盖层

| 节点 | 类型 | 原点/说明 |
|---|---|---|
| `PART_Mill` | 可动 · 上磨盘（484 面，glb translation=(0,1.04,0)） | 原点=盘心轴底 **(0.000, 0.000, 1.040)**；绕局部 **+Z** 自转（盘底 z=1.04、盘面 z=1.30、4 推杆木桩顶 z≈1.46）；Idle 缓慢自转 / Liberate 恢复转动；旋转轴在模型中心竖直方向 |
| `PART_Arm_L` | 可动 · 左大木槌臂（496 面，glb translation=(0.82,1.92,0)） | 原点=左肩关节 **(0.820, 0.000, 1.920)**；绕局部 X 前举/下砸拍地（拳底 z≈0.50，大木槌拳带 4 角铁钉） |
| `PART_Arm_R` | 可动 · 右大木槌臂（496 面，glb translation=(-0.82,1.92,0)） | 原点=右肩关节 **(-0.820, 0.000, 1.920)**；同左臂；拍地冲击波在 `ANCHOR_fx_impact` 生成 |
| `OVERLAY_Roots_01` | 覆盖层 · `M_Corrupt`（144 面） | 左肩/左胸根须团（3 根须 + 2 晶刺）；护盾阶段显示，风吹散第 1 团后隐藏 |
| `OVERLAY_Roots_02` | 覆盖层 · `M_Corrupt`（144 面） | 右肩/右胸根须团（3 根须 + 2 晶刺）；风吹散第 2 团后隐藏 |
| `OVERLAY_Roots_03` | 覆盖层 · `M_Corrupt`（192 面） | 腰前磨盘根须团（5 根须缠上磨盘 + 2 晶刺）；风吹散第 3 团后隐藏；全部散落后护盾破除 |

### 22.3 锚点 / 碰撞

- 锚点（相对地面中心；glb `translation=(x, z, -y)`）：
  - `ANCHOR_root_01 (-0.520, -0.300, 1.900)` 根须团 1 中心（左胸）；`ANCHOR_root_02 (0.540, -0.300, 1.860)` 根须团 2 中心（右胸）；`ANCHOR_root_03 (0.000, -0.860, 1.220)` 根须团 3 中心（腰前磨盘）——对应场景根须点 `ANCHOR_boss_roots_01..03` (r=4, z15.5) 与 `OVERLAY_Roots_Boss_01..03`；强化风吹散根须的判定/特效可打在模型锚点或场景根须点。
  - `ANCHOR_fx_impact (0.000, -0.500, 0.100)` —— 拍地冲击波中心（身前地面），`Attack_Slam` 砸地时在此生成冲击波。
- 碰撞：`COL_Millstone`（八边棱柱，内切圆 r=0.80、宽/深 1.60 m、高 2.60 m，z 0..2.60；32 三角面，无材质，不渲染）。

### 22.4 玩法挂钩（风 · 老磨盘）

- 两轮"破盾→输出"：**污染护盾** = 显示 `OVERLAY_Roots_01/02/03`（三团黑紫根须，独立对象）；强化风依次吹散三团根须（每团约 2 s）→ 按 `ANCHOR_root_01 → 02 → 03` 对应隐藏 `OVERLAY_Roots_01 → 02 → 03` → 三团全散破盾，进入输出阶段；第二轮重新显示/重复。护盾在时 `PART_Mill` 缠绕根须（03）可见。
- 攻击：`Attack_Roll` 滚动冲撞（前摇 1.2s；位移由代码；`PART_Arm_L/R` 收拢）；`Attack_Slam` 单臂高举（`PART_Arm_L` 或 `R` 绕 X 前举→下砸，冲击波在 `ANCHOR_fx_impact` 身前地面生成）；`Idle` 时 `PART_Mill` 缓慢绕 Z 自转。
- 二阶段 = 代码加速 `Attack_Roll` 播放 + 提高频率（不需要新模型件）；**解放 `Liberate`（4.5s）**：三团根须逐团散落（依次隐藏 `OVERLAY_Roots_01..03`）→ 傀儡坐回磨盘边、垂头 → `PART_Mill` 恢复转动、风车叶片转起（场景侧动画）。
- 阶段 B 动画片段见 `敌人动画设计.md` §2.6（Idle/Move/Attack_Roll/Attack_Slam/Hurt/Liberate）；**阶段 A 静态 glb** 不含皮肤与动画，**阶段 B 蒙皮 glb** `export/<EnemyID>_anim.glb` 已交付（见 §26）。

---

## 23. 敌人 · 阶段 A 静态网格（`export/Sludge.glb`，泥沼怪 · 建筑 Boss · 水 · 水车磨坊核心层守护者）

> 新增（2026-12-18）：第七个敌人资产 / 第二个建筑 Boss（守护者）。阶段 A 只做静态网格 + 顶点色 + 覆盖层 + 锚点 + 碰撞；无 `PART_*` 可动件；阶段 B 蒙皮动画已交付（对应 `export/<EnemyID>_anim.glb`，见 §26）。权威报告：`export/Sludge_export_report.txt`；预览：`previews/Sludge_r1_*.png`；独立查看副本：`deliver/Enemy_Sludge/Enemy_Sludge.blend`（单场景、模型在原点、含背面补光；主工程在 `Scene` (-11.0,-16,10)）。

### 23.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/Sludge.glb`，400,016 B，glTF 2.0 二进制，Y 向上，米，三角化 |
| 节点 | 8（4 网格 + 4 空物体）：`Sludge_Body`、`Sludge_Core_Glow`、`OVERLAY_SludgeShell`、`COL_Sludge`、`ANCHOR_glow_01/02/03`、`ANCHOR_fx_pool`；名称唯一、无 `.001` |
| 三角面 | 静态主体 3,172（`Sludge_Body` 2,896 + `Sludge_Core_Glow` 276；需求预算 3,000–5,000）+ 覆盖层 668（预算 900）+ 碰撞 32（不计入）= 3,872 |
| 材质 | 2：`M_Corrupt`（深棕黑湿泥体 + 干裂浅棕淤泥壳，`COLOR_0` 线性顶点色）、`M_Seal`（3 个水蓝发光点，顶点色 `#3B7FC4` → 亮芯 `#C8E6FF`；**发光由引擎按 `M_Seal` 驱动**）；无贴图，doubleSided |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画；无 `PART_*` 可动件 |
| 尺寸 | 高 2.200 m（含壳顶盖）；整体宽 2.160 m（含壳）、主体宽 2.123 m、底部较宽泥团；3 发光点珠群宽 1.100 m；最低点 z=0 贴地 |

- **放置**：独立 glb，原点=地面中心；正面（3 个水蓝发光点/泥臂/垂滴）朝 Blender -Y（glb 中朝 +Z）；缩放 1。水车磨坊核心层中心 `ANCHOR_enemy_guardian_Watermill_01` (0,0,14)（§13）。

### 23.2 对象与覆盖层

| 节点 | 类型 | 说明 |
|---|---|---|
| `Sludge_Body` | 静态主体 · `M_Corrupt`（2,896 面） | 翻涌泥沼体：底部 3 宽泥团 + 泥浪裙边 10 片、中段翻涌泥柱（9 环）、头团 + 顶泥峰 + 2 顶泥须、16 凸包 + 8 泥脊、两侧垂落泥臂、18 垂滴、3 发光点周围泥火山口沿（带水蓝反光）；深棕黑湿泥（湿亮面/暗青水苔/深缝顶点色） |
| `Sludge_Core_Glow` | 发光点 · `M_Seal`（276 面） | 3 个水蓝发光点（外珠 r=0.16 + 朝前亮芯 r≈0.088）：`glow_01` 上左胸 (-0.38,-0.47,1.64) / `glow_02` 上右肋 (0.40,-0.45,1.52) / `glow_03` 下腹前 (0.03,-0.71,0.92)；顶点水蓝 `#3B7FC4` → 亮芯 `#C8E6FF`；发光由引擎驱动 |
| `OVERLAY_SludgeShell` | 覆盖层 · `M_Corrupt`（668 面，独立对象） | 厚淤泥壳：6 壳板（背兜/左胁/右胁/前左裙/前右裙/顶盖）+ 中前桥泥块 + 3 干泥团 + 4 壳缘垂滴 + 1 背脊，干裂浅棕 + 底部湿泥；留出 3 个发光点窗口；护盾阶段显示，破盾后隐藏 |

### 23.3 锚点 / 碰撞

- 锚点（相对地面中心；glb `translation=(x, z, -y)`）：
  - `ANCHOR_glow_01 (-0.380, -0.470, 1.640)` 发光点 1（上左胸）
  - `ANCHOR_glow_02 (0.400, -0.450, 1.520)` 发光点 2（上右肋）
  - `ANCHOR_glow_03 (0.030, -0.710, 0.920)` 发光点 3（下腹前）
  - 3 个模型锚点与 `Sludge_Core_Glow` 的 3 颗发光珠一一对应；场景侧发光点锚点 `ANCHOR_boss_glow_Watermill_01..03`（r=4.8, z15.2）用于强化水柱命中判定/特效（见 §13）。
  - `ANCHOR_fx_pool (0.000, -0.100, 0.020)` —— 脚下淤泥池中心（`Attack_Leap` 砸地留淤泥池 / 二阶段淤泥池扩大处）。
- 碰撞：`COL_Sludge`（八边棱柱，内切圆 r=0.90、宽/深 1.80 m、高 2.20 m，z 0..2.20；32 三角面，无材质，不渲染）。

### 23.4 玩法挂钩（水 · 泥沼怪）

- 两轮"破盾→输出"：**污染护盾** = 显示 `OVERLAY_SludgeShell`（厚淤泥壳，仅 3 个水蓝发光点从壳窗口露出）；强化水柱依次冲刷 3 个发光点（每点约 3 s，对应场景 `ANCHOR_boss_glow_Watermill_01..03` 与模型 `ANCHOR_glow_01..03`）→ 破盾后隐藏 `OVERLAY_SludgeShell`，露出完整泥体与 3 发光珠；第二轮重新显示壳体/重复。
- 攻击：`Attack_Fling` 淤泥甩击（聚泥隆起 → 甩出，`Sludge_Body` 两侧泥臂可作甩击点）；`Attack_Leap` 跳跃砸击（下蹲蓄力 → 腾空 → 砸地，**落点留淤泥池以 `ANCHOR_fx_pool` 为中心由代码/特效生成**）；`Idle` 时 3 发光点明暗呼吸（顶点水蓝，M_Seal 发光强度由引擎驱动）；二阶段淤泥池扩大。
- **解放 `Liberate`（4.0s）**：淤泥壳退去（隐藏 `OVERLAY_SludgeShell`）→ 内里水灵缩成一团温和水光（水蓝 `#3B7FC4`，可用 `Sludge_Core_Glow` 放大/或引擎水光球替换，泥体隐藏）→ 漂回水车方向。
- 阶段 B 动画片段见 `敌人动画设计.md` §2.7（Idle/Move/Attack_Fling/Attack_Leap/Hurt/Liberate）；**阶段 A 静态 glb** 不含皮肤与动画，**阶段 B 蒙皮 glb** `export/<EnemyID>_anim.glb` 已交付（见 §26）。

---

## 24. 敌人 · 阶段 A 静态网格（`export/AshGuard.glb`，灰烬守卫 · 建筑 Boss · 火 · 烽火塔塔顶守护者）

> 新增（2026-12-18）：第八个 / 最后一个敌人阶段 A 资产（第三个建筑 Boss）。阶段 A 只做静态网格 + 顶点色 + 可动火星点 + 覆盖层 + 锚点 + 碰撞；阶段 B 蒙皮动画已交付（对应 `export/<EnemyID>_anim.glb`，见 §26）。权威报告：`export/AshGuard_export_report.txt`；预览：`previews/AshGuard_r1_*.png`；独立查看副本：`deliver/Enemy_AshGuard/Enemy_AshGuard.blend`（单场景、模型在原点、含背面补光；主工程在 `Scene` (-14.4,-16,10)）。

### 24.1 文件与加载自检

| 项 | 值 |
|---|---|
| 文件 | `export/AshGuard.glb`，395,548 B，glTF 2.0 二进制，Y 向上，米，三角化 |
| 节点 | 9（7 网格 + 2 空物体）：`AshGuard_Body`、`PART_Ember_01..04`、`OVERLAY_AshShield`、`COL_AshGuard`、`ANCHOR_weak`、`ANCHOR_fx_smoke`；名称唯一、无 `.001` |
| 三角面 | 静态 3,060 + PART 64（4×16）= **3,124**（需求预算 3,000–5,000）+ 覆盖层 720（预算 900）+ 碰撞 32（不计入）= 3,876 |
| 材质 | 2：`M_Corrupt`（焦黑炭躯/灰烬白边 + 黑烟暗幕）、`M_Accent`（余烬红 `#D9742B` 裂隙/眼口缝/灯芯/爪尖/火星点，顶点 `#8E3C16→#D9742B→#FFB45C` 亮芯 `#FFD98A`）；`COLOR_0` 线性，无贴图，doubleSided |
| 动画/骨骼 | 无骨骼、无 morph、无内嵌动画（阶段 A）；`PART_Ember_*` 由程序按各自原点漂浮/自转 |
| 尺寸 | 高 2.333 m（炭冠/烟幕顶，规格 2.3 +1.5%）；主体宽 1.840 m（含双臂爪）；含烟幕宽 2.011 m；**半悬浮**最低点 z=+0.100 m（灰烟尾不触地） |

- **放置**：独立 glb，原点=地面中心；正面（余烬眼口缝/胸口灯窗/前探右爪）朝 Blender -Y（glb 中朝 +Z）；缩放 1。烽火塔塔顶 `ANCHOR_enemy_guardian_Beacon_01` (0,0,36)（§14）。
- **命名**：核心锚点在主工程名为 `ANCHOR_weak_AshGuard`（避让 Knight 的 `ANCHOR_weak`），导出 glb 时改为规范名 `ANCHOR_weak`（Knight 同名锚点临时让位后已还原）；其余节点名主工程与 glb 一致。

### 24.2 可动件与覆盖层

| 节点 | 类型 | 原点/说明 |
|---|---|---|
| `PART_Ember_01` | 可动 · 余烬火星点（16 面，M_Accent） | 原点=火星中心 (-0.66, -0.52, 1.60)；双八面体余烬晶粒；可原地漂浮/自转 |
| `PART_Ember_02` | 可动 · 余烬火星点（16 面） | 原点 (0.68, -0.44, 1.52) |
| `PART_Ember_03` | 可动 · 余烬火星点（16 面） | 原点 (-0.20, -0.32, 2.06) |
| `PART_Ember_04` | 可动 · 余烬火星点（16 面） | 原点 (0.28, 0.14, 0.86) |
| `OVERLAY_AshShield` | 覆盖层 · `M_Corrupt`（720 面，独立对象） | 黑暗庇护层 = 黑烟暗幕（7 烟团 + 5 垂须 + 2 绕身烟带，留出眼口与胸口灯窗）；护盾阶段显示，点亮四灯后隐藏 |

### 24.3 锚点 / 碰撞

- 锚点（相对地面中心；glb `translation=(x, z, -y)`）：
  - `ANCHOR_weak (0.000, -0.400, 1.420)` —— 核心（胸中余烬灯芯宝石中心，weak point）；主工程对象名 `ANCHOR_weak_AshGuard`。
  - `ANCHOR_fx_smoke (-0.800, -0.840, 1.160)` —— 挥黑雾出手点（右爪前方；`Attack_Swipe` / `Attack_Extinguish` 黑雾特效起飞点）。
- 碰撞：`COL_AshGuard`（八边棱柱，内切圆 r=0.80、宽/深 1.60 m、高 2.40 m，z 0..2.40；32 三角面，无材质，不渲染）。

### 24.4 玩法挂钩（火 · 灰烬守卫）

- 两轮"破盾→输出"：**黑暗庇护** = 显示 `OVERLAY_AshShield`（黑烟暗幕包裹身躯，仍留眼口与胸口灯窗）；**强化火依次点亮塔顶 4 座灯座**（场景已有 `PART_BeaconInt_Lamp_01..04` + `ANCHOR_lamp_flame_01..04`）→ 破盾，隐藏 `OVERLAY_AshShield`，露出焦黑身躯与余烬裂隙；第二轮可重新显示/重复（诚实代码驱动）。
- 攻击：`Attack_Swipe` 挥爪（黑雾/爪击特效自 `ANCHOR_fx_smoke` 起飞，出手点 (-0.80,-0.84,1.16)）；`Attack_Extinguish` 挥黑雾熄灭灯座（转向目标灯座 → 黑雾扑向 `ANCHOR_lamp_flame_*`，**熄灯效果由代码**）；弱点输出打 `ANCHOR_weak`（胸口余烬灯芯）；`Idle` 时 3 颗余烬火星点 `PART_Ember_*` 可漂浮/自转（程序驱动），余烬裂隙明灭由引擎按 `M_Accent` 控制。
- 二阶段"点灯后立刻熄一盏、抢时间"由代码调 `Attack_Extinguish` 频率实现，不需要新模型件；**解放 `Liberate`（4.0s）**：黑雾散尽（隐藏 `OVERLAY_AshShield`）→ 缩成一盏暖黄的灯（可用 `PART_Ember_*`/灯芯替换为暖黄灯模型，或引擎生成暖黄灯）→ 烽火点亮、塔顶透光（场景侧）。
- 阶段 B 动画片段见 `敌人动画设计.md` §2.8（Idle/Move/Attack_Swipe/Attack_Extinguish/Hurt/Liberate）；**阶段 A 静态 glb** 不含皮肤与动画，**阶段 B 蒙皮 glb** `export/<EnemyID>_anim.glb` 已交付（见 §26）。

---

## 25. 阶段 B 前置：多蒙皮（多角色蒙皮）扩展要求（OpenGL 4.5 可实现）

> 新增（2026-12-18）：阶段 A 8 个敌人/Boss 静态网格已全部交付（§17–§24）；阶段 B 的骨骼动画（clip 见 `敌人动画设计.md`）只需要引擎侧先把"单蒙皮角色"扩成"多蒙皮角色"。**这不是 OpenGL 的限制，也不是语言限制**：OpenGL 是图形 API，蒙皮由引擎在顶点着色器里完成（读取 `JOINTS_0 / WEIGHTS_0` 与 joint matrices 调色板变换顶点）；当前（扩展前）只支持主角 Nexo 一个蒙皮角色，是因为代码里只维护了一套全局骨骼矩阵，需要改为"每个蒙皮实例一套骨架 + 每 draw 绑定该实例的调色板"（已实现，见 §26 顶部「引擎侧接入状态」）。

### 25.1 现状与目标

- **现状（阶段 A 已可用）**：8 个敌人 glb 为静态网格（无 skin/animation），配合 `PART_*`（程序按枢轴旋转/自转）、`OVERLAY_*`（隐藏/显示）、`ANCHOR_*`（空节点）即可驱动；`Shade` 由 shader 顶点摆动，不需要骨架与 clip。
- **目标（阶段 B）**：同一场景可同时存在 **N 个带独立骨架与动画的蒙皮角色**（玩家 Nexo + 多个敌人/Boss，各自播放不同 clip、可多实例同模型）；保持阶段 A 的节点命名/锚点/覆盖层/碰撞约定可用。
- **需要骨骼动画的资产（7 个）**：`Knight`、`CaptainMessenger`、`CaptainWarden`、`CaptainNightwatch`、`Millstone`（含 `PART_Mill` 旋转/手臂）、`Sludge`、`AshGuard`；clip 名、时长、三段节奏见 `敌人动画设计.md` §2.2–§2.8 与 §3 总表。`Shade` 无 clip（shader 驱动）。

### 25.2 引擎侧改造清单（代码侧）

1. **glTF 解析（skin / animation）**：读取 `nodes`（关节层级）、`skins[].joints`（关节节点索引数组）、`skins[].inverseBindMatrices`（MAT4 访问器，列主序，缺省为单位阵）、`skins[].skeleton`（可选根）；顶点属性 `JOINTS_0`（UNSIGNED_BYTE / UNSIGNED_SHORT，VEC4）与 `WEIGHTS_0`（FLOAT / NORMALIZED UBYTE/USHORT，VEC4）；`animations[]`：`channels`（target.node + target.path = translation/rotation/scale）与 `samplers`（input 时间秒、output 值、interpolation = LINEAR / STEP / CUBICSPLINE；旋转为四元数，沿用现有 slerp 管线）。若未来出现 `JOINTS_1/WEIGHTS_1`（>4 影响）可先忽略第二组（导出侧控制 ≤4 影响/顶点）。
2. **场景节点（每实例独立骨架）**：每个蒙皮 glb 实例生成一棵独立节点树（关节 = 普通节点变换，按 `skins.joints` 标记）；支持同一骨架/模型多实例（各自一份 local TRS 运行时状态与动画播放器）；坐标转换沿用现有 glb 加载器（glTF Y-up → 引擎坐标，蒙皮在模型绑定空间内完成）。
3. **动画播放器**：按 clip 名索引（`敌人动画设计.md` 各表名）；支持 loop（`*_loop`）/once、速度缩放（二阶段加速：代码提高 `Attack_Roll` 播放速度与频率）、切换/交叉淡入（如 0.15~0.2s）、时间事件或分界点（前摇/出手/后摇判定帧用代码对齐）；每帧对每个动画实例采样各关节 local T/R/S（三线性/四元数 slerp 插值）→ 计算关节全局矩阵 → `jointMatrix[i] = jointGlobal[i] * inverseBind[i]`（最终在模型空间乘 mesh 节点世界变换；与现有 Nexo 单蒙皮实现保持一致即可）。
4. **渲染（每 draw 绑定各自调色板）**：
   - 顶点着色器：`pos' = Σ w_k * (jointMatrix[joint_k] * pos)`，normal 用同一矩阵的 3×3 部分（或逆转置）；权重归一化（和为 0 时回退静态）。
   - 调色板上传：OpenGL 4.5 可用 **UBO**（`GL_DYNAMIC_DRAW`，按实例更新；每关节 4× vec4 = 64 B；UBO 常见上限 ≥ 16 KB ≈ 256 关节，足够单个角色）、或 **TBO / SSBO**（`GL_TEXTURE_BUFFER` / `GL_SHADER_STORAGE_BUFFER`，关节数无固定上限，按 `gl_InstanceID`/每实例基址索引，适合多实例合批）；二选一，推荐先 UBO 每角色一次 draw（敌人数量少）。
   - 多 pass：主 pass / 阴影/深度 pass / 半透明 pass 若也要画蒙皮模型，需复用同一套蒙皮顶点着色器或预变换；`OVERLAY_*`（如黯蚀/根须/淤泥壳/黑烟暗幕）若在阶段 B 需要跟随骨骼，可挂到对应关节/根节点下或按程序跟随（阶段 B 约定见 25.4）。
5. **保持兼容**：阶段 A 静态 glb（当前 8 个）继续走原静态路径，不受影响；`PART_*`（如 `PART_Weapon/PART_Cape/PART_Mill/PART_Arm_*/PART_Ember_*`）可继续程序驱动，或阶段 B 由骨骼驱动并弃用对应枢轴（两者取一，资产里会注明）；`ANCHOR_*` 仍为普通节点（若挂在关节下随动画移动也可按世界矩阵取位置）；`COL_*` 仍不渲染、只读网格/或由代码用简化盒体。
6. **验收/测试**：同屏加载 Nexo + ≥2 个敌人蒙皮模型并各自播放不同 clip、再测同模型 2 实例；检查关节数/权重和/无 NaN；性能预算（每实例每帧矩阵计算 + 顶点着色器 4 权重）；用阶段 B 产出的 `*_anim.glb` 实际导入验证节点名、锚点、覆盖层、clip 列表与时长。

### 25.3 OpenGL 4.5 能力对照（为何可做）

| 需求 | OpenGL 4.5 支持 |
|---|---|
| 顶点蒙皮（4 权重/顶点） | 核心 GLSL 330+ 均可，无需扩展 |
| 大/多套 joint matrices | UBO（核心）、TBO / SSBO（核心 4.3+） |
| 多实例不同骨架 | 每实例不同 UBO 绑定 / SSBO 以实例基址偏移索引；或每实例一次 draw |
| 浮点/整数顶点属性（JOINTS/WEIGHTS 可整数） | 支持 `glVertexAttribIPointer`（整数）与归一化属性 |
| 多动画混合/采样 | CPU 侧矩阵计算 + 每帧上传（与 Nexo 现行方式相同） |

> 结论：OpenGL 4.5 侧没有功能缺口；工作量集中在资源加载（skin/animation）与渲染提交（per-instance palette）两处，属代码侧任务。

### 25.4 阶段 B 资产交付约定（建模侧，已按此交付；实际交付清单见 §26）

- **不修改阶段 A 已交付的 8 个静态 glb 与 `deliver/Enemy_*` 副本**（继续可用）。
- 阶段 B 为需动画的 7 个资产另出**蒙皮 glb**：建议 `export/<EnemyID>_anim.glb`（如 `Knight_anim.glb`、`CaptainNightwatch_anim.glb`、`Millstone_anim.glb`…），内容 = 阶段 A 的节点/材质/顶点色/覆盖层/锚点/碰撞 + 新增 `skins`、`JOINTS_0/WEIGHTS_0`、`animations`（clip 名与 `敌人动画设计.md` §3 总表一致；时长误差 ≤ ±0.05s；原地无根位移，`Liberate` 除外；四元数 slerp；每个顶点 ≤4 影响且权重和=1）。
- 节点命名沿用阶段 A 规范（`<EnemyID>_*` / `PART_*` / `OVERLAY_*` / `COL_*` / `ANCHOR_*`）；主工程名带后缀的（`ANCHOR_weak_AshGuard`、`*_CaptainNightwatch` 等）在导出 glb 时仍按规范名（`CANON_MAP` 方式）；若 `PART_*` 改为骨骼驱动会在条目内注明。
- `Shade` 不出蒙皮 glb（保持阶段 A 三变体静态 glb + shader 摆动）。
- 交付与验收沿用 finalize 流程 + 新增：GLB 解析确认 `skins` 数量/关节数/`animations` clip 名与时长、真实重导入校验一致、阶段 A 验收项不回归。


---

## 26. 阶段 B 交付：7 个蒙皮 glb（`export/<EnemyID>_anim.glb`）

> 新增（2026-12-18）：**阶段 B 建模侧全部交付**。阶段 A 的 8 个静态 glb（`export/<EnemyID>.glb`，§17–§24）**保持原样不变**；需骨骼动画的 7 个资产另出蒙皮 glb `export/<EnemyID>_anim.glb`（Shade 不出，仍用阶段 A 静态 glb + shader 摆动）。引擎侧加载/播放前置见 §25（多蒙皮扩展：glTF `skins/animations` 解析、每实例骨架与动画播放器、每 draw 绑定各自 joint palette）。clip 设计依据 `敌人动画设计.md` §2–§3。

> **引擎侧接入状态（2026-12-18，`代码/ThreeTower`）**：§25 多蒙皮已实现——`SkinnedInstance` 每实例独立骨架/TBO/播放状态，`loadSkinned()` 加载全部蒙皮网格节点并读取 `COLOR_0`，阴影与主 pass 按 `skinIndex` 绑定调色板，`*_loop` 循环、其余 clip 播完停末帧置 `finished`，`ANCHOR_*` 每帧按节点全局矩阵重算。7 个 `_anim.glb`（44 clip）已通过 `--selftest` 断言（关节数/clip 名与时长/采样无 NaN/锚点位移）。尚未接入：按 `ANCHOR_enemy_*` 站位、敌人状态机与战斗（见 `代码/ThreeTower/README.md`「尚未包含」）。

### 26.1 交付清单与校验结果

| 资产 | 蒙皮 glb | 大小 (B) | 骨/关节 | 蒙皮网格 | clip 数 | 三角面 | 报告 |
|---|---|---|---|---|---|---|---|
| `Knight` | `export/Knight_anim.glb` | 841,220 | 18 | 7 | 5 | 4,182 | `Knight_anim_export_report.txt` |
| `CaptainMessenger` | `export/CaptainMessenger_anim.glb` | 1,043,008 | 19 | 9 | 7 | 4,740 | `CaptainMessenger_anim_export_report.txt` |
| `CaptainWarden` | `export/CaptainWarden_anim.glb` | 1,165,428 | 19 | 9 | 7 | 5,538 | `CaptainWarden_anim_export_report.txt` |
| `CaptainNightwatch` | `export/CaptainNightwatch_anim.glb` | 1,081,396 | 19 | 9 | 7 | 5,052 | `CaptainNightwatch_anim_export_report.txt` |
| `Millstone` | `export/Millstone_anim.glb` | 895,508 | 6 | 8 | 6 | 5,008 | `Millstone_anim_export_report.txt` |
| `Sludge` | `export/Sludge_anim.glb` | 702,668 | 6 | 3 | 6 | 3,872 | `Sludge_anim_export_report.txt` |
| `AshGuard` | `export/AshGuard_anim.glb` | 690,140 | 6 | 6 | 6 | 3,876 | `AshGuard_anim_export_report.txt` |

- 每个 glb 校验：1 个 skin（名 `<EnemyID>_Rig`，joints=骨数）；每动画 `t0=0`、时长与 `敌人动画设计.md` §3 ±0.05s 内（实测全精确）；全部非 `COL_*` 网格带 `JOINTS_0/WEIGHTS_0`，权重和=1（误差 0），≤2 影响/顶点；`COL_*` 不带蒙皮/材质保持 32 三角面；节点规范名（`PART_Weapon`/`PART_Cape`/`OVERLAY_Corruption_*`/`ANCHOR_weak` 等；主工程带后缀的 `ANCHOR_weak_AshGuard`、`*_CaptainXxx` 物体导出时按规范名写回）；**真实重导入一致**（骨架 1 个、骨数/动作数正确）。
- 采样：全部动画按 **30 fps 采样（`export_force_sampling`）、LINEAR 插值**，每个动画含 全部关节 × (translation, rotation, scale) 通道（rotation 为四元数，已做符号连续性处理，无翻转跳变）；`t0=0`，时长 = 目标时长（三段时间点见各 clip 说明）。
- 姿势预览（每资产 2 张，主工程摆放位置）：`previews/anim_<ID>_windup.png`（前摇末/蓄力）、`previews/anim_<ID>_strike.png`（出手/命中）。
- **代码侧接入任务清单与伪代码**：见 `docs/archive/TASK_enemy_stageB_multiskin.md`（基于现有 `ThreeTower` 的单角色 `SkinnedCharacter` 管线给出数据结构 / 修改位置 / 分步任务 T1–T8 / 自检清单）。
- 生成脚本（只读主工程、不保存）：`scripts/anim_rig_lib.py`（骨架/自动蒙皮/动作/NLA 导出/解析校验）、`scripts/anim_enemy_defs.py`（各资产骨架/蒙皮映射/锚点父级/clip 关键帧）、`scripts/build_enemy_anim.py`（`blender -b ThreeTowers.blend -P scripts/build_enemy_anim.py -- <EnemyID>`）。

### 26.2 通用结构（引擎侧必读）

- **骨架与关节**：`skins[0].joints` 为骨骼节点；根骨名 `root`（原点=地面中心）。静止姿态：模型坐标同阶段 A（原点=地面中心、正面 -Y / glTF +Z、缩放 1；导出时归零到原点）。
- **蒙皮权重**：刚性件单骨权重 1.0；躯干/四肢/覆盖层用「邻近骨逆距离混合」（最多 2 影响、权重和=1）；顶点数/三角面/顶点色 `COLOR_0`/材质与阶段 A 完全一致。
- **PART 可动件在阶段 B 改由骨骼驱动**（`_anim.glb` 播放动画时**不要**再按阶段 A 的 `PART_*` 枢轴程序驱动；节点名保留）：`PART_Sword`→`weapon` 骨（`arm_R_hand` 子骨）、`PART_Shield`→`arm_L_fore`（Knight 刚性子骨）；`PART_Weapon`→`weapon`、`PART_Cape`→`cape`（`chest` 子骨，三队长）；`PART_Mill`→`mill`、`PART_Arm_L/R`→`arm_L/R`（Millstone）；`PART_Ember_01..04`→`arm_R`/`chest`/`head`/`body`（AshGuard）。`Sludge` 无可动件（`Sludge_Core_Glow` 发光珠随 `body_up/body_low` 蒙皮）。
- **覆盖层**：`OVERLAY_*` 仍为独立节点且已蒙皮（随对应骨骼）；阶段 A 的隐藏/显示规则（破盾/亮灯/根须散落/淤泥壳退去等）仍由引擎按对象/节点名开关，未变。
- **锚点**：`ANCHOR_*` 仍为独立节点，但已**父级到对应关节节点**（glTF 层级：关节 → ANCHOR）。静止世界坐标与阶段 A 完全一致；播放动画时锚点世界坐标 = 关节世界矩阵 × 锚点局部矩阵（随骨骼运动，例如 `ANCHOR_sword_tip` 跟剑、`ANCHOR_fx_smoke` 跟右爪、`ANCHOR_weak` 跟胸）。引擎读取锚点应用**节点全局矩阵**（而非固定静态坐标）。映射：
  - `Knight`: `ANCHOR_sword_tip`→`weapon`, `ANCHOR_shield`→`arm_L_fore`, `ANCHOR_weak`→`chest`
  - 三队长（`CaptainMessenger/CaptainWarden/CaptainNightwatch`）: `ANCHOR_weak`→`chest`, `ANCHOR_fx_skill`→`root`, `ANCHOR_drop_orb`→`root`
  - `Millstone`: `ANCHOR_root_01/02/03`→`body`, `ANCHOR_fx_impact`→`root`
  - `Sludge`: `ANCHOR_glow_01/02`→`body_up`, `ANCHOR_glow_03`→`body_low`, `ANCHOR_fx_pool`→`root`
  - `AshGuard`: `ANCHOR_weak`（主工程 `ANCHOR_weak_AshGuard`）→`chest`, `ANCHOR_fx_smoke`→`arm_R`
- **原地约定**：所有 clip **无根节点水平位移（XY=0）**——移动/冲刺/滚动/跳跃的位移由代码按速度/跳跃参数驱动；垂直方向允许（`root`/`hips` 的 Z 位移用于呼吸浮动、下蹲、腾空预备、`Liberate` 下沉）；`Liberate` 的缩小用 `root` 骨的 scale 通道（Sludge 1.0→0.68、AshGuard 1.0→0.58；其余 clip scale=1）。`Millstone` 的 `Attack_Roll` 用 `root` 绕 X 轴 360° 原地滚动（位移由代码）；`mill` 骨（磨盘）在 `Idle_loop`/`Move_loop`/`Attack_Roll`/`Attack_Slam`/`Liberate` 中绕 Z 自转。
- **剪辑播放**：`Idle_loop` / `Move_loop` 首尾帧相同 → **循环**；其余 clip 为**一次播放**（播完保持末帧或切回 Idle，由代码）。两阶段加速示例：`CaptainMessenger.Skill_Charge` 冲刺段 1.0–1.5s、`Millstone.Attack_Roll` 滚动段 1.2–2.0s、`Sludge.Attack_Leap` 腾空段 0.9–1.4s、三段节奏（前摇/出手/后摇）见各 clip 备注与 `敌人动画设计.md`。
- `Captain*` 的 `Skill_Summon` 为**可选** clip（二阶段/召唤演出用），7 个 clip 已全部提供。
- `Shade` 无 `_anim.glb`（阶段 A `export/Shade.glb` 三变体 + shader 顶点摆动）。

### 26.3 骨架骨名

- **人形**（`Knight` 18 骨；三队长 19 骨 = 多 `cape`）：`root`, `hips`, `spine`, `chest`, `head`, `arm_L_upper`, `arm_L_fore`, `arm_L_hand`, `arm_R_upper`, `arm_R_fore`, `arm_R_hand`, `leg_L_upper`, `leg_L_lower`, `leg_L_foot`, `leg_R_upper`, `leg_R_lower`, `leg_R_foot`, `weapon`（+ `cape`）。`weapon` 父=`arm_R_hand`（握持武器骨）；`cape` 父=`chest`。
- **Millstone**（6）：`root`, `body`, `head`, `arm_L`, `arm_R`, `mill`（`mill` 父=`body`，磨盘轴心 (0,0,1.04)）。
- **Sludge**（6）：`root`, `body_low`, `body_up`, `head`, `arm_L`, `arm_R`。
- **AshGuard**（6）：`root`, `body`, `chest`, `head`, `arm_L`, `arm_R`。

### 26.4 Clip 表（名称 / 时长 / 类型 / 秒段备注）

**Knight（5）**
| clip | 时长 | 类型 | 说明 |
|---|---|---|---|
| `Idle_loop` | 3.0 | 循环 | 呼吸/微摆 |
| `Move_loop` | 1.2 | 循环 | 原地行走（腿 ±22°、臂反摆 ±13°、前倾 4°；位移由代码） |
| `Attack_Slash` | 1.4 | 一次 | 前摇 0.8s 举剑过顶后仰 → 出手 0.2s 下劈（`ANCHOR_sword_tip`/武器前锋扫过）→ 后摇 0.4s 收剑 |
| `Hurt` | 0.5 | 一次 | 后仰硬直（前摇可被打断） |
| `Death` | 1.2 | 一次 | 倒地/铠甲散落（角色死亡；铠甲散片由引擎/特效处理） |

**CaptainMessenger（7）**
| clip | 时长 | 类型 | 说明 |
|---|---|---|---|
| `Idle_loop` | 3.0 | 循环 | 呼吸/微摆 + 披风微飘 |
| `Move_loop` | 1.1 | 循环 | 原地行走（腿 ±24°、臂 ±14°）+ 披风摆动 |
| `Attack_Slash` | 1.2 | 一次 | 前摇 0.6s → 出手 0.2s 下劈 → 后摇 0.4s |
| `Skill_Charge` | 2.2 | 一次 | 前摇 1.0s 压低重心/剑收腰侧蓄力 → 冲刺 0.5s 前倾剑前指（1.0–1.5s，位移由代码直线冲）→ 后摇 0.7s |
| `Hurt` | 0.5 | 一次 | 后仰硬直 |
| `Death` | 1.5 | 一次 | 倒地/铠甲散落（露宝珠由引擎/特效） |
| `Skill_Summon` | 1.2 | 一次（可选） | 左右臂举武器向天召唤（二阶段），披风微扬 |

**CaptainWarden（7）**
| clip | 时长 | 类型 | 说明 |
|---|---|---|---|
| `Idle_loop` | 3.0 | 循环 | 呼吸/微摆 + 披风 |
| `Move_loop` | 1.1 | 循环 | 原地行走 |
| `Attack_Swing` | 1.3 | 一次 | 前摇 0.7s 权杖后摆/右转蓄力 → 出手 0.2s 横挥 → 后摇 0.4s |
| `Skill_WaterRing` | 1.8 | 一次 | 前摇 0.8s 权杖高举聚水 → 出手 0.5s 砸地（水圈/伤害由代码在 `ANCHOR_fx_skill` 生成）→ 后摇 0.5s 拔杖起身 |
| `Hurt` | 0.5 | 一次 | 后仰硬直 |
| `Death` | 1.5 | 一次 | 倒地/铠甲散落 |
| `Skill_Summon` | 1.2 | 一次（可选） | 举权杖向天召唤 |

**CaptainNightwatch（7）**
| clip | 时长 | 类型 | 说明 |
|---|---|---|---|
| `Idle_loop` | 3.0 | 循环 | 呼吸/微摆 + 披风 |
| `Move_loop` | 1.1 | 循环 | 原地行走 |
| `Attack_Thrust` | 1.2 | 一次 | 前摇 0.6s 长枪后收/右转蓄力 → 出手 0.2s 直线突刺 → 后摇 0.4s |
| `Skill_FireRing` | 1.6 | 一次 | 前摇 0.7s 俯身/枪尖朝下蓄力 → 出手 0.4s 横扫（周身火焰环由代码/特效）→ 后摇 0.5s |
| `Hurt` | 0.5 | 一次 | 后仰硬直 |
| `Death` | 1.5 | 一次 | 倒地/铠甲散落 |
| `Skill_Summon` | 1.2 | 一次（可选） | 举长枪向天召唤 |

**Millstone（6）**
| clip | 时长 | 类型 | 说明 |
|---|---|---|---|
| `Idle_loop` | 3.0 | 循环 | 僵立；上磨盘 `mill` 骨绕 Z 360°/3s；微幅呼吸 |
| `Move_loop` | 1.4 | 循环 | 原地沉重挪动（左右摇摆 ±3°；位移由代码）；磨盘 360°/1.4s |
| `Attack_Roll` | 2.5 | 一次 | 前摇 1.2s 蹲低收臂团成球 → 滚动 0.8s（1.2–2.0s）`root` 前滚 360°（位移由代码）→ 后摇 0.5s 展开站稳 |
| `Attack_Slam` | 1.8 | 一次 | 前摇 1.0s 右臂高举/后仰 → 砸地 0.3s 拍地（冲击波在 `ANCHOR_fx_impact`）→ 后摇 0.5s |
| `Hurt` | 0.6 | 一次 | 身躯晃动（体型大，硬直弱） |
| `Liberate` | 4.5 | 一次 | 解放演出：三团根须逐团散落（`OVERLAY_Roots_01..03` 依次隐藏，代码/演出）→ 傀儡塌坐下垂头 → 磨盘恢复转动加速（`mill` 0→360°）→ 风车转起（场景侧） |

**Sludge（6）**
| clip | 时长 | 类型 | 说明 |
|---|---|---|---|
| `Idle_loop` | 3.0 | 循环 | 泥团起伏蠕动（3 发光点明暗由引擎驱动） |
| `Move_loop` | 1.4 | 循环 | 原地泥团拖行（位移由代码；地面泥迹由引擎） |
| `Attack_Fling` | 1.5 | 一次 | 前摇 0.8s 聚泥隆起/右臂后举 → 甩出 0.3s 泥团甩向身前（`ANCHOR_fx_pool`）→ 后摇 0.4s |
| `Attack_Leap` | 2.0 | 一次 | 前摇 0.9s 下蹲蓄力 → 腾空 0.5s（0.9–1.4s，位移由代码）伸展举臂 → 砸地 0.3s（`ANCHOR_fx_pool`）→ 后摇 0.3s |
| `Hurt` | 0.5 | 一次 | 泥壳震裂后缩 |
| `Liberate` | 4.0 | 一次 | 解放演出：`OVERLAY_SludgeShell` 退去（隐藏，代码）→ 泥体收拢下沉缩小（`root` Z −0.48、scale→0.68）→ 缩成温和水光（水蓝 `#3B7FC4`，引擎水光球） |

**AshGuard（6）**
| clip | 时长 | 类型 | 说明 |
|---|---|---|---|
| `Idle_loop` | 3.0 | 循环 | 半悬浮上下浮动 ±0.07m；余烬火星点随骨骼漂移；裂隙明灭由引擎按 `M_Accent` |
| `Move_loop` | 1.2 | 循环 | 原地漂浮逼近（前倾 8°；位移由代码） |
| `Attack_Swipe` | 1.5 | 一次 | 前摇 0.7s 聚黑雾/右爪后举、身体右转 → 挥出 0.3s 爪扫过身前（黑雾特效自 `ANCHOR_fx_smoke` 起飞）→ 后摇 0.5s |
| `Attack_Extinguish` | 1.3 | 一次 | 前摇 0.6s 转向灯座/右爪高举后收 → 挥黑雾 0.4s 扑向灯座（`ANCHOR_lamp_flame_*`；熄灯由代码）→ 后摇 0.3s |
| `Hurt` | 0.5 | 一次 | 身形一缩（后仰） |
| `Liberate` | 4.0 | 一次 | 解放演出：黑雾散尽（`OVERLAY_AshShield` 隐藏，代码）→ 身躯收拢下沉缩小（`root` Z −0.55、scale→0.58）→ 缩成一盏暖黄灯（引擎替换/叠加暖黄灯与烽火点亮） |

### 26.5 与阶段 A 接口的差异总结（引擎接入注意）

1. `_anim.glb` 复用阶段 A 的节点名/材质/覆盖层/锚点/碰撞规范，但**新增 skin 与 animations**；加载时应走 §25 的蒙皮渲染路径（静态 glb 继续走原路径）。
2. 锚点从「静态空物体」变为「挂在关节下的子节点」——静止位置不变，播放中随骨骼移动，**读取必须用节点全局变换**（不能缓存阶段 A 的静态坐标）。
3. `PART_*` 在 `_anim.glb` 中已改为骨骼驱动（见 26.2），阶段 A 的程序驱动代码对蒙皮版本应禁用或忽略（骨骼已带动它们）；`OVERLAY_*` 可见性开关仍按节点名。
4. 无水平根位移；`Death`/`Liberate` 的倒地/缩小已包含在骨骼/root 位移与缩放中，玩法在 clip 结束后再切换状态/替换模型即可。
5. 阶段 A `deliver/Enemy_*` 查看副本（静态）与 `export/<ID>.glb` 均保持有效，可继续用于对比/回退。


### 26.6 补充说明：独立玩法道具包（外挂资产接口，非冻结资产；G5–G7 落地）

> 以下为玩法侧在冻结资产之外新增的「独立玩法道具包」接入约定，**不修改、不重新导出** `export/` 下任何既有 glb，也不改动本规范既有 § 编号。

1. **位置与文件**：`资源/模型/Gameplay/` 下 4 个原创 glb（`village_outdoor.glb`、`extra_s1_props.glb`、`extra_s4_wind.glb`、`extra_s5_water.glb`）与 `manifest.json`（精确枢轴/锚点/交互点清单）、`CREDITS.md`、可复现生成脚本 `scripts/build_gameplay_assets.py`。
2. **节点命名沿用本规范**：`PART_*`（可动件）/ `OVERLAY_*` / `COL_*`（碰撞）/ `ANCHOR_*`（锚点）；道具包专属节点统一加 `GP_` 前缀（如 `PART_GP_S5_SideBridge`、`COL_GP_House_01`、`ANCHOR_GP_Terrace_01`、`GP_Smile_NPC_Chief_`），不与冻结资产重名。
3. **坐标约定**：manifest 中坐标已是**引擎 Z-up 世界坐标**；道具包顶点烘焙在世界坐标、节点平移为单位阵，因此引擎侧的 `ItemVisual::place` 等价于世界偏移量（用于按地形抬升），`PartPose.delta` 为世界左乘矩阵。
4. **场景归属**：`world.h` 的 `gameplayPacks()` 声明 `{assetId, file, scene, sceneGroup}`，`gameplayPacksForScene(sceneId)` 返回该场景的包；`GameSession` 加载场景时追加 `loadGlb` 进同一 `Scene` 的对应 `sceneGroup`，渲染 `assetId` 形如 `"GP:village_outdoor"`（**不是场景 id**，显隐/位姿下发须用节点真实 `assetId`，见 `nodeAssetId_`）。
5. **碰撞与锚点**：`COL_GP_*` 在加载后并入 `CollisionWorld`；`ANCHOR_GP_*` 与原生锚点同样参与 `anchorPosition` 解析；`scanSceneWithGameplayPacks` 把原生 GLB 与该场景全部道具包的 anchors/partNodes/overlayNodes/meshNodes/colMeshes 合并扫描，供谜题/目标/清单校验共用。
6. **清单数据**：`GameSession` 通过 `village_data.h/.cpp` 读取 `manifest.json` 的 `village` / `s1` 段（房屋、NPC 五部件与笑脸节点、宝箱与铰链、梯田水/干/绿/底节点、练习场三件套与火靶、室外可燃点、厚藤节点、`interactRadius`），并在 `init` 用合并扫描做启动内容校验（失败只关闭村庄恢复/收集，不阻断启动）。
7. **坡地抬升**：清单 z 与高度图在坡地最多相差约 1m，运行时按 `terrain.heightAt` 计算整体抬升组（`villageLifts_`）经 `ItemVisual::usePlace` 下发，铰链与交互点同步抬升。
8. **存档兼容**：道具包进程写入存档 v3（新增 `heartShards` 与 `progress.chests`），旧 v1/v2 存档按默认值迁移读取。
9. **材质色（`baseColorFactor`）**：`scene.cpp` 读取材质 `baseColorFactor` 并在不透明 / 阴影 / 透明 pass 乘入 `uTint`（`DrawItem::baseColor`）；未设置的材质由 cgltf 填 1.0，冻结资产（全部使用 `COLOR_0`）输出逐像素不变。独立道具包只有 `NORMAL,POSITION`，其配色全部来自材质色（线性 RGB）。
10. **蒙皮贴图图集与贴图 alpha**：蒙皮 glb 内嵌图多于 1 张时（如 VRoid 村民 15 张 ≤512px），以最大图为 cell、`grid = ceil(sqrt(n))` 拼成单张 `GL_SRGB8_ALPHA8` 图集（`GL_TEXTURE_MAX_LEVEL = 5`、`CLAMP_TO_EDGE`、cell 内边缘延展），按材质 `baseColorTexture` 把 UV 映射进 cell，无贴图材质 `texture = 0`；主片元着色器在 Lit 且 `uUseTex = 1` 时取贴图 alpha，MASK 裁剪 / BLEND 混合为 `vColor.a * texAlpha * uOverlayAlpha`（BLEND 且有贴图的项走透明 pass、不投不透明阴影）。
11. **蒙皮 NPC 接口**：`ItemTag::Npc`（按 `showBuildings` 显隐，不计入敌人索引 / 覆盖层 / 相机遮挡）与 `SkinnedInstance::isNpc`；`loadSkinned(..., bool isNpc)`。村民模型在 `资源/模型/Gameplay/villagers/<id>.glb`（6 个 CC0 VRoid 角色，`scripts/merge_vroid_anim.py` 合并 `anim_ual` / `anim_miko`，clip：`idle_loop / idle_fold_loop / idle_lantern_loop / walk_loop / talk_loop / wave`；仅 `J_Bip_C_Hips.position` 按 `hipsHeight / 0.887` 缩放、删除 morph targets）。`manifest.json` 的 `village.npcs.<名>` 用 `model / idleClip / yaw / foot / smileNode / footAnchor`（有 `model` 时 `partPrefix` 与颈 / 肩锚点可省略）；`GameSession` 在 `tickVillage` 写 `place / yaw / visible` 并按 `VillageNpcActor::desiredClip()` 切 clip；`GP_Smile_NPC_*` 用 `ItemVisual::usePlace` 跟随脚底。
12. **蒙皮羊（P4）**：`village.beaconReliefSheep` 为 3 只 `third_party/majo/ani_sheep.glb`（CC0，16 关节，clip 含 `…|Idle`）；`ItemTag::Npc`、`sceneGroup 0`，`clean[2]`（烽火塔解放）后显示并播 Idle。
13. **第三方 CC0 来源**：`资源/模型/Gameplay/third_party/majo/`（21 个 CC0 模型 + `SOURCES.json`，`scripts/sync_majo_assets.py` 同步、`scripts/majo_lib.py` 导入重着色）；全部来自 majo-no-tabitabi 仓库 `assets/models`，许可与原始来源逐项记录在 `SOURCES.json` 与 `CREDITS.md`。

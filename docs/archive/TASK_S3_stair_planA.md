# 任务交接：S3 烽火塔内部 — 顶层楼梯口按「方案 A」修正

> 写给下一个窗口的 AI。工作目录：`D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers\`。
> 结论先行：**只改 S3 场景的塔顶楼梯口实现（保留完整平台、只留最小楼梯井口并做收口/护栏），不要重做其它场景，也不要改外部 9 个 glb。**

## 0. 用户原话与需求理解
- 用户原话（现象）：“这个模型楼梯错误”——截图里 S3 塔顶平台完整盖在井道上，螺旋楼梯到顶（z=36）被平台板挡住，玩家上不去。
- 用户澄清：“我的意思是楼梯通往顶层的路被封住了，怎么上去；不是把上面的平台直接清除”。
- 用户选择：**方案 A**。
- 方案 A 定义（必须遵守）：
  1. 塔顶平台保持**完整圆形 r10**（不删平台、不做大扇形缺口）；
  2. 只在螺旋梯真正到达平台的落点开一个**最小净高所需的楼梯井口**，并做“正常楼梯口”的收口：洞口边缘加石质收边/矮护栏/端柱，落点（270°）保持敞开可上人；
  3. 碰撞体与可视几何一致地留出同一井口，路径检查、净高与支撑全部通过；
  4. 不能把“开井口”做成“清掉一大块平台”的观感。

## 1. 当前工作区基线（上一轮已改，必须在此基础上继续）
上一轮已经把粗折面楼梯改成光滑坡面并开了大扇形口（208°..270°、r4.7..8.0），需要按方案 A 收敛为最小井口 + 收口。
当前 `scripts/build_scene_beacon.py` 关键状态：
- 场景/集合：`Scene_Beacon`、`Scene_Beacon_Interactive`、`Scene_Beacon_Props`、`Scene_Beacon_Overlay_Corrupt`、`Scene_Beacon_Collision`、`Scene_Beacon_Anchors`；主体前缀 `WB_`，对象名唯一（内部段 `BeaconInt`、锚点后缀 `_Beacon`）。
- 关键常量：`R_IN=4.8, R_OUT=8.0, PLAT4=32.8`；`ROUTE_R=7.28, FLAT_R=7.0`；`LAMP_POS` 半径 **8.4**；`ANCHOR_checkpoint_Beacon_04 = (0.8,-5.5,36.0)`。
- `RAMP_SPANS`：三圈各 `(-90..150, 9k→9k+6)`、`(195..270, 9k+6→9k+9)`；第四圈 `(-90..42, 27→32.8)`、`(198..270, 32.8→36)`。`turn_z(k,a)` 给高度。
- `WB_Spiral_Ramp`：6° 细分光滑螺旋坡面（`add_ramp_seg`，厚 0.35）+ 外缘护缘 r7.74..8.0（顶 +0.08）+ 防滑横条（r 4.9..7.1，每 1.4m，尺寸 2.2×0.095×0.036）。**保留不动。**
- `WB_Stair_Rail`：沿坡面的螺旋扶手+立柱+层平台内弧栏杆。**保留。**
- `WB_Shaft_Walls`：弧环 r8..9，z 0..**35.45**（顶板下方），门窗同前；`WB_Shaft_Bands` z=(9,18,27)。**保留。**
- `WB_Top_Floor`（当前按上轮方案拆 3 件，用 2-3cm 缝隙防 AO 烘焙自遮挡；必须保持这种不贴合写法）：
  - `add_disc(0,0,35.5,35.99, 4.67, 16)` 中央圆盘
  - `add_arc_ring(4.70, 7.99, 35.5,35.99, 270.0, 568.0, 24)` 中环（缺口角度 208..270）
  - `add_arc_ring(8.01, 10.0, 35.5,35.99, 0,360, 24, closed=True)` 外环
- 碰撞（`build_collision`，总 398/400）：
  - `COL_Floor_Entry` 6 面（`add_flat_pyramid(-8..8,-8..8,0,0.45)`）
  - `COL_Spiral` 240 面 = `col_wedge_list()` 40 个 6 面楔体（三圈：5×48°坡道+平台+3×25°坡道；第四圈：6×22°坡道+3×52°平台/缺口平面+4×18°坡道）
  - `COL_Wall_Inner` 32（4 边筒 apothem 8.0..8.4，z0..36）
  - `COL_Railing` 40（5 边筒 apothem 4.6..4.9，z -0.1..36）
  - `COL_Floor_Top` 50 = 中央六边形 r5.2 (10 面) + 2 环扇（270..420、420..570，r4.5..10，各 14 面）+ 西南悬挑台 2 个四边形（206..237、237..268，r8..10，各 6 面）
  - `COL_PART_BeaconInt_Vine_01..03` 各 8 面；`COL_PART_BeaconInt_Bridge_Beam` 6 面
- 路径 `PATH_ROUTES`：`route_to_landing(k)`（step 10°，坡面 r=7.28，平台 r=7.0）；`route_to_top(stop_at_near)`：三整圈 → 第四圈坡道到 42° → 平台点 57/120/183 (r=7.0) → 第四圈坡道 198..270（末点钳到 269.2°）→ `(0,-5,36)` → `(0,0,36)`。
- 上一轮验收结果（基线）：10/10 通过；`export/scene_beacon.glb` 2,059,896 B；59 网格+30 锚点；21,930 三角面 = visible 19,040（WB 14,424 + PART 4,172 + PROP 444）+ overlay 2,492 + collision 398；4 材质；最大路径坡度 19.3°，碰撞坡度 28.34°，碰撞/可视高差 0.076m。**visible 预算余量仅 960 面，新增几何务必 ≤ ~500 面。**

## 2. 按方案 A 要做的修改

### 2.1 几何（`scripts/build_scene_beacon.py` → `build()` 内 `WB_Top_Floor` 等）
1. 把井口角度从 `208..270` 收窄到**满足净高所需的最小范围**：建议 **209°..270°**。
   - 验算：顶板底 z=35.5；第四圈坡道 `z(a)=32.8+3.2*(a-198)/72`；a=209° 时 z=33.289，净高 35.5-33.289 = **2.21m**（玩家高 1.7m）。再小（如 206°）净高不足，故 209° 是合理最小值。
   - `WB_Top_Floor` 中环改为 `add_arc_ring(4.70, 7.99, 35.5, 35.99, 270.0, 570.0, 24)`（270°..570°=210°？注意：570=210，即中环覆盖 270→360→210，缺口 210..270；若要 209..270，则终点应为 `569.0`（=209°+360））。**推荐：缺口 209°..270°，中环 `270.0 → 569.0`，segs 24。**
   - 保留中央圆盘 r4.67、外环 r8.01..10（保持 2-3cm 缝，避免 Cycles AO 烘焙在贴合处出 0/NaN；上一轮已验证：贴合的共面接触会导致 Col_AO=0 的暗斑）。
   - 视觉井口 = r≈4.7..8.0 × 209°..270°（约 60° 弧），是正常“弧形楼梯井口”，不是大扇形挖空：外环 r8..10 与中央 r<4.7、以及 270° 以东/209° 以西平台全部保留。
2. 给井口做收口（加到现有 `WB_Top_Parapet` 或 `WB_Stair_Rail` 的几何里，不新增主体对象，避免改 BODY_NAMES/expected_counts）：
   - 内弧矮护栏/石栏：r≈4.72，角度 209°..270°，高约 0.9m（扶手管 + 立柱，风格同 `WB_Stair_Rail`；或 0.25m 高石质收边 + 0.9m 扶手）。
   - 209° 径向边矮栏：从 r4.72 到 r8.0，角度 209°，高 0.9m（防止从平台北侧跨入井口）。
   - 270° 到达边保持敞开（楼梯出口），只在 r4.72 与 r7.9 两端加端柱；在 270° 沿 r4.8..8.0 加一条薄石质门槛条（z 35.99..36.03，宽 0.18m 径向）作楼梯与平台的收口过渡。
   - 所有新增几何控制在 ~100–250 三角面内（visible 余量 960）。
3. 其它不动：`WB_Spiral_Ramp`、`WB_Stair_Rail` 原螺旋段、`WB_Shaft_Walls(z≤35.45)`、`WB_Shaft_Bands`、`PART_*`、`OVERLAY_*`、`ANCHOR_*`（含 lamp r8.4、checkpoint_04 (0.8,-5.5,36)）保持现状。

### 2.2 碰撞（同文件 `build_collision`）
- `COL_Floor_Top` 改为匹配井口 209°..270°：
  - 中央六边形 r5.2（10 面）保留（覆盖中心与 209..270 内圈；其顶点 210/270 处轻探入井口属薄刃，可接受）。
  - 2 环扇：`270..420` 与 `420..570`（570=210），每扇 8 顶点（内 r4.5 2 点 + 外 r10 6 点 @30°）+ apex，各 14 面 → 28 面；覆盖 270..360..210 的 r4.5..10。**若把井口改为 209..270，可让第二环扇终点取 570（210°）**，209..210 这 1° 的楼板碰撞缺口在平台边缘、路径不经过（如不放心可改 569，但要确认与可见中环 569 一致；推荐碰撞与可见统一为 569/570 中取一致值，且注意 270° 接缝：环扇从 270° 起，路线在 269.2° 由坡道楔体覆盖、270° r5 由中央六边形顶点覆盖，已通过基线验证）。
  - 外环悬挑台（r8..10）两段四边形改为 `(209..240)`、`(240..270)`（各 6 面，`add_flat_cone` 四顶点）。**不要用单段 209..270 四边形**：内弦会内凹到 r<8 压到坡道上方（上一轮踩过）。当前 `(206..237),(237..268)` 必须改成 `(209..240),(240..270)`；或若井口取 209..270 则 ledge 用 `(209..240),(240..270)`。
  - 面数保持：10 + 28 + 12 = 50；碰撞总计 398/400 ≤400。
- 不改其它 COL；若测试失败按日志微调。

### 2.3 SPEC 文本（同文件 `SPEC` 的 `report_intro/report_body/report_notes`）
- 空间布局：塔顶平台描述改为“完整 r10 平台，南侧 209°..270° r4.7..8.0 为最小弧形楼梯井口（净高 2.21m），井口内弧与 209° 边设收口矮栏、270° 为楼梯到达口（门槛+端柱）”。
- 碰撞说明：`COL_BeaconInt_Floor_Top 50 面（中央六边形+2 环扇 270°..570°+西南悬挑台两段 209°..270°，楼梯井口 209°..270° 无碰撞）`。
- 其它数字（三角面、预算）以最终 finalize 报告为准回填。

### 2.4 重新构建 / 验收（后台 Blender 命令）
```
& "D:\SteamLibrary\steamapps\common\Blender\blender.exe" -b "D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers\ThreeTowers.blend" -P "D:\...\scripts\build_scene_beacon.py"
& "D:\SteamLibrary\steamapps\common\Blender\blender.exe" -b "D:\...\ThreeTowers.blend" -P "D:\...\scripts\finalize_scene_beacon.py"
```
- 日志是 UTF-16（PowerShell `*>` 重定向），用 Blender 自带 python 读 `rb` + `decode("utf-16", errors="replace")` 过滤 `[OK]/[FAIL]/OVER/Traceback`。
- 必须确认 finalize 输出：10 项验收全部通过（10/10）、visible ≤20,000、overlay ≤4,000、collision ≤400、路径全 OK、无 `.001`/命名问题、GLB 解析/真实重导入一致。
- 建议自检脚本（放临时目录，不提交）：从 blend 加载 `Scene_Beacon`，对 `SPEC["PATH_ROUTES"]` 沿路线 0.35m 采样做 `combined_bvh(cwalk)` 向下 raycast（`origin=z+1.0, dist=2.4`）与 visible BVH 对比，确认 missing=0、max|Δz|≤0.10、最大碰撞坡度≤30°、WALKABLE_SUPPORT 全部有支撑、顶层净高检查：沿第四圈坡道 198°..270° 在 r=6.4/7.28 采样向上 raycast 至顶板底，确认净高 ≥2.0m（井口段无遮挡）。
- 视觉自检（临时渲染）：顶视（看井口是合理弧形楼梯口而非大缺口）、入口/内部视角（看到光滑螺旋坡面+防滑条+护栏+到达口）、从井口向上/向下看无穿模与封堵。渲染时临时隐藏 `Scene_Beacon_Overlay_Corrupt`、`Scene_Beacon_Collision`、`ScenePreview_Rig_Beacon`。

### 2.5 同步交付与文档（全部要更新到与最终结果一致）
1. `deliver/S3_Beacon/`：
   - `S3_Beacon.blend`：重新生成“单场景副本”。做法：后台 Blender 打开主 `ThreeTowers.blend`，删掉除 `Scene_Beacon` 外所有 scene（`bpy.data.scenes.remove`），`bpy.context.window.scene = scn`，给 `PV_Cam` 设入口机位（location (0,-7,1.6) 看向 (0,2,2.6)，lens 16，scn.camera=cam），`bpy.data.orphans_purge(do_recursive=True)`，`bpy.ops.wm.save_as_mainfile(filepath=deliver/S3_Beacon/S3_Beacon.blend, copy=True)`。验收日志应显示 `remaining scenes: ['Scene_Beacon'] objects: 92`（89+3 预览灯架）。
   - `previews/`：复制新生成的 `previews/scene_beacon_*.png`。
   - `scripts/`：复制 `build_scene_beacon.py`、`finalize_scene_beacon.py`、`scene_lib.py`。
   - `README.md`：更新三角面/GLB 大小/碰撞面数/井口与收口描述/关键检查数值。
2. `scripts/PROGRESS.md` 的“内部场景 S3 烽火塔内部”小节：更新面数、碰撞（398 面明细）、空间（209°..270° 井口+收口护栏+净高 2.21m）、验收数值与修复记录。
3. `OPENGL_AI接入规范.md`：
   - 顶部“更新（2026-12-17，新增 S3/S5/S6…”块里 S3 的字节数/三角面数；
   - §14.1 表（文件大小、三角面）；
   - §14 空间布局描述（完整平台 + 最小井口 209°..270° + 收口矮栏/门槛、净高）；
   - §14.4 碰撞表（Spiral 240/40 楔体、Floor_Top 50 面带 209..270 井口、其余同前）与验收数值；
   - §14.5 锚点不变（lamp r8.4 坐标 ±5.939、checkpoint_04 (0.8,-5.5,36) 已在文档中）。
4. 注意：`PROGRESS.md`、`OPENGL_AI接入规范.md`、`deliver/S3_Beacon/README.md` 均为 UTF-8，用 Python `io.open(...,encoding="utf-8")` 改（PowerShell 默认编码会毁中文）。

## 3. 验收/完成标准（DoD）
- 顶层平台 = 完整 r10 圆形平台，只在南侧有一个弧形楼梯井口（约 60° 弧 × 3.2m 宽），边缘有收口矮栏/端柱/门槛，270° 到达口可正常走上去；
- 沿楼梯到塔顶的净高 ≥2.0m（209° 处 ≈2.21m），无穿模、无碰撞封堵；
- 5 条路径全部通过，最大碰撞坡度 ≤30°，碰撞/可视最大高差 ≤0.10m，关键锚点有支撑；
- `scene_beacon.glb` 重新导出（预计约 2.06MB，可见面 ~19.1k，碰撞 398），10/10 验收通过，GLB 解析+真实重导入一致；
- `deliver/S3_Beacon/`（blend/previews/scripts/README）、`scripts/PROGRESS.md`、`OPENGL_AI接入规范.md` §14 全部与最终数值一致。
- 不要改动 S1/S2/S4/S5/S6 场景与外部 9 个 glb；完成后向用户简短汇报新数值与查看路径（并提醒在 Blender 里重新打开 `deliver/S3_Beacon/S3_Beacon.blend` 或主 `ThreeTowers.blend`）。

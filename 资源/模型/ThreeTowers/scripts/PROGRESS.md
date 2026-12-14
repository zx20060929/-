# 《三塔之村》Blender 进度交接 (ThreeTowers)

> 更新: 2026-12-14　Blender 5.3.1 (MCP 直连)　工程: `ThreeTowers/ThreeTowers.blend`
> 工作目录: `D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers\`

## 目录
- `scripts/build_terrain.py`　地形生成（幂等，已验收）
- `scripts/build_beacon_tower.py`　烽火塔（第 1–4 轮 + 材质加强，已验收）
- `scripts/finalize_beacon_tower.py`　烽火塔验收+导出+重导入校验
- `scripts/build_windmill.py`　风车磨坊（第 1–4 轮）
- `scripts/finalize_windmill.py`　风车磨坊验收+导出+重导入校验（第 5 轮，8/8 通过）
- `scripts/build_watermill.py`　水车磨坊（第 1–4 轮，已验收）
- `scripts/finalize_watermill.py`　水车磨坊验收+导出+重导入校验（第 5 轮，8/8 通过）
- `scripts/build_windwatch.py`　风语哨垒（风之堡垒，第 1–4 轮，已验收）
- `scripts/finalize_windwatch.py`　风语哨垒验收+导出+重导入校验（第 5 轮，8/8 通过）
- `scripts/build_tidegate.py`　潮闸堡（水之堡垒，第 1–4 轮，已验收）
- `scripts/finalize_tidegate.py`　潮闸堡验收+导出+重导入校验（第 5 轮，8/8 通过）
- `scripts/build_emberhold.py`　余烬岗（火之堡垒，第 1–4 轮，已验收）
- `scripts/finalize_emberhold.py`　余烬岗验收+导出+重导入校验（第 5 轮，8/8 通过）
- `scripts/build_grass.py`　草地精致化（草纹理 + 地表草色重绘 + 立体草/野花/芦苇 + 风摆 GN + `export/terrain_grass.glb`）
- `scripts/build_water.py`　河流动画（水纹理 + `River_Water` 水面网格 + 双层 UV 滚动材质 + 波浪 GN + `export/river_water.glb`）
- `scripts/render_river_animation.py`　俯瞰整条河 8s 循环预览渲染（`blender -b ThreeTowers.blend -P`）
- `scripts/lighting_preset.py`　统一预览灯光/环境预设（影棚渐变天光 + 暖主光/冷补光/暖轮廓光三点日光 + 影棚径向渐变哑光地面 + EEVEE 64 采样/光线追踪 + 户外天空渐变）
- `scripts/rerender_scene_previews.py`　场景总览图重渲（terrain_oblique_south / overview_three_assets / overview_all_landmarks）
- `terrain/` `previews/` `export/`　输出

## 已完成
### 地形（第 2 节，全部通过）
- 输出: `terrain/terrain_height_1025.png`(16bit) `terrain_splat_1024.png` `terrain_grassmask_512.png` `terrain_meta.json` `export/terrain_preview.glb`
- 预览: `previews/terrain_top_heightmap.png` `terrain_oblique_south.png`
- 地标(平台, 米): 麦溪村(0,0,10 R30)、风车磨坊(-45,25,12 R10)、水车磨坊(32,-14,10.5 R9)、烽火塔(20,115,60 R8)、余烬岗(55,95,36 R14)、风语哨垒(-110,80,32 R18)、潮闸堡(78,-98,6 R14)
- 已知冲突: 麦溪村 R30 与水车磨坊 R9 圆重叠 4.07m → 水车磨坊优先（村内排除重叠区后高差 0.014m）；河宽 7.0~8.1m；水车磨坊距河中心线 14.0m，地面高出水面 2.33m。

### 烽火塔 BeaconTower（5 轮全完成 + 材质加强，8/8 验收通过）
- 脚本 `build_beacon_tower.py`（round 4 状态，含材质加强），`CFG["place"]=(20,115,60)`，正门朝 -Y
- 集合: `BeaconTower`(18) `BeaconTower_Overlay_Corrupt`(4) `BeaconTower_Collision`(3) `BeaconTower_Anchors`(4)
- 面数: 本体 5826/6000，覆盖层 1860/2000，碰撞 92；材质 6: M_Stone M_Wood M_Roof M_Accent M_Seal(Emission #D9742B, 强度0) M_Corrupt
- PART_Brazier/PART_Fuel 原点相对 (0,0,17.6)；SEAL_Fire 相对 (0,-2.87,4.0)
- 锚点: ANCHOR_seal(0,-2.87,4) ANCHOR_flame(0,0,18.8) ANCHOR_door_enter(0,-4.46,0) ANCHOR_top_cam(-4.6,-4.6,19.2 对准塔顶)
- 导出: `export/beacon_tower.glb` (764,136 B, 29 节点, 7778 三角面), 报告 `export/beacon_tower_export_report.txt`
- 导出方式: 临时把建筑归零到原点导出（glb 内原点=地面中心，引擎放到 (20,115,60)），导出后还原场景位置。

### 风车磨坊 Windmill（5 轮全完成，8/8 验收通过）
- 脚本 `build_windmill.py`（round 4 状态），`CFG["place"]=(-45,25,12)`，正门朝 -Y
- 导出: `export/windmill.glb` (771,152 B, 32 节点 = 28 网格 + 4 空物体, 7870 三角面), 报告 `export/windmill_export_report.txt`；GLB 解析与现场真实重导入均一致
- 导出方式同烽火塔: 临时把建筑归零到原点导出（glb 内原点=地面中心，引擎放到 (-45,25,12)），导出后还原场景位置
- 第 5 轮修复: `Geo.add_lathe` 支持首尾点相同的封闭环 profile（共用首尾环顶点），门环不再是重复顶点接缝（Windmill_DoorIron 非流形边 0；面数不变）
- 集合: `Windmill`(19: 11 主体 + 8 PROP_) `Windmill_Overlay_Corrupt`(4) `Windmill_Collision`(5) `Windmill_Anchors`(4)
- 面数: 本体+道具 5974/6000；覆盖层 1808/2000（余量 192）；碰撞 88（不计）；材质 6: M_Stone M_Wood M_Roof M_Accent M_Seal(Emission #2E9C8B, 强度0) M_Corrupt
- 第 4 轮覆盖层（独立对象, M_Corrupt, 原点=建筑地面中心）: OVERLAY_Roots_Blades(864, 每条叶臂外侧1/3根团+中段捆缚+纵根, 已按静止姿态转45°) OVERLAY_Roots_Tower(432, 6条地面→塔身) OVERLAY_Roots_Door(192, 4条封门) OVERLAY_Crystals_Base(320, 4簇×5根, 石基顶面)
- 锚点: ANCHOR_Windmill_seal(0,-3.08,4.9 朝-Y) ANCHOR_blade_hub(0,-1.5,12.5) ANCHOR_Windmill_door_enter(0,-4.96,0) ANCHOR_fx_flour(2,0,1)
- 注意: 同工程已有烽火塔占用 `ANCHOR_seal` `ANCHOR_door_enter` `COL_Tower` 全局名, 风车改用带 Windmill 的锚点名(仍以 ANCHOR_/COL_ 开头, 无 .001 后缀)；后续水车锚点也需避开同名
- 碰撞: COL_Windmill_Tower(圆台 r4.0→2.3 z0..11) COL_Stairs(盒 x2.75..7.85 y±0.66 z0..5.5) COL_Props_West/East/Cart(3盒)
- 预览: `previews/Windmill_r4_clean_{front,side,three_quarter,top}.png` `Windmill_r4_corrupt_{...}.png` `Windmill_r4_detail_corrupt_{door,blades,base,tower}.png` `Windmill_r4_placed_on_terrain.png`
- 第 3 轮材质/细节对象与关键检查见下（仍有效）
- 对象: Base(16? 见脚本) Tower StoneBand DoorFrame Door DoorIron StairDoor Stairs PART_Cap(风帽+尾梁+爬梯, 原点(0,0,11) 轴Z) PART_Blades(叶片+轮毂, 原点(0,-1.5,12.5) 轴Y, 静止姿态转45° X形, 帆面局部 y=-2.40 前伸) SEAL_Wind(212面, 三道向内旋涡弧线+中心点) PROP_Sack_01..04 PROP_Barrel_01/02 PROP_Millstone PROP_Cart
- 车轮帆: 4片同构木框+格栅(3纵条+12横档, 4×13格)；帆布绷在格栅后(第 0 上、1 +X 两片, 米白 #EFE6D0, 带褶皱+6 道绑绳)；另两片裸框+根部帆布卷
- 关键检查: 叶片全旋转范围到塔身/风帽最小间隙 0.512m、到正门石框前向 0.085m；PART 旋转测试 PASS；窗 3 个布尔凹槽 0.15
- 预览: `previews/Windmill_r3_*.png`（含 far_silhouette 与 placed_on_terrain）

### 水车磨坊 Watermill（5 轮全完成，8/8 验收通过）
- 脚本 `build_watermill.py`（第 1–4 轮合写）+ `finalize_watermill.py`（第 5 轮），`CFG["place"]=(32,-14,10.5)`，正门朝 -Y，河/水轮在 +X 侧；地面高程已射线校验=10.5，R9 平台内平整
- 集合: `Watermill`(27: 20 主体 + 7 PROP_) `Watermill_Overlay_Corrupt`(5) `Watermill_Collision`(3) `Watermill_Anchors`(6)
- 面数: 本体+道具 6344/8000（余量 1656）；覆盖层 1060/2500（余量 1440）；碰撞 72（不计）；材质 6: M_Stone M_Wood M_Roof M_Accent M_Seal(Emission #3B7FC4, 强度0) M_Corrupt
- 对象: StoneWall(石砌一层 z0..2.6) UpperWall(白灰二层 2.6..5.2) Gables(山墙三角) TimberFrame(半木深色梁：角柱/地梁/顶梁/竖柱/斜撑/山墙系梁+中柱+斜梁) Roof(脊高8/檐口外挑0.6/沿X屋脊/7道瓦片条带+博风板+脊瓦) Chimney(-X山墙外 x=-5.38, 顶9.2) DoorFrame Door(1.6×2.3 拱门底0.30) DoorIron(铁条+闭合环门环) Steps(两级石阶) Balcony(小阳台+栏杆) BalconyDoor(0.9×1.85) Windows(2窗 + 深色窗芯/窗棂/窗台) Flume(宽1深0.6, X 7.9..12.0, 渠首底高6.5, 3°) FlumeIntake(渠首石进水口 x12..12.7) FlumeSupports(4组A字架 x=8.4/9.6/10.8/12.0, 落点按地形实测高度) Pool(6×3 池底-0.8 池壁+0.2)
- PART_Wheel(632面): 原点=(6.6,0,3.4) 轴X，直径6 宽2，16桨板 0.8×2×0.12，8辐条，两侧木框环 r2.66..2.84 @x±0.93，轮毂+轴(x4.8..7.9 穿入+墙)
- PART_Sluice(352面): 原点=(11.1,0,6.45) 闸板底部中心，+Z提起；闸板1.2×1.5厚0.10 + 2立柱 + 提拉把手 + 2铁条
- SEAL_Water: 原点(3.0,-3.5,1.55) 朝-Y；底盘 r0.6 + 两圈波纹(0.47..0.56 / 0.31..0.39) + 水滴浮雕，总厚0.05，蓝色 #3B7FC4
- 覆盖层(独立对象, M_Corrupt, 顶点色表现污泥/黑水/根须): OVERLAY_Sludge_Flume(9泥团) OVERLAY_Sludge_Pool(泥板+7泥团) OVERLAY_Sludge_Wheel(5泥团裹下部+2拖尾) OVERLAY_Watermill_Roots_Door(4根须) OVERLAY_DarkWater_Plane(池/渠黑水面+8气泡)
- 锚点: ANCHOR_Watermill_seal(3,-3.5,1.55) ANCHOR_wheel_axis(6.6,0,3.4) ANCHOR_water_in(12.35,0,6.9) ANCHOR_water_flume_end(7.9,0,6.49) ANCHOR_water_pool(6.7,0,0.1) ANCHOR_Watermill_door_enter(0,-5.06,0)
- 碰撞: COL_Watermill_House(10.4×7.4×8.0盒) COL_Pool(4薄壁盒) COL_Wheel(2.16×6.08×6.08扁盒)
- 命名避让: 同工程已有烽火塔/风车占用 PROP_Sack_0x/PROP_Barrel_0x/OVERLAY_Roots_Door/ANCHOR_seal/ANCHOR_door_enter/COL_Tower 等全局名, 水车使用 PROP_Watermill_Sack_01..03 / PROP_Watermill_Barrel_01..02 / OVERLAY_Watermill_Roots_Door / ANCHOR_Watermill_seal / ANCHOR_Watermill_door_enter / COL_Watermill_House（均无 .001 后缀）
- PROP_: 麻袋3 木桶2 倒扣小木船1 木梯1（最大 PROP 128 面 ≤150）
- 预览: `previews/Watermill_r4_clean_{front,side,three_quarter,top}.png` `Watermill_r4_corrupt_{...}.png` `Watermill_r4_detail_corrupt_{door,wheel,flume,pool}.png` `Watermill_r4_far_silhouette.png` `Watermill_r4_placed_on_terrain.png`
- 导出: `export/watermill.glb` (744,280 B, 41 节点 = 35 网格 + 6 空物体, 7476 三角面), 报告 `export/watermill_export_report.txt`；GLB 解析与现场真实重导入均一致；导出方式同前（临时归零到原点导出后还原）

### 风语哨垒 Windwatch（风之堡垒 / 西北高地圆形台，5 轮全完成，8/8 验收通过）
- 依据玩法设计文档风线堡垒：高地上的骑士团信使站（外院 + 内院风铃试炼 + 深处主堡）
- 脚本 `build_windwatch.py` + `finalize_windwatch.py`，`CFG["place"]=(-110,80,32)`（台地 R18 实测平整 32.0），正门朝 -Y
- 集合: `Windwatch`(18) `Windwatch_Overlay_Corrupt`(3) `Windwatch_Collision`(6) `Windwatch_Anchors`(6)
- 面数: 本体 7452/8000；覆盖层 904/2000；碰撞 252（不计）；材质 5: M_Stone M_Wood M_Roof M_Accent M_Corrupt（无 M_Seal）
- 对象: WallRing(残破圆墙环 r_mid14.6 厚1.3 高3.5, 26 楔块跳 19 南门缺口 & 6 东侧坍塌缺口, 9 块残墙降低 + 城齿) Gatehouse(双塔 6.2 高 + 门洞过梁墙 + 石拱框 + 城齿) OuterGate(木拱门 2.2×3.3) OuterGateIron(铁条+门环) Keep(9×5.4×6.4 + 城齿 + 内门石拱框 + 门楣石板) KeepRoof(四坡石板顶) InnerGate(风铃之门 2.4×3.6 木门) InnerGateIron(4 横/竖铁条+门环) FeatherMarks(门楣 1/2/3 组羽毛浮雕共 6 片) Windows(9 处暗窗/箭孔) WatchTower(东北角 3.6×3.6×11 + 城齿 + 木桅杆到 13.5) PART_Vane(青铜风向标 124 面, 原点(4.0,9.2,12.15) 轴 Z) BellPedestals/BellFrames/Bells(3 只青铜风铃: bell_1 西(-6.2,0) 臂朝+X→铃心(-5.4,0,2.21); bell_2 东(6.2,0) 臂朝-X→(5.4,0,2.21); bell_3 (-3.2,3.7) 臂朝-Y→(-3.2,2.9,2.21), 被 (-3.2,1.8) 石柱从南侧遮挡) Pillars(5 根, 含遮挡柱) Rubble(14 块碎石, 集中东侧坍塌口) Banners(门楼双塔青绿破旗)
- 覆盖层(独立对象, M_Corrupt): OVERLAY_Windwatch_Vines_Keep(主堡正面 5 根) OVERLAY_Windwatch_Vines_Wall(外墙 4 根) OVERLAY_Windwatch_Crystals(墙基晶簇 4 簇)
- 锚点(全带 Windwatch 前缀避免重名): ANCHOR_Windwatch_gate_enter(0,-16.9,0) ANCHOR_Windwatch_inner_gate(0,2.6,1.8) ANCHOR_Windwatch_orb(0,7.0,1.6) ANCHOR_Windwatch_bell_1..3(铃心)
- 碰撞: COL_Windwatch_WallRing(10 段墙盒留南门) COL_Windwatch_Gatehouse COL_Windwatch_Keep COL_Windwatch_Tower COL_Windwatch_Bells(3 石台盒) COL_Windwatch_Pillars(5 柱盒)
- 预览: `previews/Windwatch_r4_clean_{front,side,three_quarter,top}.png` `Windwatch_r4_corrupt_{...}.png` `Windwatch_r4_detail_corrupt_{gate,bells,keepgate,tower}.png` `Windwatch_r4_far_silhouette.png` `Windwatch_r4_placed_on_terrain.png`
- 导出: `export/windwatch.glb` (833,584 B, 33 节点 = 27 网格 + 6 空物体, 8608 三角面), 报告 `export/windwatch_export_report.txt`；GLB 解析与现场真实重导入均一致

### 潮闸堡 Tidegate（水之堡垒 / 河湾圆形台，5 轮全完成，8/8 验收通过）
- 依据玩法设计水线堡垒：治水官邸（外院 + 庭院渠道/深沟浮桥试炼 + 深处官邸）
- 脚本 `build_tidegate.py` + `finalize_tidegate.py`，`CFG["place"]=(78,-98,6)`（台地 R14 实测平整 6.0），正门朝 -Y
- 集合: `Tidegate`(22) `Tidegate_Overlay_Corrupt`(3) `Tidegate_Collision`(6) `Tidegate_Anchors`(6)
- 面数: 本体 5068/8000；覆盖层 720/2000；碰撞 168（不计）；材质 5: M_Stone M_Wood M_Roof M_Accent M_Corrupt（无 M_Seal）
- 对象: OuterWalls(20.8 院落墙 + 前墙城齿) Gatehouse(双塔 5.4 + 四坡石板顶到 6.45 + 拱门石框 + 过梁墙/填角/城齿) OuterGate(木拱门 2.4×3.6) OuterGateIron(锈铁条+门环) CrestWheel(门楼青铜阀轮徽记) Trench(深沟 16.4×4.4 池底-1.6 壁顶+0.5) Channels(庭院两条渠道石砌 + 黑水面) Water(深沟左右两片黑水面 留浮桥缺口 + 渠道水条) PART_Bridge(下沉木浮桥, 原点(0,0.4,0), 桥面+0.20 水面+0.30 壁顶+0.50, 宽1.9 长4.8 + 侧浮筒 + 栏杆, 沿+Z浮起) SluiceFrames/SluiceGates/ValveWheels(东西闸门框 + 锈铁闸板/肋条/丝杆 + 青铜水平阀轮 z=3.0 @x=-8.45/+8.45) Hall(官邸 10.8×4.4×4.8 + 山墙 + 拱门框 + 门楣石板 + 门前石阶) Roof(人字石板顶 脊高6.9 5道条带) InnerGate(官邸木拱门 2.2×3.4) InnerGateIron(锈铁条+门环) HallCrest(门楣铜环+水滴浮雕) Windows(6 暗窗/箭孔) Aqueduct(东侧断裂高架石水槽 2墩 + 斜倒断槽) PROP_Tidegate_Barrel_01/02 + PROP_Tidegate_Crate_01
- 覆盖层(独立对象, M_Corrupt): OVERLAY_Tidegate_Vines_Hall(4根) OVERLAY_Tidegate_Vines_Gate(3根) OVERLAY_Tidegate_Crystals(4簇)
- 锚点(全带 Tidegate 前缀): ANCHOR_Tidegate_gate_enter(0,-13.5,0) ANCHOR_Tidegate_inner_gate(0,3.1,1.68) ANCHOR_Tidegate_orb(0,7.0,1.8) ANCHOR_Tidegate_valve_in(-8.45,0.4,3.0) ANCHOR_Tidegate_valve_out(8.45,0.4,3.0) ANCHOR_Tidegate_bridge(0,0.4,0.20)
- 碰撞: COL_Tidegate_OuterWalls COL_Tidegate_Gatehouse COL_Tidegate_Hall COL_Tidegate_Trench(4壁盒) COL_Tidegate_Bridge COL_Tidegate_Valves(2盒)
- 预览: `previews/Tidegate_r4_clean_{front,side,three_quarter,top}.png` `Tidegate_r4_corrupt_{...}.png` `Tidegate_r4_detail_corrupt_{gate,bridge,valves,hall}.png` `Tidegate_r4_far_silhouette.png` `Tidegate_r4_placed_on_terrain.png`
- 导出: `export/tidegate.glb` (588,536 B, 37 节点 = 31 网格 + 6 空物体, 5956 三角面), 报告 `export/tidegate_export_report.txt`；GLB 解析与现场真实重导入均一致
- 试炼数据(引擎): 水位 0..4 格; 注水阀(+1, 西 x=-8.45) / 排水阀(-1, 东 x=+8.45); 水位=2 浮桥浮起可通行 (PART_Bridge +Z 0.30~0.50), ≥3 桥头被淹; Tidegate_Water 静态黑水面由引擎随水位缩放/替换

### 余烬岗 Emberhold（火之堡垒 / 山腰岩壁圆形台，5 轮全完成，8/8 验收通过）
- 依据玩法设计火线堡垒：岩壁间的守夜长岗哨（岩壁 + 石门 + 门楣壁画 + 门前一圈 4 火盆）
- 脚本 `build_emberhold.py` + `finalize_emberhold.py`，`CFG["place"]=(55,95,36)`（台地 R14 实测平整 36.0，入口朝 -Y 接山道），无可动 PART（静态场景，开门/点火由引擎驱动）
- 集合: `Emberhold`(16) `Emberhold_Overlay_Corrupt`(2) `Emberhold_Collision`(5) `Emberhold_Anchors`(8)
- 面数: 本体 4230/8000；覆盖层 584/2000；碰撞 156（不计）；材质 4: M_Stone M_Wood M_Accent M_Corrupt（无 M_Roof/M_Seal）
- 对象: Cliff(基岩板 13×3.6×8 前脸 y=3.4 + 11 块 3 环不规则岩柱, 最高点 11.41m, 烟熏/灰烬/暗红余烬裂隙) Gate(石门: 两石柱 5.0 + 门楣石板到 5.85 + 门槛 + 双扇石板门 2.88×4.57, 框总宽 5.6) GateIron(3 道铁箍+2 门环) MuralPanel(砂岩板 4.2×1.35 @y3.34,z6.75) MuralGlyphs(4 枚火焰浮雕 + 1/2/3/4 圆点共 10 点, 表示"先近后远") BrazierPedestals(4 石台) EntrancePillars(入口 2 石柱 顶置小火盆) BrazierBowls(4 主铁盆 + 2 小铁盆) BrazierFuel(煤堆+焦木, 暗红余烬) RuinWalls(5 段残墙) CharredDebris(3 焦木+灰烬) Rubble(12 碎石) BannerPoles(2) Banners(2 暗红破旗) PROP_Emberhold_WoodPile + PROP_Emberhold_Bucket
- 火盆位置(相对): 1(-2.85,-1.0) 2(2.85,-1.0) 近 / 3(-2.85,-6.6) 4(2.85,-6.6) 远 (约 4m 圆环)
- 覆盖层(独立对象, M_Corrupt): OVERLAY_Emberhold_Vines_Gate(5 根: 石门/门楣/岩壁) OVERLAY_Emberhold_Crystals(4 簇)
- 锚点(全带 Emberhold 前缀): ANCHOR_Emberhold_gate_enter(0,-11.6,0) ANCHOR_Emberhold_stone_gate(0,1.55,2.40) ANCHOR_Emberhold_orb(0,5.2,2.0) ANCHOR_Emberhold_mural(0,3.34,6.75) ANCHOR_Emberhold_brazier_1(-2.85,-1.0,1.28) _2(2.85,-1.0,1.28) _3(-2.85,-6.6,1.28) _4(2.85,-6.6,1.28)
- 碰撞: COL_Emberhold_Cliff COL_Emberhold_Gate COL_Emberhold_Braziers(4盒) COL_Emberhold_Pillars(2盒) COL_Emberhold_Walls(5盒)
- 预览: `previews/Emberhold_r4_clean_{front,side,three_quarter,top}.png` `Emberhold_r4_corrupt_{...}.png` `Emberhold_r4_detail_corrupt_{gate,mural,brazier,cliff}.png` `Emberhold_r4_far_silhouette.png` `Emberhold_r4_placed_on_terrain.png`
- 导出: `export/emberhold.glb` (499,228 B, 31 节点 = 23 网格 + 8 空物体, 4970 三角面), 报告 `export/emberhold_export_report.txt`；GLB 解析与现场真实重导入均一致
- 试炼数据(引擎): 石门前 4 火盆; 壁画 4 火焰 + 1/2/3/4 圆点 = 先近后远 (1,2 近 → 3,4 远); 按序点燃后石门开启 (石门静态, 引擎播动画/切换)

### 草地精致化 + 河流动画（地形细节扩展，已完成并验证）
- 新纹理（512×512 可平铺程序化细节乘数贴图，线性值域约 0.4–1.2，与顶点色相乘得最终色）:
  `terrain/tex_grass_detail_512.png`（草叶条纹/黄绿斑驳）、`terrain/tex_water_flow_512.png`（顺流条纹 + 细波 + 高光）
- 地表草色重绘（确定性/幂等）：`Terrain_Preview` 顶点色草地多层色差（78m/24m/6.5m/2.2m 噪声）+ 近河湿绿 + 3 座被污染建筑（风车/水车/烽火塔）周边枯黄偏灰 + 近路草色；河滩蓝条改湿暗沙石色；重导 `export/terrain_preview.glb`（几何/高度不变，98568 三角）
- 草地集合 `Grass`（25 个空间分块 `Grass_Chunk_0..4_0..4`，5×5 / 60m 分块）:
  共 **9,930 丛 / 231,258 三角 / 382,674 顶点** = 草甸 8,800 丛（每丛 7–9 片弯折草叶，3 三角/叶）+ 野花 800 丛（白/黄/淡紫）+ 河岸芦苇/香蒲 330 丛；UV0=草纹理平铺，UV1=(摆动权重, 相位)，点属性 sway/gphase 给 GN
  `M_Grass`: 草纹理 × 顶点色，roughness 0.88，doubleSided；`GrassWind` GN 风吹摇摆（周期 4s + 8s，两频行波，最大叶尖偏移 0.17m）
  导出 `export/terrain_grass.glb`（19,888,528 B，25 节点/25 网格，内嵌 tex_grass_detail_512，COLOR_0 + TEXCOORD_0 + TEXCOORD_1，解析+重导校验一致）+ `export/terrain_grass_meta.json`
  预览: `previews/grass_overview.png` `grass_closeup_village.png` `grass_riverbank_reeds.png` `grass_landmarks_wide.png`
- 河流集合 `River` / 对象 `River_Water`（世界坐标，原点地图中心）:
  706 截面 × 8 列带状水面（354m 流程，5648 顶点 / 4935 四边面 / 9870 三角），岸线按高度图真实水位求交（含岸坡半宽 4.94–6.68m，边缘多埋入岸 0.22m 防漏缝），水面 z=中心线水面高程 2→26m，覆盖原蓝色河床带
  COLOR_0=水色渐变（河心深蓝绿 #144A66 → 近岸浅青 #5AAFC4，坡度/岸线/水车磨坊与潮闸堡附近泡沫泛白）；UV0=(offset/4m, arc/4m) 世界米制平铺；UV1=(流速系数 0.55–1.0, 泡沫遮罩)；点属性 s_arc/s_off
  `M_Water`: 两层 UV 顺流滚动（1.0 m/s + 1.5 m/s，8s = 2/3 个 4m 纹理周期，线性关键帧 f1→f193 首尾无缝）+ 顶点色 + 动态高光泡沫；`WaterWave` GN：顺流主波(λ7m,4s,±3.5cm)+斜向次波(2s,±2.2cm)+细波(2s,±1.2cm)
  导出 `export/river_water.glb`（438,672 B，1 节点/1 网格，内嵌 tex_water_flow_512，COLOR_0 + TEXCOORD_0 + TEXCOORD_1，解析+重导校验一致）+ `export/river_water_meta.json`（流向/平铺/流速/波浪/属性/shader 提示）
  预览: `previews/river_watermill.png` `river_rapids_north.png` `river_tidegate.png` `river_overview.png`
- 动画成品: `scripts/render_river_animation.py`（后台 Blender 运行）→ `previews/river_flow_overview.mp4`（1280×720, 24fps, 192 帧 = 8s，MSE/EEVEE + H.264，俯瞰整张地图/整条河，草风摆与水流同时间轴无缝循环）+ 4 张关键帧 `previews/river_flow_key_01..04.png`
- 场景时间轴: fps 24, 帧范围 1–250（循环动画取 1–192 帧，8s 周期对齐 GrassWind/WaterWave/M_Water 关键帧）；所有新对象仅存于 `Grass` / `River` 集合，既有六资产与地形高度未改动

### 渲染灯光升级（预览图重渲）
- 新增 `scripts/lighting_preset.py`：影棚模式（`studio_world` 暖灰↔天蓝渐变环境光 strength 0.70；三点日光 PreviewKey 4.0 暖 `(1.0,0.90,0.77)` 50/-40° + PreviewFill 1.2 冷 `(0.64,0.77,1.0)` 64/55° + PreviewRim 2.3 暖 `(1.0,0.85,0.66)` -42/162°；`make_ground` 160m 径向渐变哑光地面接阴影；EEVEE 64 采样 + use_raytracing=True；Standard 色彩管理）；户外模式（`outdoor_world` 天蓝/暖亮地平线/暖灰底渐变 strength 0.85；Key 3.4/Fill 0.95/Rim 1.0 太阳）
- 6 个资产 build 脚本的 `setup_preview_rig` 全部改为调用 `lighting_preset`，`placed_terrain_shot` 统一处理放置地形图（显示地形+全部资产干净状态、隐藏影棚地面与其它灯架、户外天空，渲染后把所有 PreviewRig 隐藏避免多盏太阳叠加）；远景剪影改用 `flat_world` 后恢复 `studio_world`
- 重渲全部预览：六资产 clean/corrupt/details/far/placed（Windmill/BeaconTower/Watermill/Windwatch/Tidegate/Emberhold r4 全部）、`terrain_oblique_south.png`、`overview_three_assets.png`、`overview_all_landmarks.png`、`grass_*.png`（build_grass 户外预设）、`river_*.png`（build_water 户外预设）、`river_flow_key_01..04.png` + `river_flow_overview.mp4`（60s 重渲，1,415,341 B）
- GLB 导出数据未变化（build_grass/build_water 重导字节数一致）；`ThreeTowers.blend` 已保存最新灯光预览状态
- 修复 Rendered 视口过曝: 6 套 `PreviewRig_*` + `Terrain_Preview_Rig` 之前只设了 hide_render 未设 hide_viewport，且 MCP 实时场景里累积 19 盏太阳灯全部生效。新增 `lighting_preset.scene_ready(scn)`: 所有预览灯架集合同时 `hide_viewport=True + hide_render=True`；`COL_*` 碰撞代理视口+渲染都隐藏（需要查看碰撞时手动取消eye）；只保留一套默认灯光集合 `Scene_Lighting`；`placed_terrain_shot` 渲染后、`build_grass.py`/`build_water.py` 保存前都会自动调用 `scene_ready`。
- 黄昏灯光主题 (golden hour / dusk): `lighting_preset.py` 全面改为黄昏：
  - 天空/环境渐变 `_dusk_gradient`: 影棚 `studio_world` = 暗暖紫底 → 玫瑰橙 → 金橙余晖(0.95,0.50,0.24) → 玫瑰紫 → 深蓝暮空，strength 0.62；户外 `outdoor_world` = 暖金橙地平线(1.0,0.55,0.26) → 玫瑰紫 → 深蓝(0.10,0.14,0.38)，默认 strength 0.85（场景默认 `dusk_world` strength 0.50）
  - 三点日光低角度暖阳: 影棚 Key 5.0 `(1.0,0.64,0.36)` 仰角 ~24° (rot 66/-48)、Fill 1.15 冷蓝 `(0.48,0.58,1.0)`、Rim 2.8 橙红 `(1.0,0.45,0.28)` 低背光；户外 Key 5.2/Fill 1.25/Rim 1.9；默认场景 `Scene_Lighting`: SceneKey 4.4 `(1.0,0.64,0.36)` (64/-42) / SceneFill 0.85 `(0.48,0.58,1.0)` / SceneRim 1.6 `(1.0,0.47,0.30)`，Exposure -0.10，Standard
  - 影棚地面改暖棕色调；长投影 + 暖色轮廓 + 紫粉暮空
  - 已重渲全部预览（六资产 r4 clean/corrupt/details/far/placed、grass_*、river_*、terrain_oblique_south、overview_three_assets、overview_all_landmarks）与 `river_flow_overview.mp4`
- 电影感黄昏升级 (最终版):
  - 世界 **Light Path 分光**: `Is Camera Ray` 才看明亮晚霞渐变 (studio cam 0.60 / outdoor 0.85 / 场景 0.68)，照明仅用低强度冷蓝紫环境 (0.34 / ~0.32 / ~0.29) → 高光比、阴影压深；场景雾 `mist_settings` start 120 depth 250 quadratic
  - 光位/光比: 主光低角度暖金 68° 仰角(约22°) rot (68,0,-58)、太阳角 3.5° 锐利长影；影棚 Key 9.0/Fill 1.5 冷蓝/Rim 3.0 橙红/Bounce 0.65 暖地面反光；户外 Key 8.6/Fill 1.35/Rim 2.6/Bounce 0.45；默认 `Scene_Lighting`: SceneKey 7.8 / SceneFill 1.1 / SceneRim 2.4 / SceneBounce 0.40
  - EEVEE: 64 采样 + raytracing + Fast GI (GLOBAL_ILLUMINATION, ray 4, step 16, distance 2.5) + shadow_ray_count 2 / step 8 + resolution_scale 1 + trace quality 0.5；色彩管理 **AgX + AgX - High Contrast**, Exposure -0.05
  - 合成器 `ThreeTowers_Compositor` (lighting_preset.setup_compositor 按世界自动切换 studio/landscape): ColorBalance 冷暗部(0.92,0.95,1.08)/暖高光(1.08,1.01,0.92) + BrightContrast 8 + HueSat (studio 1.02 / landscape 1.04) + Glare Bloom (threshold 1.15, strength 0.21/0.16) + EllipseMask→Blur 200/240px→暗角 (studio 0.19 / landscape 0.15)；landscape 另加 Mist 薄雾 (factor 0.06, fog (0.78,0.56,0.50))；flat_world (远景剪影) 自动关闭合成器
  - 影棚地面调暗暖棕: center (0.34,0.27,0.21) → mid (0.17,0.145,0.13) → edge (0.055,0.060,0.085)，roughness 0.88
  - 已用新预设重渲全部资产预览、草/河、总览、`river_flow_overview.mp4` (1,427,233 B) 并保存 `ThreeTowers.blend` (AgX HC, Exposure -0.05, Scene_Lighting 四灯, 合成器启用, 预览灯架/COL 隐藏)

## 待做
- 三座建筑（烽火塔 / 风车磨坊 / 水车磨坊）、三座堡垒（风语哨垒 / 潮闸堡 / 余烬岗）、地形草地细化与河流流动动画均已完成并验证，暂无后续规格项。
- 预览灯光已统一升级为影棚/户外渐变光 + 三点日光 + 影棚地面；后续重跑任意 build 脚本会自动使用 `lighting_preset.py` 的新灯光。
- 总览图: `previews/overview_three_assets.png`（三座建筑）；六处地标全貌见 `previews/overview_all_landmarks.png`。

## 约定（复用自烽火塔/风车脚本，直接照抄改参数）
- 每个资产一个独立幂等脚本 `scripts/build_<asset>.py`；`CFG["place"]` 放置 + 正门朝 -Y；静态件/覆盖层/碰撞对象原点=建筑地面中心，PART_/SEAL_ 原点=轴心
- Geo 累加器 + slots(0 Stone,1 Wood,2 Roof,3 Accent,4 Seal,5 Corrupt) + bake_bevel_geo + boolean_cut + make_object + make_uv；顶点色 CORNER float "Col"，材质 BaseColor←VertexColor("Col") roughness0.9 metallic0
- 构建顺序: clean → get_collections → get_materials → build → paint_all → overlay/anchors/collision → rotation_test → 预览渲染(隐藏其它集合) → save blend
- 最终脚本 `finalize_<asset>.py` 会重新 clean+save+导出(临时归零到原点)+GLB 解析校验+现场景真实重导入校验+报告 txt
- 调色板/石砌/木/屋顶/金属/帆布/封印/黯蚀顶点色规则见 `build_beacon_tower.py` 与 `build_windmill.py` 的 paint_all
- 渲染: EEVEE, Standard 视图变换, 三点日光(Key/Fill/Rim), 预览目录 `previews/`；远景剪影 512px@80m
- 注意: 避免在新建临时 scene + temp_override 里调 glTF 导入（Blender 5.3 会崩）；用现状场景导入或纯 Python 解析 GLB。
```

# 《三塔之村》OpenGL 模型接入规范（AI 实现版）

> 读者：负责实现 OpenGL 4.5 游戏项目的 AI / 程序。
> 资产状态：**已冻结**。所有模型、地形、草、河流、锚点、碰撞代理均已生成并通过验收；**不要修改或重新导出 `export/` 下的 glb**，只读取。
> 权威数据来源（优先级从高到低）：
> 1. 本文件；
> 2. `export/*_export_report.txt`（每个资产的节点/三角面/锚点/碰撞/试炼说明）；
> 3. `terrain/terrain_meta.json`、`export/terrain_grass_meta.json`、`export/river_water_meta.json`；
> 4. `scripts/PROGRESS.md`（制作过程/验收细节）；
> 5. 设计文档 `../../../玩法设计/三塔之村_玩法设计.md`、`../../../故事/三塔之村_故事稿.md`；
> 6. 玩法对接说明 `../../../模型与玩法对接说明.md`（给玩法实现队友，位于游戏根目录）。
>
> **最近更新（2026-12-15，仅预览渲染与 Blender 场景灯光，不改任何 glb 数据与接口）**：
> - 预览图与 `ThreeTowers.blend` 默认场景灯光已升级为**电影感黄昏**（AgX High Contrast；低角度暖金主光 + 冷蓝补光 + 橙红轮廓光 + 弱暖地面反光；World 用 Light Path 分光只让相机看到晚霞；合成器含冷暗部/暖高光、Bloom、暗角，风景镜头加薄雾）；`previews/river_flow_overview.mp4` 已同步重渲。
> - **glb 文件内容/字节尺寸/节点/三角面/锚点/碰撞/顶点色/UV/贴图/JSON 数值均未变化**，本文 §1–§10 的数据与公式仍然是唯一接口依据；预览图的亮度与色调不代表 glb 材质自发光（`M_Seal` 仍按 §3.2 由引擎按资产着色）。
> - `ThreeTowers.blend` 中 `Scene_Lighting` 为默认 4 灯、预览灯架/`COL_*` 默认隐藏，仅用于建模预览；不要从 `.blend` 的合成器/灯光推断 GLB 行为。

---

## 0. 快速结论（TL;DR）

- 引擎技术栈按设计文档：C++20 / OpenGL 4.5 / GLSL / GLFW / glad / GLM / cgltf / stb_image / Dear ImGui。
- 所有 glb 为 **glTF 2.0 二进制**，**Y 轴向上**，单位 **米**；无骨骼、无 morph、无内嵌动画（可动件由程序按 `PART_*` 节点驱动；草/河动画由 shader 按属性/公式驱动）。
- 建筑/堡垒 glb 的**建筑原点=地面中心**；正门朝 Blender 的 **-Y**（在 glb 里朝 **+Z**）。场景放置坐标见 §2。
- 材质全部以顶点色 `COLOR_0`（**线性 RGB**）为基础；只有草/河各内嵌 1 张 512×512 可平铺细节贴图；无透明混合材质；全部 `doubleSided=true`。
- 节点名前缀固定：`<Asset>_*` 主体静态件、`PART_*` 可动件、`SEAL_*` 封印、`PROP_*` 小道具、`OVERLAY_*` 污染覆盖层、`COL_*` 碰撞代理（不渲染，无材质）、`ANCHOR_*` 空节点锚点。
- 9 个 glb：6 个建筑/堡垒 + `terrain_preview.glb` + `terrain_grass.glb` + `river_water.glb`。解析后请用 §1 的预期数值做断言自检。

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
- 进入点：三座建筑 `ANCHOR_*_door_enter` 触发室内小场景（室内本资产包未建模，按设计文档另做）。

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

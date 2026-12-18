# 任务交接：敌人阶段 B 蒙皮动画接入（多蒙皮扩展）— ThreeTower / OpenGL

> **状态（2026-12-18）：已完成。** T1–T5 已在 `代码/ThreeTower/src/scene.h` / `scene.cpp` / `main.cpp` 实现（`SkinnedInstance` 多实例、`loadSkinned()`、`uUseVColor`、`updateSkinned()` 循环/一次性、按 `skinIndex` 绑定 TBO、`ANCHOR_*` 随骨骼），T6 锚点/显隐与 T7 面板/自检（23 张截图、新增 `view_enemy_strike` / `view_enemy_boss_anim`）与 T8 回归全部 PASS。与下文伪代码的差异：实例数据结构直接内含骨架（未拆出共享模型），`finished` 由 `updateSkinned()` 置位，`play()` 为静态函数按名切 clip；尚未做的是玩法层（按 `ANCHOR_enemy_*` 站位、状态机、战斗）。下文保留作为原始任务说明。

> 写给下一个窗口的 AI（OpenGL/C++ 侧）。代码仓：`D:\OneDrive\桌面\游戏\代码\ThreeTower\`（`src/scene.h`、`src/scene.cpp`、`src/main.cpp`）。
> 资产与规范：`D:\OneDrive\桌面\游戏\资源\模型\ThreeTowers\`。权威规范 `OPENGL_AI接入规范.md` **§25（多蒙皮前置）** 与 **§26（阶段 B 交付）**；动画设计 `敌人动画设计.md`。
> 结论先行：引擎已有**单角色** GPU 蒙皮（Nexo：`SkinnedCharacter` + `uSkinned` + `glTexBuffer` TBO），把它**泛化成每实例一套骨架/TBO 的多蒙皮**，并修正「蒙皮顶点色」分支，即可加载已交付的 **7 个 `export/<EnemyID>_anim.glb`（44 clip）**。阶段 A 的 8 个静态 glb 与 `deliver/Enemy_*` 保持原样；`Shade` 无蒙皮 glb（仍用静态 glb + shader 摆动）。**不要修改任何 glb / 不保存 `ThreeTowers.blend`。**

---

## 0. 交付物与验收一句话

- 代码：扩展现有蒙皮加载/播放/提交流程，支持 `std::vector` 个蒙皮实例（Nexo + 7 个敌人）各自独立骨架、动画、TBO；主 pass 与阴影 pass 都正确蒙皮；顶点色正确的敌人受光/受影。
- `src/main.cpp --selftest`：原有 21 张截图/断言全部保持 PASS；新增断言（7 个文件加载、关节数/网格数/clip 名与时长、全 clip 采样无 NaN、锚点随骨骼移动、顶点色）全部 PASS；至少新增 2 张「敌人攻击姿势」截图（如 `view_enemy_captain_strike`、`view_enemy_boss_anim`）。
- 更新 `代码/ThreeTower/README.md`（新增「敌人阶段 B 多蒙皮」小节）与 `OPENGL_AI接入规范.md` §26 顶部的「引擎侧接入状态」注记（可留 TODO 行）。

---

## 1. 已交付资产速查（7 个，均在 `资源/模型/ThreeTowers/export/`）

| 资产 | 文件 | 骨/关节 | 蒙皮网格 | clip 数 | 场景摆放 `place`（Blender 世界） |
|---|---|---|---|---|---|
| Knight | `Knight_anim.glb` | 18 | 7 | 5 | `(0, -16, 10)` |
| CaptainMessenger | `CaptainMessenger_anim.glb` | 19 | 9 | 7 | `(3.2, -16, 10)` |
| CaptainWarden | `CaptainWarden_anim.glb` | 19 | 9 | 7 | `(6.4, -16, 10)` |
| CaptainNightwatch | `CaptainNightwatch_anim.glb` | 19 | 9 | 7 | `(9.6, -16, 10)` |
| Millstone | `Millstone_anim.glb` | 6 | 8 | 6 | `(-7.6, -16, 10)` |
| Sludge | `Sludge_anim.glb` | 6 | 3 | 6 | `(-11.0, -16, 10)` |
| AshGuard | `AshGuard_anim.glb` | 6 | 6 | 6 | `(-14.4, -16, 10)` |

- 每个 glb：**1 个 skin**（名 `<ID>_Rig`，根骨名 `root`，armature 节点名 `<ID>_Rig`）；全部非 `COL_*` 网格节点带 `JOINTS_0/WEIGHTS_0` 且节点 translation=(0,0,0)、无旋转（蒙皮结果在 glTF 世界/绑定空间）；`COL_*` 是 1 个**非蒙皮**网格节点（仅统计/不渲染）；`ANCHOR_*` 是空节点，**已挂在关节节点下**（层级：`<ID>_Rig → root → … → 关节 → ANCHOR_*`）。
- 原始数据格式（Blender 5.3 导出，已解析确认）：`POSITION/NORMAL` FLOAT VEC3；`TEXCOORD_0` FLOAT VEC2（全 0，无贴图）；**`COLOR_0` = UNSIGNED_SHORT VEC4 normalized**（线性顶点色，敌人材质全靠它）；**`JOINTS_0` = UNSIGNED_BYTE VEC4**；**`WEIGHTS_0` = FLOAT VEC4**（≤2 个非零，和为 1）；`skins[0].joints` 为关节节点索引，`inverseBindMatrices` MAT4 FLOAT。
- 动画：44 clip，全部 **30fps 采样、LINEAR 插值**，每个 clip 含 全部关节 × (translation, rotation, scale) 通道，`t0=0`，时长精确；`rotation` 四元数已做符号连续（无翻转跳变）。**`Idle_loop` / `Move_loop` 循环（首尾帧相同），其余一次播放（播完 clamp 在末帧）**；全部原地无水平位移（位移由玩法代码驱动）；`Millstone.Attack_Roll` 的 `root` 绕 X 360° 原地滚动；`Liberate` 的缩小用 `root` 的 scale 通道（Sludge 1.0→0.68、AshGuard 1.0→0.58；Millstone 无缩放用 root Z 下沉）。

### 1.1 Clip 名 / 时长 / 两阶段可用时间点

| 资产 | clip（时长 s） | 备注 |
|---|---|---|
| Knight | `Idle_loop` 3.0 · `Move_loop` 1.2 · `Attack_Slash` 1.4 · `Hurt` 0.5 · `Death` 1.2 | 前摇 0.0–0.8 / 出手 0.8–1.0 / 后摇 1.0–1.4 |
| CaptainMessenger | `Idle_loop` 3.0 · `Move_loop` 1.1 · `Attack_Slash` 1.2 · `Skill_Charge` 2.2 · `Hurt` 0.5 · `Death` 1.5 · `Skill_Summon` 1.2 | `Skill_Charge` 冲刺段 **1.0–1.5s** 加速用；`Attack_Slash` 0.6–0.8 出手；`Skill_Summon` 可选 |
| CaptainWarden | `Idle_loop` 3.0 · `Move_loop` 1.1 · `Attack_Swing` 1.3 · `Skill_WaterRing` 1.8 · `Hurt` 0.5 · `Death` 1.5 · `Skill_Summon` 1.2 | `Attack_Swing` 0.7–0.9 出手；`Skill_WaterRing` 砸地 0.8–1.3（特效在 `ANCHOR_fx_skill`） |
| CaptainNightwatch | `Idle_loop` 3.0 · `Move_loop` 1.1 · `Attack_Thrust` 1.2 · `Skill_FireRing` 1.6 · `Hurt` 0.5 · `Death` 1.5 · `Skill_Summon` 1.2 | `Attack_Thrust` 0.6–0.8 出手；`Skill_FireRing` 0.7–1.1 横扫 |
| Millstone | `Idle_loop` 3.0 · `Move_loop` 1.4 · `Attack_Roll` 2.5 · `Attack_Slam` 1.8 · `Hurt` 0.6 · `Liberate` 4.5 | `Attack_Roll` 滚动段 **1.2–2.0s**；`Attack_Slam` 砸地 1.0–1.3（`ANCHOR_fx_impact`） |
| Sludge | `Idle_loop` 3.0 · `Move_loop` 1.4 · `Attack_Fling` 1.5 · `Attack_Leap` 2.0 · `Hurt` 0.5 · `Liberate` 4.0 | `Attack_Fling` 0.8–1.1；`Attack_Leap` 腾空段 **0.9–1.4s**、砸地 1.4–1.7（`ANCHOR_fx_pool`） |
| AshGuard | `Idle_loop` 3.0 · `Move_loop` 1.2 · `Attack_Swipe` 1.5 · `Attack_Extinguish` 1.3 · `Hurt` 0.5 · `Liberate` 4.0 | `Attack_Swipe` 0.7–1.0（特效从 `ANCHOR_fx_smoke` 起飞）；`Attack_Extinguish` 0.6–1.0 挥黑雾 |

### 1.2 节点分类 / 驱动变化（相对阶段 A）

- **`PART_*` 已改由骨骼驱动**：在 `_anim.glb` 中是普通蒙皮网格（`PART_Sword`→`weapon`；`PART_Shield`→`arm_L_fore`；`PART_Weapon`→`weapon`；`PART_Cape`→`cape`；`PART_Mill`→`mill`；`PART_Arm_L/R`→`arm_L/R`；`PART_Ember_01..04`→`arm_R/chest/head/body`）。**播放 `_anim.glb` 时不要再用程序驱动这些 `PART_*` 的枢轴**（现有 `resolve()` 只处理静态场景的 `PART_Blades/Wheel/Vane/Bridge/Fuel`，名字不冲突，无需删除分支；只需不为它们走旧逻辑）。
- **`OVERLAY_*`**：独立蒙皮网格节点，仍由代码控制显隐（各敌人护盾/根须/淤泥壳/黑烟幕；见 `OPENGL_AI接入规范.md` §26.2）。默认全部可见（=护盾/污染状态）。
- **`ANCHOR_*`**：空节点，层级在关节下；静止世界坐标与阶段 A 一致；播放动画时**必须每帧按节点全局矩阵重算世界坐标**：`world = place + C * nodeGlobal[anchorNode]`（`C` = 现有 `gltfToWorldMatrix()`，glTF→Blender：`(x,y,z)→(x,-z,y)`）。不能再缓存静态坐标。
- **`COL_*`**：非蒙皮、无材质、32 面；只统计三角面/跳过渲染，保持现有行为。
- **额外空节点**：`<ID>_Rig`（armature 节点，scene root 之一），`skin.skeleton` 可能指向它；`joints` 为节点索引数组，关节节点父链最终到 `root`→…；`root` 的父是 `<ID>_Rig`。loader 需处理任意层级（现有 `parent/topoOrder` 逻辑可复用）。
- 节点统计（验收用）：Knight 30 节点、AshGuard 16 节点（其余见报告 `export/<ID>_anim_export_report.txt`）；节点名全规范（`ANCHOR_weak` 等已按规范名导出，不是主工程的后缀名）。

### 1.3 锚点父级/静止坐标参照（`参考，实体测试用`）

| 资产 | 锚点（父骨） |
|---|---|
| Knight | `ANCHOR_sword_tip`(weapon) · `ANCHOR_shield`(arm_L_fore) · `ANCHOR_weak`(chest) |
| 三队长（canonical） | `ANCHOR_weak`(chest) · `ANCHOR_fx_skill`(root) · `ANCHOR_drop_orb`(root) |
| Millstone | `ANCHOR_root_01/02/03`(body) · `ANCHOR_fx_impact`(root) |
| Sludge | `ANCHOR_glow_01/02`(body_up) · `ANCHOR_glow_03`(body_low) · `ANCHOR_fx_pool`(root) |
| AshGuard | `ANCHOR_weak`(chest) · `ANCHOR_fx_smoke`(arm_R) |

（`_anim.glb` 内层级已验证示例：Knight `ANCHOR_sword_tip <- weapon <- arm_R_hand <- arm_R_fore <- arm_R_upper`；AshGuard `ANCHOR_fx_smoke <- arm_R <- chest <- body <- root <- AshGuard_Rig`。）

---

## 2. 现有引擎实现盘点（必读，精确到符号/行号）

- `src/scene.h`
  - `struct Vertex { pos, normal, color(vec4), uv0, uv1 }`；`DrawItem` 有 `isSkinned`、`texture`、`baseModel`、`pivot`、`nodeName`、`assetId` 等。
  - `AnimChannel`（node/path/interp/times/values）、`AnimClip`（name/duration/channels）、`SkinnedCharacter`（`parent/topoOrder/defT/defR/defS/joints/ibm/clips/curClip/curTime/jointTbo/jointTex/jointCount/verts/tris/bounds/curT/curR/curS/global`）。
  - `struct Scene` 只持**一个** `SkinnedCharacter character; int charItemIndex; bool hasCharacter;` + `items/anchors/assets`。
  - `FrameState`：`showCharacter, charPos, charYaw`（Nexo 用）。
  - `SceneRenderer::loadCharacter(scene, path, err)`、`updateCharacter(scene, clipIndex, time)`、`draw(scene, st)`。
- `src/scene.cpp`
  - 主 VS（~L34–112）：`aJoints(loc5)/aWeights(loc6)`、`uSkinned`、`uJointMat`（samplerBuffer，`jointMat(idx)` 读 4 texel 拼 mat4，行向量列主序假定与上传一致）；`if (uSkinned == 1) { skin = Σ w_i * jointMat(j_i); pLocal = skin*pLocal; nLocal = mat3(skin)*nLocal; }`；**L106–107：`vColor = (uSkinned == 1) ? vec4(1.0) : aColor;`（假定蒙皮=贴图角色！敌人必须改，见 §3.1）**。
  - 阴影 VS（L301–323）：同 `uSkinned/uJointMat` 蒙皮。
  - `loadCharacter`（L804–1069）：`cgltf` 解析；建 `parent/topoOrder/defT/defR/defS`（支持 has_matrix 分解）；**只找一个 skinned mesh 节点 + 一个 skin**；取 `joints/ibm`；`createTextureFromEmbedded`（Nexo 贴图）；每个 primitive 建 `DrawItem`（`isSkinned=true`、`texture=tex`；VAO **没有顶点色** loc2，只建 loc0/1/3/5/6）；解析全部 clip（含 LINEAR/STEP/CUBICSPLINE、translation/rotation/scale）后**把 clip 顺序归一化成 Idle/Walk/Run 优先**（L1022–1039，仅对 Nexo 有意义，敌人需按名查 clip，不能靠索引）；建 TBO（`jointTbo` + `RGBA32F` `glTexBuffer`）；`hasCharacter=true`。
  - `updateCharacter`（L1071–1111）：`tt = fmod(time, dur)` **循环 wrap（一次性 clip 需改为 clamp，见 §3.4）**；采样 channels → 归一化四元数 → `topoOrder` 自顶向下 `global[idx] = parentGlobal * T*R*S` → `jointM = global[joints[j]] * ibm[j]` → `glBufferSubData` 整块上传 TBO。
  - `draw`：`resolve()`（L1125+）计算可见性与 `model`：**`if (it.isSkinned) model = T(st.charPos) * Rz(st.charYaw) * it.baseModel;`（全局唯一 charPos/yaw）**；阴影 pass（L1180–1200）**绑定唯一 `scene.character.jointTex` 到 unit 2** 后循环所有 items 设 `uSkinned`；主 pass（L1250–1299）同样绑定唯一 jointTex，循环 items 设 `uModel/uSkinned/uUseTex/uRough`。`uRough`：`character=0.62`。
- `src/main.cpp`：`charPath`（L449–459），Nexo ImGui 面板（L337+，clip 下拉/动画速度/播放），selftest（L536–567 检查 character 的 3 clip/时长/通道数/采样无 NaN；L588+ 22? 个机位截图循环里调 `updateCharacter`；L749 每帧更新）。`ViewState` 里 `charClip/charAnimTime` 等。
- `src/scene.cpp` 静态 `loadGlb`：已有把静态 glb 的 `COLOR_0` 读进 `Vertex.color` 的路径（敌人阶段 A/阶段 B 的顶点色格式一致，可参照复用它读 `COLOR_0` 的逻辑）；静态 `ANCHOR_*` 记录在 `scene.anchors`（`name/assetId/world`）。

---

## 3. 关键差异与坑（不处理会直接错/坏）

### 3.1 蒙皮顶点色（最容易踩）
Nexo 是贴图角色，旧 VS 把 `uSkinned==1` 的 `vColor` 硬写成 `(1,1,1,1)`，且角色 VAO 根本没有顶点色属性。**7 个敌人全部无贴图、全靠 `COLOR_0`（线性顶点色）**。改法（推荐显式开关，避免影响草地/地形等带贴图的静态网格）：
- `DrawItem` 增 `bool hasVColor=false;`（读到了 `COLOR_0` 才 true）；VAO 有颜色时启用 loc2（`aColor` vec4，`glVertexAttribPointer(2,4,GL_FLOAT,GL_FALSE,...)` 或直接 non-normalized 读 ushort 归一化后存 float），无颜色不启用（保持默认）。
- 主 VS 加 `uniform int uUseVColor;`：`vColor = (uUseVColor == 1) ? aColor : vec4(1.0);`；draw 循环里 `glUniform1i(uUseVColor, it.hasVColor ? 1 : 0)`（Nexo=false→白；敌人=true→顶点色；原静态网格按是否读到 COLOR_0 设 true，行为与旧版一致）。
- 材质/着色：敌人 `uUseTex=0`，沿用现有 FS 的 `vColor` 基色 + 光照 + 阴影即可；`uRough` 可对敌人用默认 0.88 或按资产给（`M_Corrupt` 湿亮可 0.8；非必需）。`M_Seal` 发光点（Sludge 水蓝 `#3B7FC4`、AshGuard 余烬）在现有 FS 里靠 `Kind::Seal` 的 `uSealColor` 分支——**阶段 A 静态 glb 的发光点本来就依赖引擎按 `M_Seal` 名称设 `Kind::Seal`**；蒙皮版同材质名/顶点色保留，如需发光可把 `Sludge_Core_Glow` / 对应 primitive 标 `Kind::Seal` + `sealColor`（可选增强，非阻塞；至少顶点色要出）。
- 顶点色是**线性**（glTF COLOR_0），现有静态路径应已是线性→不要二次 sRGB 解码。

### 3.2 多蒙皮网格 + 多实例
- 一个 `_anim.glb` 有 **3–9 个蒙皮网格节点**（各自 1 primitive），共享同一 skeleton/skin；旧 `loadCharacter` 只取第一个 → 必须遍历所有 `node->mesh && node->skin` 的节点，每个建 1 个 `DrawItem`，标记它们属于同一蒙皮实例（`skinIndex`）。
- 非蒙皮网格：`COL_*`（`node->mesh && !node->skin` 且名以 `COL_` 开头）→ 只计 `colTris`/跳过；如将来有非 COL 非蒙皮网格可静态绘制。
- 每实例独立：`SkinnedInstance` 含自己的 `SkinnedCharacter rig`（一套 `def*/cur*/global/joints/ibm/clips` + 自己的 `jointTbo/jointTex`）与 `place`、`yaw`（敌人默认 0）、动画状态（`curClip/curTime/speed/loop/playing`）、`std::vector<int> anchorNodeIw`、`DrawItem` 列表。Nexo 也建议迁进同一套模型（索引 0），旧 `scene.character/hasCharacter/charItemIndex` 可保留为兼容别名或一起重构（保持 selftest/面板语义不变）。
- `DrawItem.isSkinned` 不够表达「绑哪套 TBO」：新增 `int skinIndex = -1;`（-1 静态；0 Nexo；1..7 敌人），`isSkinned = (skinIndex >= 0)` 可保留或删除后统一用 `skinIndex`。
- **draw / 阴影 pass 需按 item 的 skinIndex 绑定对应 `jointTex`（unit 2）**，不能循环前只绑一次。可按实例分组绘制或每 item 前 `glActiveTexture(GL_TEXTURE2); glBindTexture(GL_TEXTURE_BUFFER, rig[idx].jointTex);`（7 实例 × ≤19 关节 = 极小，开销可忽略）。`uSkinned = skinIndex>=0 ? 1 : 0`。
- 主动画更新：每实例每帧（或播放中）调 `updateSkinned(inst, dt)`：采样→global→jointM→上传自己的 TBO；把该实例的锚点世界坐标也在这步更新。

### 3.3 变换 / 摆放 / 朝向
- 敌人 `_anim.glb` 所有蒙皮网格节点 transform=(0,0,0)/无旋转；蒙皮结果在 **glTF 世界（绑定）空间**（Y-up，米，原点=地面中心，glTF 正面 +Z ↔ Blender 正面 -Y）。与 Nexo 相同：shader 里 `uModel * (skin*pLocal)`。
- 敌人摆放矩阵：**`uModel = translate(place) * C`**（`C = gltfToWorldMatrix()` 即现有 `gltfToWorldMatrix()`；`place` 为 §1 表里的 Blender 世界坐标；不额外加 yaw，敌人默认正面朝 Blender -Y/南，需要转向时再左乘 `Rz(yaw)`）。Nexo 保留 `T(charPos) * Rz(charYaw) * C`。
- 锚点世界坐标：`place + C * nodeGlobal[anchorNode]`（`nodeGlobal` 用同一份 `global` 采样结果；C 只转方向，place 为平移；等价 `T(place)*C*global` 的平移部分）。
- 注意 `resolve()` 现有 skinned 分支写死了 `st.charPos/charYaw`（L1146–1151）→ 按 `it.skinIndex` 取实例的 `place/yaw`。

### 3.4 动画播放语义（与 Nexo 不同！）
- clip **按名字查**（不要沿用 Idle/Walk/Run 归一化索引；敌人需要 Idle_loop/Move_loop/Attack_Slash/… 全部 44 个名字，见 §1.1 和 §26.4）。
- **循环/一次**：名字以 `_loop` 结尾（`Idle_loop`、`Move_loop`）→ 循环 wrap（`t=fmod(t,dur)`，首尾帧相同可无缝）；其余一次 → `t=clamp(t,0,dur)` 并**停在末帧**（不要 wrap，否则会瞬跳回起手！）。
- 当前 `updateCharacter` 无条件 `fmod` — 拆成 `loop` 参数或按名字判断。
- 推荐接口：`playClip(inst, name, {loop自动, speed=1, restart=false, blendTime=0可选})`；每帧 `updateSkinned(inst, dt)` 推进 `curTime += dt*speed`（一次性 clip 到 dur 停住并置 `finished=true` 供玩法/自检用）。两阶段加速只改 `speed`：`Skill_Charge` 冲刺段（1.0–1.5s）/`Attack_Roll`（1.2–2.0s）/`Attack_Leap`（0.9–1.4s）加速示例见 §1.1。
- 可选：状态机/混合暂时不用做（`敌人动画设计.md` 说切换/混合归代码，先支持「单 clip 播放 + 名字索引 + 循环/一次 + 速度 + 结束事件」即可；Hurt 打断前摇等由上层玩法控制）。
- 四元数 slerp/STEP/CUBICSPLINE 采样复用现有 `applyChannel`；敌人数据全 LINEAR；采样后无 NaN（自检覆盖全部 44 clip）。

### 3.5 覆盖层显隐与实例显示
- 需要在 `FrameState` 增加敌人级开关（建议最少）：
  - `bool showEnemies = true;`（总开关）
  - `bool enemyShield[7]` / 或 `bool enemyOverlay[7]`（按 `assetId` 索引；默认 true = 护盾/污染层显示；对应 `OVERLAY_*` 节点：Messenger 2 个、Warden 2 个、Nightwatch 2 个、Millstone 3 个根须、Sludge `OVERLAY_SludgeShell`、AshGuard `OVERLAY_AshShield`；Knight 无）。实现可在 `resolve()`：`if (it.isOverlay) visible = st.enemyOverlay[enemyIdx];`（敌人 `assetId` 形如 `"enemy_knight"` 等，或在 `DrawItem` 里存 `enemyIndex`）。
  - 可选：`bool enemyVisible[7]` 单独显示（Liberate 后可隐藏）。
- 现有 `resolve()` 的 `it.isOverlay` 只对 `windmill/watermill/beacon/windwatch/tidegate/emberhold` 判可见性；敌人 `assetId` 不在列表时默认 **visible=true**（但 `isOverlay` 若为 true 且未命中分支——注意现有 `if (visible && it.isOverlay) { ... }` 分支中没有默认保持：敌人 `isOverlay=true` 会走完不改变 visible → 仍可见 ✓；补上敌人分支更清晰）。
- `OVERLAY_*` 也是蒙皮网格，按 `skinIndex` 正常蒙皮并受顶点色/阴影；隐藏即不画（仍可保留 TBO 更新）。
- PART（`PART_Weapon/PART_Cape/PART_Mill/PART_Arm_*/PART_Ember_*/PART_Sword/PART_Shield`）都是蒙皮网格节点：`nodeName` 保留，**不做 `resolve()` 的程序旋转/平移**（现有静态 PART 分支只匹配 `PART_Blades/Wheel/Vane/Bridge/Fuel`，天然不命中；不要给敌人新增 PART 程序动画）。
- `COL_*` 跳过渲染。

### 3.6 节点/索引细节
- `JOINTS_0` 是 `UNSIGNED_BYTE`（cgltf：`cgltf_accessor_read_float` 或 `cgltf_accessor_read_uint` 均可；读成 float 的向量再转 int 即可，别假设 float 类型）；`WEIGHTS_0` 是 FLOAT（兼容 normalized ubyte/ushort 写法更稳）；`COLOR_0` 是 normalized USHORT VEC4（`cgltf_accessor_read_float` 会自动归一化到 0..1，需验证 cgltf 版本确实处理 normalized——现有静态加载路径已读过同样格式的 COLOR_0，可直接复用同一读取函数）。
- `skins[0].skeleton` 可能指向 `<ID>_Rig` 节点；节点名唯一；`ANCHOR_*` 节点没有 mesh/skin；它们与骨骼的父子关系由 `nodes[].children` 给出（现有 parent/topo 构造通用，遍历即可）。
- 每个 glb 只有一个 skin，但代码按「每 mesh 节点取其 `node->skin`」更稳（按 skin 建实例；本批每文件 1 skin）。

---

## 4. 建议的数据结构（可直接照抄改）

```cpp
// scene.h
struct SkinnedInstance {
    std::string id;                       // "character"(Nexo) / "enemy_knight" ...
    std::string sourceFile;
    glm::vec3 place{0.0f};                // Blender world（Nexo 由 charPos 同步）
    float yaw = 0.0f;                     // 弧度，绕 Blender Z；敌人默认 0（朝 -Y）
    bool isCharacter = false;             // Nexo（贴图、Idle/Walk/Run 索引兼容）

    // ---- 与现有 SkinnedCharacter 相同的一套骨架/动画数据（可复用结构体或直接内含）----
    int nodeCount = 0, jointCount = 0;
    std::vector<int> parent, topoOrder, joints;
    std::vector<glm::vec3> defT, curT; std::vector<glm::quat> defR, curR; std::vector<glm::vec3> defS, curS;
    std::vector<glm::mat4> ibm, global;
    std::vector<AnimClip> clips;          // 敌人：保持 glb 顺序/名字；Nexo：保留 Idle/Walk/Run 归一化
    GLuint jointTbo = 0, jointTex = 0;

    // ---- 动画播放状态 ----
    int curClip = -1; float curTime = 0.0f; float speed = 1.0f; bool playing = false; bool loopClip = true;

    // ---- 网格/锚点 ----
    std::vector<int> itemIndices;         // DrawItem 索引（多网格共用本实例 TBO）
    struct BoundAnchor { std::string name; int node = -1; };
    std::vector<BoundAnchor> anchors;     // 每帧 world = place + C * global[node]

    // stats
    int vertCount = 0, triCount = 0;
};

struct Scene {
    std::vector<DrawItem> items;
    std::vector<SkinnedInstance> skins;   // [0]=Nexo, 1..7=敌人（推荐）；或单独 vector enemies + character 兼容层
    std::vector<Anchor> anchors;          // 现有静态锚点保留；敌人动画锚点也可同步写进这里（按 name/assetId 唯一定位）
    bool hasCharacter = false; int charItemIndex = -1; // 兼容保留（或指向 skins[0]）
    // bool hasEnemies = false; int enemySkins[8] ...
};

struct DrawItem {
    // 现有字段...
    int skinIndex = -1;                   // -1=静态（旧 isSkinned=false）；>=0 指向 Scene::skins
    bool hasVColor = false;               // 是否有 COLOR_0（敌人=true；Nexo=false）
    int enemyIndex = -1;                  // 0..6，便于 overlay 显隐/玩法索引；-1 非敌人
};
```

```cpp
// scene.cpp —— 通用加载（由 loadCharacter 改造为 loadSkinned(Scene&, id, path, place, isCharacter, err)）
// 1) cgltf_parse_file/load_buffers；2) 建 parent/topo/defT/R/S（照抄旧 L823-859）
// 3) 找 skin：优先节点带 skin 的节点；收集所有 node->mesh 节点：
//    - 有 node->skin：蒙皮节点 → 建 DrawItem（VAO 含 pos/normal/uv/color(loc2)/joints(loc5)/weights(loc6)、索引；hasVColor=COLOR_0 存在；skinIndex=instIdx）
//    - 无 skin 且名字以 "COL_" 开头：仅累计 colTris / 跳过
//    - 无 skin 其他：静态网格（若未来出现）
// 4) 收集 anchors：遍历所有节点名以 "ANCHOR_" 开头 → inst.anchors.push({name, nodeIdx})（并可选加入 scene.anchors，assetId=id）
// 5) 解析全部 animations（改造旧 L982-1020），敌人不要 Idle/Walk/Run 重排；Nexo 才重排
// 6) 建 TBO（旧 L1042-1050）；push_back 到 scene.skins

void SceneRenderer::updateSkinned(Scene& scene, SkinnedInstance& in, float dt) {
    if (in.curClip < 0 || in.curClip >= (int)in.clips.size()) return;
    const AnimClip& clip = in.clips[in.curClip]; float dur = std::max(clip.duration, 1e-4f);
    if (in.playing) in.curTime += dt * in.speed;
    float tt;
    if (in.loopClip) { tt = std::fmod(in.curTime, dur); if (tt < 0) tt += dur; }
    else { if (in.curTime >= dur) { in.curTime = dur; in.playing = false; } tt = std::clamp(in.curTime, 0.0f, dur); }
    in.curT = in.defT; in.curR = in.defR; in.curS = in.defS;
    for (const AnimChannel& c : clip.channels) applyChannel(c, tt, in.curT, in.curR, in.curS);
    // global（topoOrder，同旧 L1091-1101）
    ...
    // jointMat[j] = global[joints[j]] * ibm[j] → 上传 in.jointTbo（同旧 L1103-1110）
    // 锚点全局矩阵就是 in.global[node]
}
```

```cpp
// draw(): resolve() 内
if (it.skinIndex >= 0) {
    const SkinnedInstance& in = scene.skins[it.skinIndex];
    model = glm::translate(glm::mat4(1.0f), in.place) * glm::rotate(glm::mat4(1.0f), in.yaw, glm::vec3(0,0,1)) * it.baseModel;
    // it.baseModel 对敌人 = C（gltfToWorldMatrix）；Nexo 同旧（baseModel=C，charPos/charYaw 由 in.place/in.yaw 提供）
    return true;
}
// 阴影 pass / 主 pass 循环内：
glActiveTexture(GL_TEXTURE2);
glBindTexture(GL_TEXTURE_BUFFER, it.skinIndex >= 0 ? scene.skins[it.skinIndex].jointTex : 0);
glUniform1i(suSkinned, it.skinIndex >= 0 ? 1 : 0);
glUniform1i(suUseVColor, it.hasVColor ? 1 : 0);   // 主 VS 新增
// 主 VS：vColor = (uUseVColor == 1) ? aColor : vec4(1.0);
```

---

## 5. 分步任务（T1–T8，建议按序提交）

| 步骤 | 做什么 | 验收 |
|---|---|---|
| **T1 重构数据层** | `SkinnedCharacter` → `SkinnedInstance`（或保留旧结构体 + 新 `enemySkins` vector）；`DrawItem` 增 `skinIndex/hasVColor/enemyIndex`；Nexo 逻辑迁移（行为/自检/截图不变） | 现有 `--selftest` 21 图 + 全部断言 PASS（Nexo 正常） |
| **T2 通用加载器** | 由 `loadCharacter` 拆出 `loadSkinned(scene, id, path, place, isCharacter, err)`：遍历全部 skinned mesh 节点建多个 DrawItem（VAO 含顶点色 loc2）、收集 `ANCHOR_*`、解析全部 clip（敌人不重排）、TBO | 加载 7 个 `_anim.glb` 成功：分别 7/9/9/9/8/3/6 个蒙皮 item、18/19/19/19/6/6/6 关节、5/7/7/7/6/6/6 clips、关节/剪辑名与 §1.1 一致、无贴图 |
| **T3 顶点色 shader** | 主 VS 加 `uUseVColor`，替换 L107 的 `uSkinned` 硬编码；VAO 颜色属性；draw 设 uniform；按需给发光点（`Sludge_Core_Glow` 等）标 Seal/颜色 | 敌人显示正确颜色（暗甲+徽记/余烬/水蓝点等），Nexo/静态场景颜色不变 |
| **T4 多实例播放** | `updateSkinned(inst, dt)`：循环(`_loop`)/一次(clamp 停末帧)、speed、`playing/finished`、按名字查 clip；每帧主循环更新 7 个敌人（先全都播 `Idle_loop` 验证）；`place` 列表见 §1 | 7 个敌人同屏站立/待机（Millstone 磨盘自转、AshGuard 浮动）；改 speed 生效；播一次 clip 停末帧不回跳；全部采样无 NaN |
| **T5 多 TBO 渲染与阴影** | resolve/draw/阴影 pass 按 `skinIndex` 取 model 与绑定 `jointTex`；`uSkinned` per item；敌人受光+阴影正常；`COL_*` 不画 | 7 个敌人 + Nexo 同屏正确；阴影随骨骼（摆姿势影子变形）；无 GL 错误 |
| **T6 锚点与显隐** | 每帧对 7 个敌人重算 `ANCHOR_*` 世界坐标（`place + C*global[node]`，同步到查询接口/`scene.anchors`）；`FrameState` 加 `showEnemies`/`enemyOverlay[7]`（或按 assetId），resolve 处理敌人 overlay；`Liberate` 的 root scale/位移正常 | 播 `Attack_Slash` 时 `ANCHOR_sword_tip` 从静止移动 >0.3m；`AshGuard` 隐藏 `OVERLAY_AshShield` 生效；Millstone 三团根须可分别隐藏；`Hurt/Idle ` 正常 |
| **T7 玩法/演示接入（可最小）** | `main.cpp`：7 个 `_anim.glb` 加到场景（place 见 §1）；ImGui 新增「敌人动画（阶段 B）」面板（选敌人 / 选 clip / 速度 / 播放暂停 / overlay 显隐 / 显示开关）；selftest 增加断言与 2 张攻击姿势截图（如 Knight `Attack_Slash` t=0.94、AshGuard `Attack_Swipe` t=1.0 / Warden `Skill_WaterRing` t=1.3）；README 补节 | selftest 新断言 PASS + 截图正常；面板可逐 clip 预览 |
| **T8 回归/清理** | 全量 `--selftest`：原 21 图 + 新 2 图、断言全 PASS；确认阶段 A 9 外部 glb + 6 室内 glb 不受影响；无 GL error；更新 README/§26 注记 | `==== selftest: … 0 failure(s) ====` |

> 估算：T1–T3 约半天，T4–T6 约半天到 1 天（取决于现有 `scene.cpp` 的改动细致度），T7–T8 约半天；全部为 `scene.h/scene.cpp/main.cpp` 内改动，不新增第三方库（已有 cgltf/glm/glad）。

---

## 6. 自检/测试清单（建议直接写进 `--selftest`）

对 7 个文件逐个 `check(...)`：
1. 加载成功；`skin` 关节数 = 18/19/19/19/6/6/6；蒙皮 DrawItem 数 = 7/9/9/9/8/3/6；`COL_*` 项未渲染（`colTris` 各 32）。
2. clips 数量 = 5/7/7/7/6/6/6；名字与时长（±0.02s）对照 §1.1 全 PASS；每 clip 通道数 = 关节数×3。
3. 每个 clip 取 t=0、dur/2、dur 及随机 3 点：采样后 `jointMatrix` 全有限（无 NaN/Inf）。
4. 顶点色：`hasVColor` 的蒙皮 item 数 = 全部蒙皮项；画出的敌人非纯白（可选截图目检）。
5. 锚点：静止时与阶段 A 同位置（误差 <0.01m；例：`AshGuard` 摆放 (-14.4,-16,10)，`ANCHOR_weak` 静止世界 = `(-14.4, -16.4, 11.42)`、`ANCHOR_fx_smoke` = `(-15.2, -16.84, 11.16)`）；播放 `Attack_Swipe`（AshGuard）t=0.7/1.0 时 `ANCHOR_fx_smoke` 位移 >0.3m；Knight `Attack_Slash` t=0.94 `ANCHOR_sword_tip` 位移 >0.5m。
6. 循环/一次：`Idle_loop` 在 t=dur 与 t=0 姿态一致（骨矩阵差 <1e-4）；`Attack_Slash` 在 t=dur 与 t=dur+0.2 姿态一致（clamp 末帧）；`Skill_Charge` 1.0–1.5 段加速（speed=2）时长仍落在 [0,dur]。
7. 回归：Nexo 3 clip/时长/采样、9 外部 glb 统计、六室内场景与原有 21 张截图不变。

---

## 7. 参考文件

- 规范：`资源/模型/ThreeTowers/OPENGL_AI接入规范.md` §25（多蒙皮改造清单/OpenGL 能力）、§26（交付清单/骨名/clip 表/锚点与 PART 说明）、§17–§24（阶段 A 静态各敌人数据）。
- 数据/脚本：`资源/模型/ThreeTowers/export/<ID>_anim.glb`、`<ID>_anim_export_report.txt`；`scripts/anim_rig_lib.py`、`scripts/anim_enemy_defs.py`、`scripts/build_enemy_anim.py`（仅参考用，不用改）；姿势预览 `previews/anim_<ID>_{windup,strike}.png`（可对照渲染结果）。
- 代码：`代码/ThreeTower/src/scene.h`（`Vertex/DrawItem/SkinnedCharacter/Scene/FrameState`）、`src/scene.cpp`（主 VS L34–112、阴影 VS L301–323、`loadCharacter` L804–1069、`updateCharacter` L1071–1111、`draw` L1113–1300）、`src/main.cpp`（`charPath` L449–459、Nexo 面板 L337+、selftest L536+）、`README.md`（现有 Nexo 蒙皮说明）。

> 注意：如发现游戏里需要调整动作数值（前摇/出手/后摇秒数、幅度），不要手改 glb——反馈给建模侧调 `scripts/anim_enemy_defs.py` 并重跑 `scripts/build_enemy_anim.py -- <EnemyID>` 重新导出即可（`敌人动画设计.md` 数值为初始值，可试玩后微调）。

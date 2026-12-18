# ThreeTower — 《三塔之村》OpenGL 场景查看器 + 玩法底层

C++20 + OpenGL 4.5 Core + GLSL 450 的 Visual Studio 工程，第三方依赖都在 `third_party/`（无需 vcpkg）。
已加载并渲染：`资源/模型/ThreeTowers/export/` 的 9 个外部 glb、主角 Nexo、7 个敌人蒙皮 glb（`*_anim.glb`，44 clip）。
**已实现玩法底层（M1a）**：16-bit 高度图采样、胶囊角色控制器（贴地 / 重力 / 跳跃 1.0m / 土狼时间 / 跳跃缓冲 / 坡度限制 / 边界）、第三人称跟随相机与鼠标视角、`--game` 与 `--game-selftest`。
**尚未加载**：6 个室内 `scene_*.glb`；场景切换 / `COL_*` 碰撞 / 渲染补齐见 `docs/下一步开发计划.md` M1b–M1c。

> 状态同步：2026-12-19。项目整体状态见 `docs/项目现状.md`；已确认决策见 `docs/开工前评审纪要.md`；玩法计划见 `docs/下一步开发计划.md`。

## 快速开始

1. VS 打开 `ThreeTower.slnx`，平台选 **x64**（工具集 v145），F5 运行（1280×720 + ImGui 面板）。注意 `x64/` 被 `.gitignore` 忽略，clone 后需先构建，仓库里没有现成 exe。
2. 自检：`cd 代码\ThreeTower\x64\Release` 后运行 `ThreeTower.exe --selftest selftest_shots`，应全部 PASS，结尾 `0 failure(s)`，输出 23 张截图到 `selftest_shots/`。exe 需在仓库目录树内运行（程序会向上查找 `资源/模型/ThreeTowers/export`）。
3. 游戏模式（M1a）：`ThreeTower.exe --game`（默认出生麦溪村）；`ThreeTower.exe --game --spawn -45 20` 可指定出生点 X Y（Z 取地形高度）；Esc 暂停并释放鼠标。
4. 玩法自检（无窗口）：`ThreeTower.exe --game-selftest`，结尾应为 `0 failure(s)`。

## 已实现

- **光照**：太阳方向光 + 半球环境光（白昼↔黄昏滑块）、4096² PCF 太阳阴影、Blinn-Phong 高光、渐变天空 + 太阳光晕、HDR + Bloom + ACES + 暗角、最多 8 盏暖色点光（`ANCHOR_flame` / 余烬岗火盆）。
- **场景状态**：三座建筑污染 / 解放（`OVERLAY_*` 显隐、`SEAL_*` 发光、`PART_Blades/Wheel` 转动、`PART_Fuel`）；三座堡垒污染层；潮闸堡水位 0–4 浮桥（水位 2 上浮 +0.40m）；草风摆 / 河流流动 shader。
- **玩法底层（M1a，`src/game/`）**：
  - `json`：轻量 JSON DOM 解析（地形元数据、后续玩法数据与存档共用）。
  - `terrain`：读取 `terrain/terrain_meta.json` + `terrain_height_1025.png`（`stbi_load_16_from_memory` 16-bit，双线性采样）；`heightAt` / `normalAt` / `slopeDegAt` / 地标列表；区域 −150..150m、z −4..76m。
  - `player`：胶囊 r0.4×h1.7（原点=脚底）；移速 6 m/s；跳跃 1.0m（离散补偿，实测顶点 1.001m）；重力 20 m/s²；坡度上限 42°；土狼时间 0.10s、跳跃缓冲 0.12s；边界 ±149m。
  - `session`：60Hz 固定步长；第三人称跟随相机（目标=头顶 1.35m，距离 6.5m 可滚轮 3–12m，鼠标视角，俯仰夹紧，沿目标→相机射线检查高度图防穿地）；`GLFW_CURSOR_DISABLED` 捕获鼠标；Esc 暂停/释放鼠标；HUD；复用 Nexo 蒙皮（`Idle`/`Run` 为一次性 clip，在会话内手动循环）。
  - `selftest`：`--game-selftest` 无窗口自检（22 项）。
- **主角 Nexo**：GPU 蒙皮 `Idle / Walk / Run`；查看器模式下 WASD 在固定 z=10 平面移动；`--game` 模式由 `PlayerController` 驱动贴地 / 跳跃 / 相机。
- **敌人（阶段 B 多蒙皮）**：`SkinnedInstance` 每实例独立骨架 / TBO / 播放状态；`loadSkinned()` 加载全部蒙皮网格与顶点色；`play()` 按名切 clip；`updateSkinned()` 循环 `*_loop`、一次性 clip 停末帧置 `finished`；`ANCHOR_*` 每帧随骨骼重算。
- **ImGui 面板**：机位、显隐、建筑 / 堡垒状态、水位、光照、角色、敌人动画与覆盖层开关。

## 操作

| 操作 | 作用 |
|---|---|
| 左键拖动 / 右键拖动 / 滚轮 | 旋转视角 / 平移 / 缩放（查看器模式） |
| 数字键 1–9 | 预设机位（查看器模式） |
| 左侧面板 | 切换状态、播放敌人 clip、调光照等（查看器模式） |
| `--game`：W A S D / 空格 | 相对相机方向移动 / 跳跃 |
| `--game`：鼠标移动 / 滚轮 | 旋转视角 / 缩放距离 |
| `--game`：Esc | 暂停并释放鼠标（再按恢复） |

## 自检内容（`--selftest`）

- 9 个外部资产：节点 / 分类数 / 三角面 / 锚点坐标校验
- 角色与 7 个敌人：关节数、网格数、clip 名与时长、采样无 NaN、`Idle_loop` 首尾一致、一次性 clip 停末帧、锚点随骨骼位移
- 无 GL 错误；输出 23 张 1280×720 截图

## 玩法自检（`--game-selftest`，无窗口）

- 地形：`terrain_meta.json` + 16-bit 高度图加载、尺寸 1025×1025、z 范围 −4..76、7 个地标、9 个已知点高程（村庄 / 三建筑 / 三堡垒 / 两建筑门前）
- 角色：出生贴地、1 秒行走 ≈ 6m 且贴地、跳跃顶点 1.001m 并落回地面、>42° 上坡被阻挡、越界出生与行走被夹紧

## 目录结构

```
ThreeTower/
├── ThreeTower.slnx / ThreeTower.vcxproj(.filters)
├── src/
│   ├── main.cpp        窗口 / 相机 / 光照与阴影参数 / ImGui 面板 / 预设机位 / --selftest / --game 入口
│   ├── scene.h/.cpp    glb 加载、顶点缓冲、着色器、绘制
│   ├── post.h/.cpp     HDR + Bloom + ACES 后处理
│   ├── stb_impl.cpp    cgltf / stb_image / stb_image_write 实现单元
│   └── game/
│       ├── json.h/.cpp     轻量 JSON DOM 解析（元数据 / 玩法数据 / 存档）
│       ├── terrain.h/.cpp  terrain_meta.json + 16-bit 高度图采样、法线、坡度、地标
│       ├── player.h/.cpp   胶囊角色控制器（贴地 / 重力 / 跳跃 / 坡度 / 边界）
│       ├── session.h/.cpp  游戏会话：输入、固定步长、跟随相机、Nexo 动画、HUD
│       └── selftest.h/.cpp --game-selftest 无窗口自检
├── third_party/        GLFW 3.4、glad(GL 4.5)、GLM 1.0.1、ImGui 1.91.8、cgltf、stb
└── x64/Release/        ThreeTower.exe + glfw3.dll + selftest_shots/
```

## 尚未包含（下一步）

- `COL_*` 三角碰撞体与动态 `COL_PART_*` 同步（M1b）；查看器模式的角色仍固定在 z=10 平面（仅 `--game` 使用新控制器）
- 6 个室内场景 `scene_*.glb` 的加载与渐黑切换、checkpoint 存档（M1b）
- 渲染补齐：透明 `M_Corrupt`/`Shade`、逐节点 `OVERLAY_*`、锚点 extras、室内光照 preset、灯上限 16（M1c）
- 敌人按 `ANCHOR_enemy_*` 站位、AI 状态机与战斗；魔法与反应表；堡垒试炼 / 建筑谜题 / Boss
- VFX 最小系统（M2）与音效（D3 暂缓）

## 模型更新兼容约定

- 节点前缀 `OVERLAY_ / PART_ / SEAL_ / PROP_ / COL_ / ANCHOR_` 与关键节点名不要改；污染层保持独立节点
- 原点=地面中心、正门朝 Blender **-Y**、`place` 不变；材质名保留（`M_Stone / M_Wood / M_Roof / M_Accent / M_Seal / M_Corrupt`）；顶点色 `COLOR_0` 线性
- 只细化网格或加 `PROP_*` 装饰时零改动；新增可动件需在 `resolve()` 加分支

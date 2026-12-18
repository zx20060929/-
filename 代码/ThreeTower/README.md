# ThreeTower — 《三塔之村》OpenGL 场景查看器

C++20 + OpenGL 4.5 Core + GLSL 450 的 Visual Studio 工程，第三方依赖都在 `third_party/`（无需 vcpkg）。
已加载并渲染：`资源/模型/ThreeTowers/export/` 的 9 个外部 glb、主角 Nexo、7 个敌人蒙皮 glb（`*_anim.glb`，44 clip）。
**尚未加载**：6 个室内 `scene_*.glb` 与玩法逻辑（见文末「尚未包含」）。

> 状态同步：2026-12-18。项目整体状态见 `docs/项目现状.md`；玩法待办与开发计划见 `docs/玩法开发说明.md` §9 与 `docs/下一步开发计划.md`。

## 快速开始

1. VS 打开 `ThreeTower.slnx`，平台选 **x64**（工具集 v145），F5 运行（1280×720 + ImGui 面板）。注意 `x64/` 被 `.gitignore` 忽略，clone 后需先构建，仓库里没有现成 exe。
2. 自检：`cd 代码\ThreeTower\x64\Release` 后运行 `ThreeTower.exe --selftest selftest_shots`，应全部 PASS，结尾 `0 failure(s)`，输出 23 张截图到 `selftest_shots/`。exe 需在仓库目录树内运行（程序会向上查找 `资源/模型/ThreeTowers/export`）。

## 已实现

- **光照**：太阳方向光 + 半球环境光（白昼↔黄昏滑块）、4096² PCF 太阳阴影、Blinn-Phong 高光、渐变天空 + 太阳光晕、HDR + Bloom + ACES + 暗角、最多 8 盏暖色点光（`ANCHOR_flame` / 余烬岗火盆）。
- **场景状态**：三座建筑污染 / 解放（`OVERLAY_*` 显隐、`SEAL_*` 发光、`PART_Blades/Wheel` 转动、`PART_Fuel`）；三座堡垒污染层；潮闸堡水位 0–4 浮桥（水位 2 上浮 +0.40m）；草风摆 / 河流流动 shader。
- **主角 Nexo**：GPU 蒙皮，`Idle / Walk / Run`；WASD 移动 + 镜头跟随（固定在 z=10 平面）。
- **敌人（阶段 B 多蒙皮）**：`SkinnedInstance` 每实例独立骨架 / TBO / 播放状态；`loadSkinned()` 加载全部蒙皮网格与顶点色；`play()` 按名切 clip；`updateSkinned()` 循环 `*_loop`、一次性 clip 停末帧置 `finished`；`ANCHOR_*` 每帧随骨骼重算。
- **ImGui 面板**：机位、显隐、建筑 / 堡垒状态、水位、光照、角色、敌人动画与覆盖层开关。

## 操作

| 操作 | 作用 |
|---|---|
| 左键拖动 / 右键拖动 / 滚轮 | 旋转视角 / 平移 / 缩放 |
| 数字键 1–9 | 预设机位（总览 / 麦溪村 / 风车 / 水车 / 烽火塔 / 风语哨垒 / 潮闸堡 / 余烬岗 / 河谷） |
| 左侧面板 | 切换状态、播放敌人 clip、调光照等 |

## 自检内容（`--selftest`）

- 9 个外部资产：节点 / 分类数 / 三角面 / 锚点坐标校验
- 角色与 7 个敌人：关节数、网格数、clip 名与时长、采样无 NaN、`Idle_loop` 首尾一致、一次性 clip 停末帧、锚点随骨骼位移
- 无 GL 错误；输出 23 张 1280×720 截图

## 目录结构

```
ThreeTower/
├── ThreeTower.slnx / ThreeTower.vcxproj(.filters)
├── src/
│   ├── main.cpp        窗口 / 相机 / 光照与阴影参数 / ImGui 面板 / 预设机位 / --selftest
│   ├── scene.h/.cpp    glb 加载、顶点缓冲、着色器、绘制
│   ├── post.h/.cpp     HDR + Bloom + ACES 后处理
│   └── stb_impl.cpp    cgltf / stb_image / stb_image_write 实现单元
├── third_party/        GLFW 3.4、glad(GL 4.5)、GLM 1.0.1、ImGui 1.91.8、cgltf、stb
└── x64/Release/        ThreeTower.exe + glfw3.dll + selftest_shots/
```

## 尚未包含（玩法侧待做）

- 地形高度采样 / 跳跃 / 碰撞（`COL_*` 只统计三角面，未建碰撞体）；角色固定在 z=10 平面
- 6 个室内场景 `scene_*.glb` 的加载与渐黑切换
- 敌人按 `ANCHOR_enemy_*` 站位、AI 状态机与战斗；堡垒试炼 / 门 / 水位状态机
- 音效与粒子

## 模型更新兼容约定

- 节点前缀 `OVERLAY_ / PART_ / SEAL_ / PROP_ / COL_ / ANCHOR_` 与关键节点名不要改；污染层保持独立节点
- 原点=地面中心、正门朝 Blender **-Y**、`place` 不变；材质名保留（`M_Stone / M_Wood / M_Roof / M_Accent / M_Seal / M_Corrupt`）；顶点色 `COLOR_0` 线性
- 只细化网格或加 `PROP_*` 装饰时零改动；新增可动件需在 `resolve()` 加分支

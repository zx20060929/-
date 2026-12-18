# 《三塔之村》

旅行魔法师莱娅用风、水、火三种魔法，解开三座被黯蚀污染的建筑的封印：先到三座堡垒通过试炼、击败空甲队长取得元素宝珠，再进入建筑内部解谜、解放守护者。

> 课程设计 · C++20 / OpenGL 4.5 / GLSL / Windows

## 目录

| 路径 | 内容 |
|---|---|
| `代码/ThreeTower/` | OpenGL 场景查看器（C++20 + GLFW / glad / GLM / cgltf / ImGui） |
| `资源/模型/ThreeTowers/` | 模型资产：`export/` 导出 glb、`ThreeTowers.blend` 主工程、`scripts/` 建模脚本、`previews/` 预览图、`deliver/` 独立查看副本 |
| `资源/角色/NexoITCH/` | 主角 Nexo 模型与动画 |
| `玩法设计/` | 玩法设计方案 |
| `故事/` | 故事稿 |
| `玩法开发说明.md` | 给玩法实现队友的接口速查（AI 用） |
| `资源/模型/ThreeTowers/OPENGL_AI接入规范.md` | 完整技术规范（AI 用） |

## 当前状态

- **场景与模型：已完成**。外部 9 个 glb（地形 / 草地 / 河流 / 三座建筑 / 三座堡垒）、6 个室内场景、8 个敌人静态 glb、7 个敌人蒙皮动画 glb（44 clip）、主角 Nexo。
- **引擎渲染：已完成**。已加载全部外部资产、Nexo、7 个敌人动画；光照 / 阴影 / HDR Bloom / 草风摆 / 河流动画 / 封印 / 污染层 / 可动件；`--selftest` 23 张截图全部 PASS。
- **玩法：待做**（另一队友负责）。待办清单见 `玩法开发说明.md` §9。

## 快速开始

- **运行查看器**：VS 打开 `代码/ThreeTower/ThreeTower.slnx`（x64），F5；或直接运行 `代码/ThreeTower/x64/Release/ThreeTower.exe`。
- **自检**：`cd 代码/ThreeTower/x64/Release` 后运行 `ThreeTower.exe --selftest selftest_shots`（应全部 PASS，输出 23 张截图）。
- **看模型**：`资源/模型/ThreeTowers/previews/` 看总览与各资产预览；单资产用 `deliver/` 下独立 `.blend` 副本。
- **重建模型**：`资源/模型/ThreeTowers/scripts/`（Blender 5.3，`build_*.py` / `finalize_*.py`）。

## 文档分工

- **人读**：本文件、`代码/ThreeTower/README.md`、`资源/模型/ThreeTowers/scripts/PROGRESS.md`、`deliver/*/README.md`
- **AI 队友**：`玩法开发说明.md`、`OPENGL_AI接入规范.md`
- **设计**：`玩法设计/三塔之村_玩法设计.md`、`故事/三塔之村_故事稿.md`

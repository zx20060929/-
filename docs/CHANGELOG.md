# 开发日志（CHANGELOG）

> 记录项目里程碑与重要变更；每条一句话说明「做了什么 / 改了哪些路径 / 如何验证」。
> 新条目追加在最上方。功能开发请同时更新 `docs/项目现状.md` 对应状态。

## 2026-12-28 · docs: 清理过期文档并校准保留文档

- **删除已过期的一次性过程文档**（均可从 git 历史取回）：`docs/下一步开发计划.md`、`docs/交接说明_队友B.md`、`docs/开工前评审纪要.md`、`docs/全量玩法实施计划.md`、`docs/可玩性审查与修复方案.md`、`docs/游戏测试问题汇总.md`、`docs/游戏测试问题汇总_2026-12-23.md`；仓库内已跟踪的过期 `.trae/documents/` 实施计划与 `.trae/specs/fix-indoor-camera-and-sprint/` 任务卡一并删除；经用户确认后，工作区原有的未跟踪残留（`nul`、`代码/ThreeTower/selftest_out.log`、`.trae/documents/` 下 2 篇未跟踪旧方案）亦已删除，清理后工作区干净。
- **保留并更新**：`docs/README.md`（索引与维护规则，登记当前保留文档与清理规则）、`docs/项目现状.md`（重写为当前状态权威摘要：进度总览、仓库/分支、系统现状、资产、仅剩的 7 项验收缺口、文档地图、禁区；清除全部 G0–G10 / M1–M7 历史流水）、`docs/玩法开发说明.md`（更新状态为 2026-12-28，补充 §1.2 体验优化资产，重写 §9 为当前实现与待办，移除已删文档引用）、`docs/Agent自动化测试说明.md`（更新为 444 项基线、补充 `--no-debug` 与 2026-12-28 体验优化后 Agent `cast(mode=charged)` / `full_clear.py` 尚未适配与回归的说明，新增 §10 协议状态）、`docs/游玩体验优化方案.md`（状态由“尚未实施”改为“主体已实施，保留供溯源”）、`AGENTS.md`（权威顺序与当前阶段改为收尾验收，去掉已删文档的引用）、`README.md`（目录树 / 状态 / 文档导航 / 团队状态同步 444 项与 Akari/Miya）、`代码/ThreeTower/README.md`（重写为当前最终键位、系统清单 444 项自检与待验收项，移除 Nexo / 22 音效 / 6 配乐 / 315 项等过期描述）、`玩法设计/三塔之村_玩法设计.md` 与 `故事/三塔之村_故事稿.md`（文首加入实现定稿差异注记）。
- **验证**：纯文档提交；提交前重跑现有 MSVC `Release|x64` 构建：`--game-selftest` **444 PASS / 0 failure(s)**；`--selftest selftest_shots` **23 张截图 / 109 项 / 0 failure(s)**；`--puzzle-check all` **5/5 PASS**。

## 2026-12-28 · feat: 实施三塔之村游玩体验优化（P0 止血 / 元素场 / 闪避锁定 / 四原型怪 / Boss 重构 / 骑帚 / 牵星线 / 叙事 / 手记地图 / 音频 / 资产）

- **P0 止血**：`lock_on.h` 新增唯一 `camAnglesToward` / `rankLockCandidates` / `nextLockCycleIndex` / `applyCameraZoomWheel`（修正锁定 yaw 偏 90°、pitch 反号；普通滚轮只缩放镜头 3–12m，不再切元素）；`tickVillage` 增加外景守卫（室内不跑宝箱/村民/提示）；`input.cpp` 新增 `updateModal` 模态清理（保留 UI 导航键、清掉 LMB held 防误发弹，重捕光标 `suppressBasicTimer_ 0.15s`）；`--game` 正式模式默认关闭 F1–F5/F12 调试作弊并默认不采样手柄（`--debug` / `--gamepad` 显式开启）；`showPuzzleHint` 重做打分（Boss/宝珠/交互 > 普通机关 > 可选副水道，含 Boss 新提示 key）；`boss.onShieldProgress` 秒数制、删除输出窗口每 4s 反击；近战前摇锁向与预警一致；新游戏存在旧档时先弹二次确认（取消不改旧档，确认前备份 `.bak`）；暂停菜单提示开关也持久化。
- **核心魔法与闪避**：新增 `field_magic.h/.cpp`（`FieldChargeController` 1.0s 蓄力/2.5s 自动释放/早松取消/闪避取消/前摇缓冲；`FieldMagicSystem` 三系脱手场持续 5s、独立 CD 4s、总数上限 2、离散目标 AoE 隔离 + 释放直瞄单次、S3 灯座单场绑定最近一盏、炎旋/蒸汽爆融合、蒸汽云遮视线、`resolveFieldLanding`）；`combat.h/.cpp` 拆出 `chargedCooldown_[3]`、`fieldMode_`、左 Ctrl `tryDodge`（曲线位移 4.5m/0.35s、无敌 0.30s、CD 0.65s、空中限 1 次、前 0.25s 重力 0.25）、`applyExternalEnemyDamage`、`removeProjectilesByIndices`、`applyPlayerWetSlow`、水洼/燃烧区元素互动；`spells.json` 改 `RMB_charge_release_field`（风 3m/5m/1.2dps、水 3.2m/4m/1.4、火 3m/4m/1.6，独立 4s CD）；`player.json` 加 `dodge`；`texts.json` / `player.json.notes` 更新操作文案。
- **闪避与锁定镜头**：`session_experience.cpp` 实现场蓄力/落点预览环/融合爆发与图鉴、敌弹对消、场世界互动；锁定改为相机前向评分循环切换，鼠标移动不再解除锁定，相机按 `camAnglesToward` 指数平滑；骑帚加速 FOV +6°。
- **四原型普通怪**：`ai.h/.cpp` 重写为骑士锁向重劈（R2.5/105°/0.85s）与举盾冲锋（4.5–9.5m 前摇 1.0s/9m/s/撞墙 1.2s/风弹打断 1.0s）、风蚀影扑袭（锁落点 1.3m 圈/0.65s 硬直/空中免接触伤）、水蚀影三连水泡（10m/s 带减速/可弹体对消/风场偏转）、火蚀影 0.95s 膨胀自爆（3m/1 心/伤邻近敌；水弹浇灭眩晕 1.5s 冷却 4s）；`enemy_projectile.h/.cpp` 32 上限扫掠与对消；进攻令牌（普通 ≤2、Boss 战调 1）与环形游走；`AiQuery.sightObscured` 蒸汽致盲；`actor.*` 新增 `applyStunSeconds/applyWetCustom/forceKill/contactDamageDisabled`；`enemies.json` Knight HP4、Shade 本系 2 击/异系 3 击；`scenes.json` 外景/S4–S6 异色变体 `variantElement`。
- **Boss 与守护者重构**：`boss.h/.cpp` 前摇全锁向；输出窗口纯奖励（删每 4s 反击）；护盾衰减宽限 0.4s、连续 40s 无进展 `shield_stall` 狂怒（重生清零恢复护盾）；老磨盘 1.5s 破根 + 风场吹偏 45° 冲撞 + 撞墙 1.5s（奖励 +0.6s 根须进度）+ 拍地环波 4.5m；泥沼怪 2.0s 发光点 + 泼泥/跃砸 `armDelay 0.9s` 预警圈与锁点抛物线（`environment.h/.cpp` SurfaceZone 新增 `armDelay/armed` 与元素互动）；三队长差异化（信使长风场偏转 35°/二阶段冲刺收尾旋斩/召唤 2 只；治水官二阶段双圈间隔 0.65s + 三连水弹 `TripleBolt`；守夜长扇形喷火 6.5m/45°、二阶段落火点名 3 连 `MeteorWarn/MeteorImpact`）；灰烬守卫按 `lampRules` 实装「点灯—守灯」（基础火 4 发 0.6s、火场 0.6s 绑定最近一盏、水浇灭清进度并提示、一阶段 2 灯破盾、二阶段 3 灯累计守灯 10s（不足 3 盏 0.5/s 缓慢回落；6s 保护期/4.5s 固定轮换吸取 1.4s 前摇；风弹或 0.2s 风场打断并硬直 1.2s）、`LampStatus`/`BossTelegraph`、`LampExtinguishWindup/LampInterrupted/FireBreath/MeteorWarn/MeteorImpact/TripleBolt` 事件）；`session.cpp` 接入光门 E 回外景并 lock 门触发、探望 NPC（`metAfterLiberation:<i>` 持久化、对话阶段选择器、被解放村民到门口感谢后回原位）、NPC 阶段对话（22 条对话，`chooseNpcDialogueId`）。
- **外景骑帚**：新增 `broom.h/.cpp`（单态机 Mounting 0.45s/Riding/Dismounting 0.3s；巡航 14 / 加速 24m/s；巡航离地 3.5m、最低净空 0.9m、最高 min(地面+38,80)m；±145m 边界回推；前方地形预测爬升、COL 球体扫掠、Boss 圈/模态/进门自动收帚；`player.json` 外置参数在 `FieldMagicConfig/broom.h` 默认）；`prop_broom.glb` 水平烘焙后由 `ItemVisual` 跟随角色动画（`akari_game.glb` 新增 6 clip）、尾迹光点、相机高度/距离与 FOV、飞行配乐 `Flight`。
- **牵星线**：新增 `telekinesis.h/.cpp`（白名单 5 件木箱/木桶、球体扫掠防穿墙、HUD 抓取高亮、压板 0.4s 吸附一次奖励回满生命 + 3 篇补充日记 `diary.tk_diary_1..3`、深沟/门圈/3s 无支撑回安全位、玩家对非持物道具圆柱碰撞）；`资源/玩法数据/telekinesis.json` 三处坐标经地形/坡度验证；Exp 资产 `prop_crate_large/prop_barrel_large/experience_props.glb (GP_EP_Flatbread/Bread_Loaf/Scarf/TK_Pad)`；`texts.json` 日记 17→20 动态总数与提示。
- **叙事与终章**：新增 `narrative_data.h/.cpp` + `资源/玩法数据/narrative.json`（开场 3 镜头 21s、终章 6 镜头 56s、尾声 3 句、内置兜底）；开场/终章复用 `CinematicRuntime`（`opening_v2` / `ending_v2`，可跳过且跳过/播完同一收尾）；Miya 模型（Blender 缩放 0.781955 蒙皮 1.20m + 5 CC0 clip `idle_loop/idle_fold_loop/walk_loop/talk_loop/wave`）在开场/终章舞台与村口炉火旁出现；终章须在外景触发，`applyFinaleState` 写 `m6:finale` 与 `keepsake:scarf` 并切 21:00 晴朗；摘要显示用时/倒下/日记 n/20/融合 n/2/牵星线 n/3，两按钮（默认高亮「留下来继续看看」→ 留世界自由游并佩戴围巾；返回标题）；`ui.ending_stay` / 尾声 narratives 扩展。
- **手记/地图/字体/设置**：新增 `handbook.h/.cpp`（四页签模型 `HandbookModel`、地图 UV `mapWorldToUV/mapPlayerArrowScreenDir`、`buildLineSteps`、`computeHudCalmAlpha`、三页法术书《信使的铃/恰好的刻度/怕黑的灯》、动态日记清单）；`session_experience.cpp` 绘制 J/M 手记窗口（ImGui 四页签：旅路卡片与可选计数、1024² 羊皮纸地图与玩家箭头/地标状态（无传送）、法术与融合笔记+书页、20 篇日记列表与正文）；`settings.h/.cpp` + `saves/settings.json` 全局持久化（四路音量/FOV/灵敏度/反转Y/画质/全屏/关闭震动/关闭闪屏镜头动态/显示FPS/三提示开关，0.4s 防抖，与存档解耦）；离线工具生成 OFL 子集字体 `资源/字体/LXGWWenKaiLite-ThreeTower.ttf` / `MaShanZheng-ThreeTower.ttf`（与 `资源/字体/OFL/`）并在游戏 HUD 经 PushFont 使用（不改查看器默认字体）；暂停菜单扩充设置、键位与提示更新；HUD 增加三元素右键 CD 细柱/闪避徽记/FPS 小字/Boss 守灯条。
- **音频**：`audio.h/.cpp` 扩展 `Sfx` 22→55（新增 33 项 CC0 音效），`audio.json` 外置映射；优先级抢占 + 冷却；`AmbienceStream` 8 缓冲 7 轨环境音循环混音（`资源/音效/ambience/` 6 环境床 + `broom_whoosh_loop.wav`，等功率循环）；四总线音量与 `computeAmbienceMix` 导演（外景昼夜/雨/雾/高海拔/室内/近火/近水/骑帚速率）；脚步（草/石/木/水）、跳跃、落地、闪避 whoosh、融合/守灯/书页等播放钩子；`bgm.h/.cpp` 扩 7 首（新增 G 大调 120BPM `Flight`，原 6 首扩到 40–50s 多乐句，查表缓存总合成约 0.6–0.9s）；`BgmSelection.broomFlight` 接入。
- **资产（许可白名单）**：`资源/角色/Akari/akari_game.glb`（20 clip：前 14 不变 + `dodge_roll/broom_ride/broom_boost/broom_mount/broom_dismount/summon_broom`，239 节点）；`资源/角色/Miya/miya.glb`（CC0 基体 `char_villager_b` + 5 clip，199 关节，0 morph，1.20m）；`资源/模型/Experience/{prop_broom,prop_crate_large,prop_barrel_large}.glb + SOURCES.json/CREDITS.md`；`资源/模型/Gameplay/experience_props.glb`；`tools/experience/` 全套离线脚本（`verify_majo_manifest.py`、`build_akari_game.py`、`build_miya_blender.py`、`build_experience_props.py`、`build_font_subsets.py`、`bake_map.py`、`prepare_audio_assets.py`、`verify_all_outputs.py`）与 `ALL OK` 校验；`资源/音效/CREDITS.md` 扩充 40 条 CC0 来源；`资源/角色/Akari/akari_game_CREDITS.md`、`资源/角色/Miya/CREDITS.md`；`资源/界面/map_outdoor.png`（1024²）。
- **存档/测试/工程**：`save.h/.cpp` 升 v4（支持 v1/v2/v3→v4 迁移、`progress.diaryOrder`，仍写 `.tmp`+原子替换，测试确认 v5 拒绝与旧档字段缺省迁移）；新增 `selftest_experience.h/.cpp`（汇总 `EXP/P0/Field/DodgeLock/Enemy/Broom/Boss/TK/UIAudioSave` 断言并接入 `--game-selftest`；旧断言按 §0.4 规则更新，未删安全断言）；`--agent --no-debug` 硬开关返回 `DEBUG_DISABLED`，`--no-debug` 默认关闭调试热键并写入启动日志；`main.cpp` 支持默认进入游戏、`--viewer`、`--debug`、`--no-debug`、`--gamepad`、`NvOptimusEnablement/AmdPowerXpressRequestHighPerformance` 导出、F11 全屏切换、字体内存加载、`akari_game.glb` 游戏加载（查看器仍 akari.glb）；`ThreeTower.vcxproj` / `.filters` 登记新源文件并设 16MB 栈（自检大栈帧防溢出）；`x64/cmake_build/CMakeLists.txt` 同步；`tools/full_clear.py` S3 灯座改为血量告急才回检查点（P0-09）。
- **验证**：MSVC `Release|x64` 构建通过；`ThreeTower.exe --game-selftest`：**444 项 PASS / 0 failure(s)**；`ThreeTower.exe --selftest selftest_shots`：**23 张截图 / 0 failure(s)**；`--puzzle-check all` 5/5 PASS；`--game --new --shot` 实机截图确认开场 3 镜头舞台（村景 + 字幕）正常出图且无字体/资产加载错误；`--agent --port --no-debug` `hello` 报 `debug_disabled:true`、`debug` 返回 `DEBUG_DISABLED`；`tools/experience/verify_all_outputs.py` 输出 `ALL OK`。**未完成/待人工**：真实窗口 SendInput 三轮、`strict_clear.py` 两逆序纯步行与骑帚专项、用户盲玩 30 分钟、`full_clear.py` 全流程回归与最终免安装 zip；上述列于 `docs/项目现状.md` §5。

## 2026-12-28 · docs: 制定三塔之村游玩体验优化方案（72 小时共识版）

- **方案落盘**：新增 `docs/游玩体验优化方案.md`（约 21 节实施级蓝图）。经过三轮需求访谈与用户最终确认达成共识；**本次仅提交方案与状态/索引同步，不实施玩法代码、不改资产**。T0 定义为用户在方案提交后正式下达「开始实施」的时刻，硬工期 72 小时，T+42h 硬冻结新机制。
- **核心体验决策**：主线保持紧凑（目标 18–25 分钟）并新增**仅外景骑帚飞行**（无魔力/体力条，F/Space/C/Shift 地形跟随混合操控、门与 Boss 自动收帚）；左键基础弹保留，右键改为**蓄力 1.0s 松开的脱手元素法术场**（每元素独立 CD 4s、左键 CD 独立、离散开关防 AoE 误扫、只做炎旋/蒸汽爆 2 个融合）；保留 Shift 冲刺并新增左 Ctrl 短无敌闪避；普通怪扩成骑士+风扑/水喷/火自爆四原型（蚀影改 2/3 击）加投射物对消与进攻令牌；三队长与三守护者去卡关差异化重构（正式以「点灯—守灯」替换 G6 灰烬守卫 1.25s 点 1 灭 1），加解放光门回外景与村民复苏反馈；P3 克制版牵星线（G 键、白名单 5 件、1 教学 + 2 可选奖励点，奖励生命与 3 篇补充日记）；N2 恢复莱娅/米娅/奥顿等人物与主题句、开场 3 镜头、终章 6 镜头与「继续看看/返回标题」；U2 旅行手记四页签、离线烘焙地图（T2 不做地图快速旅行）、OFL 子集字体；音频走强化代码配乐（加第 7 首 Flight）+ CC0 环境音循环混音 + 白名单 CC0 音效。
- **工程与验证硬约束**：坚持 OpenGL 4.5 Core 运行时渲染；ThreeTowers `export/*.glb`、`.blend` 与建模脚本继续冻结，查看器 `--selftest` 23 图 / 109 项不破（游戏扩展主角另存 `akari_game.glb`）；严格 majo manifest 许可白名单（禁 `Original project audio` 与同人立绘/角色/字标，环境音 6 条与音效 34+1 候选均核对 CC0）；默认关闭手柄轮询与调试作弊键（`--debug` 才开）；新写引擎硬禁 debug 的 `strict_clear.py`（两逆序纯步行零作弊 + 骑帚专项）与真实可见窗口系统级 `SendInput` 三轮通关 + 用户本人约 30 分钟盲玩；本地交付免安装 zip 到 `D:/ThreeTower_Release/`（不进 git、不自动 push）。
- **核查与验证**：本方案编写前只读核查了当前源码、三轮历史试玩/审查报告、参考项目玩法与 `assets/manifest.json`；实机 `--shot` 生成村庄、S4、S3 顶 3 张截图（系统临时目录）确认存在 Q 锁定/室内串村民提示/文案不一致等问题，并在源码复核锁定 yaw 与 pitch 约定（`lock_on.h:56-66` 相对 `session` 相机公式偏 90° 且 pitch 反号）、`tickVillage` 无场景守卫、左右键共享 `player_.cooldown`、S3 基础火灯座反应表与注释不一致等证据；用户机器（i7-13620H / 16GB / Intel UHD + RTX 4060 Laptop，默认 OpenGL 跑在 Intel UHD）村庄 1280×720 `--game --fpslog` 12 秒实测约 156–162 FPS。本次文档提交前重跑基线 `ThreeTower.exe --game-selftest`：**315 PASS / 0 failure(s)，退出码 0**（查看器 `--selftest` 未在纯文档提交重复跑，基线保持 23 图 / 109 项）。同步登记 `docs/README.md` 并修正其中历史方案「尚未实现」与旧自检计数的过期说明。

## 2026-12-25 · docs: 同步主角与特效升级说明

- **文档校准**：`代码/ThreeTower/README.md` 更新加载清单（主角 Akari / 14 clip / 28 贴图）、主角分层动画与次级摆动 / 施法前摇 / 三系形态特效说明、`--game-selftest` 315 项与目录图；`docs/玩法开发说明.md` 更新顶部现状并新增 §1.1「主角与特效资产」（Akari 模型与合并脚本、`player_anim.json`、`player_anim` / `combat` 前摇 / `spell_fx` 与 28 张贴图、表现层与判定层边界）；`docs/项目现状.md` 已在 B/C/D 提交中同步资产表、状态行与引擎条目。
- **构建与运行验证**：MSVC `Release|x64`（`ThreeTower.slnx`）与 MinGW g++ 均构建通过；MSVC exe 运行 `--game-selftest` 315 项 PASS / `0 failure(s)`、`--selftest selftest_shots` 23 张截图 / 109 项 PASS / `0 failure(s)`；`--shot --new` 实机截图确认主角为 Akari 且动作 / HUD 正常；`--agent` 三系蓄力→强化通道截图核对（大龙卷 / 雨云暴雨 / 炎爆火风暴与施法动作释放帧可见，火/风配色经 `fix: 收敛火/风通道特效过曝配色` 调校）。

## 2026-12-25 · feat: 重做三系普攻与大招特效（龙卷 / 雨云 / 大火球）

- **贴图**：新增 8 张 256×256 RGBA 白色 Alpha 遮罩 `资源/特效/tex_fx_{drop,bubble,leaf,spiral,slash_b,slash_c,flame_lick_b,smoke_puff_b}.png` 与生成脚本 `资源/特效/scripts/make_majo_fx_sprites.py`（Pillow，形状参考 majo `src/fx/atlas.js`），`资源/特效/CREDITS.md` 补来源与许可；`VfxTex` 末尾追加 `Drop / Bubble / Leaf / Spiral / SlashB / SlashC / FlameB / SmokeB`（`Count = 28`，0..19 旧层号不变），`scene.cpp` 的 `kVfxTexFiles` 同序追加，纹理数组按 `kVfxTexCount` 自动扩到 28 层。
- **新增 `代码/ThreeTower/src/game/spell_fx.h/.cpp`**（纯逻辑、无 GL、不消耗 `VfxSystem` 随机状态）：`buildProjectileVisual`（风 = 小型龙卷风弹 Twirl/Spiral + Leaf + 短螺旋 Ribbon；水 = 小雨云 SmokeB/Smoke + Drop 落雨 + Bubble；火 = 大火球 FireBurst/Flame/FlameB + 亮核 + 火尾 Ribbon）、`buildChargeVisual`（风眼 / 水汽云种 / 1.2→2.6m 巨型火球，满蓄额外精灵）、`buildChannelVisual`（4.2m 大龙卷 6 条螺旋 Ribbon + 32 气流精灵 + 叶片；雨云 12 团 + 32 条雨线 + 涟漪/水雾/气泡 + 水汽 Ribbon；3.5–4.2m 火风暴 24 火焰 + 余烬/黑烟 + 火环 + 暖色 glow）；每次调用带写死输出上限（`kSpellFx*Cap`），同输入确定性一致。
- **`vfx.cpp` 重做**：`muzzle / projectileTrail / projectileRibbon / projectileImpact / channelCharge / channelStream` 改为 majo 配色（火 `ff7a2a/ff6a1e/ffe2a0`、水 `58c6ff/2f9cf0/eefaff`、风 `b6f5d0/46d69a/f4fff8`）与龙卷 / 雨云 / 大火球配方；新增 `channelErupt(element, origin, focus, dir)` 用于进入 Channeling 的大形态登场；`channelRelease(element, origin, focus, dir, range)` 语义改为松开收束散场。保留旧不变量（muzzle 粒子 >0、命中粒子递增 + ≥2 扁平环 + ≥1 glyph、Fire 弹体 Ribbon、同种子确定性、寿命 ≤3s）。
- **会话**：新增 `channelFocusPoint`（角色前方 `clamp(len*0.6, 1.5, 4.5)` 贴地，仅视觉不参与命中）；`processCombatTransitions` 进入 Channeling 改调 `channelErupt`、离开调 `channelRelease`；`applyFrameState` 弹体 / 蓄力 / 通道三处改由 `spell_fx` 绘制（关闭 VFX 时跳过），删除原手→点光束；保留弹体追踪锁定 glyph、蓄力法阵 glyph、Shade / 水面等逻辑；`ThreeTower.vcxproj` / `.filters` 登记 `spell_fx`。
- **自检**：`selftest.cpp` 新增 D 组 5 项（28 贴图与枚举层号；三系弹体形态/上限/有限坐标；蓄力火球尺寸单调 + 风眼/云种满蓄精灵；通道风 ≥5 螺旋 Ribbon、水云团 + 32 雨线稳定、火 ≥20 火焰 + 火环 + 无手→点光束、确定性；旧 vfx 预设三系重做 + erupt/release 确定性）。
- **验证**：MinGW g++ 构建通过；`--game-selftest` 315 项 PASS / `0 failure(s)`；`--selftest selftest_shots` 23 张截图 / 109 项 PASS / `0 failure(s)`。

## 2026-12-25 · feat: 施法前摇对齐 majo 释放帧

- **战斗核心**：`combat.h/.cpp` 新增 `CastWindupConfig{enabled, basic[3], charged[3]}` 与 `setCastWindupConfig`（默认关闭，旧 headless 断言逐行保持原行为）；`PlayerCombatState` 增加只读 `windingUp / windupTime / windupDuration / windupTier / windupElement`（`syncSnapshot` 填充，`castPhase` 枚举不变）。开启后：左键按压只启动基础前摇（松开不取消，到释放帧才生成弹体并开始冷却；冷却后按住自动开始下一发）；右键满蓄后保持 `Charging`、蓄力条夹在满值并启动强化前摇（期间松开 / 死亡 / 取消不喷射且无冷却，到释放帧才进入 `Channeling`）；`magicGesturePending()` 包含前摇、`selectElement` 前摇中拒绝；`cancelCasting / onPlayerDied / loadScene / resetAfterRespawn / cancelPendingGesture` 清空前摇；`debugCastBasic / debugBeginCharge / debugReleaseCharge` 永远绕过前摇。
- **会话接入**：`GameSession::init` 从 `player_anim.json` 派生三系 `basic/charged` 前摇并 `setCastWindupConfig(enabled=true)`；排队元素消费增加 `!magicGesturePending()`，元素热键 / 相机聚焦 / 轮盘门控统一用 `magicGesturePending()`；动画触发改为 `windingUp` 上升沿（基础 → `onBasicCast`，强化 → `onChargedReleaseStarted`，移除原冷却边沿触发）。
- **自检**：`selftest.cpp` 新增 C 组 4 项（火基础第 6 tick 出弹 / 冷却 0.8s / 提前松开仍出弹 / 死亡取消 / 前摇锁元素；火水风强化前摇 20·30·27 tick 且不立即 Channeling；前摇中途松手取消无冷却；debug 入口绕过前摇）。
- **验证**：MinGW g++ 构建通过；`--game-selftest` 310 项 PASS / `0 failure(s)`；`--selftest selftest_shots` 23 张截图 / 109 项 / `0 failure(s)`。

## 2026-12-25 · feat: 主角分层动画与次级摆动

- **数据**：新增 `资源/玩法数据/player_anim.json`（clip 映射 / 三系 basic·charged 前摇派生 / 交叉淡入 / 久站小动作 / 次级摆动分组参数）；`loadPlayerAnimConfig` 校验字段、类型、元素齐全性与时长（缺字段 / 未知元素 / 负时长拒绝），并统一计算派生时间（基础 0.096s、强化火 0.33s / 风 0.45s / 水 0.50s）。
- **运行时**：新增 `代码/ThreeTower/src/game/player_anim.h/.cpp`（纯逻辑 `PlayerAnimator`：基础层 Idle/Walk/Run + 起跳 → 滞空 → 落地 → 死亡；上半身叠加层 `cast_*` / `charge_loop` / `charge_release` / `hit` / `idle_fidget` 与优先级 死亡 > 受击 > 施法 > 小动作；事件入口与每帧 `update` 输出 `PlayerAnimFrame`）。`scene.h/.cpp` 的 `SkinnedInstance` 增加 `prev*/fade01`、`overlay*/upperMask`、`secondary*` 字段；`loadSkinned` 从 `J_Bip_C_Spine` 子树生成 `upperMask` 并记录 `J_Sec_*` 分组；`poseSkinned` 拆出 `sampleClipPose` / `computeSkinGlobal` 支持交叉淡入与上半身遮罩混合；新增纯 CPU `advanceSecondarySway`（根加速度 + 父骨骼角速度 + 重力下垂 → 局部旋转偏移的轻量弹簧，分组刚度/阻尼/限幅）与 `SceneRenderer::resetSecondary`；`updateSkinned` 用同一 dt 推进弹簧（dt=0 冻结）。旧默认值保持查看器 / 敌人 / 旧截图不变。
- **会话接入**：`init` 加载 `player_anim.json`；`bind` 用主角 14 clip 初始化 `PlayerAnimator` 并写入 `secondaryCfg`；每帧把 `PlayerAnimFrame` 写入 `SkinnedInstance`（`playing=false`，程序化附加姿态置零）；蓄力开始 / 进入 Channeling / 离开 Channeling / 基础施法冷却上升沿 / 受击 / 死亡 / 落地边沿驱动动画事件；重生 / 切场景 / 读档 `onRespawn()` + `resetSecondary()`。`ThreeTower.vcxproj` / `.filters` 登记新源文件。
- **自检**：`selftest.cpp` 末尾新增 B 组 9 项（配置与派生时间、坏配置拒绝；`akari.glb` 摘要与 clip 顺序；Idle→Walk→Run→Idle 淡入；起跳/滞空/落地；移动中基础施法叠加；蓄力→强化前摇→Channeling→收束序列；受击/死亡优先级与 death 末帧；久站小动作与冷却；次级摆动分组分类/非零/限幅/收敛/重置）。
- **验证**：MinGW g++ 构建通过；`--game-selftest` 306 项 PASS / `0 failure(s)`；`--selftest selftest_shots` 23 张截图 / 109 项 PASS / `0 failure(s)`。

## 2026-12-25 · asset: 主角替换为 Akari（majo CC0 旅行魔女装）并移植女主姿态修正

- **资产**：新增 `资源/角色/Akari/akari.glb`（约 4.7 MB，239 节点 / 201 骨骼 / 74 primitive / 15 材质 / 11 贴图 / 0 morph，14 clip 固定顺序：`Idle / Walk / Run / jump_start / jump_loop / land / hit / death / cast_fire / cast_water / cast_wind / charge_loop / charge_release / idle_fidget`）、生成脚本 `资源/角色/Akari/scripts/merge_akari_anim.py`（纯 stdlib、可重复运行：剥离 78 个 morph targets 并重排 accessor / bufferView；按节点名重映射 `anim_ual` / `anim_miko` 通道；按 majo `heroine-motion.js` 的 `heroineRotationTrack` 逐关键帧移植女主姿态修正；`J_Bip_C_Hips.position` 按 `hipsHeight / 0.887` 缩放）与 `资源/角色/Akari/CREDITS.md`（模型 / 骨架 / 动作库 / 布料纹样来源与许可）。保留 `资源/角色/NexoITCH/` 旧文件不删除。
- **引擎**：`main.cpp` 主角加载路径切到 `资源/角色/Akari/akari.glb`（去掉 Nexo 回退，缺失时明确失败）；查看器面板标题改为「角色 Akari（骨骼动画）」；`--selftest` 角色断言更新为 Akari 统计（51028 verts / 84332 tris / 14 clips / Idle 2.5s·Walk 0.933s·Run 0.667s，断言数仍为 109）。
- **验证**：MinGW g++ 构建通过；`--selftest selftest_shots` 23 张截图 / 109 项 PASS / `0 failure(s)`，`view_character` 截图确认为 Akari 模型且 Idle 姿态正常。

## 2026-12-25 · fix: 室内相机防穿墙 + Shift 冲刺替换翻滚

- **室内相机防穿墙**：新增 `代码/ThreeTower/src/game/camera_collision.h/.cpp`（`CameraCollision`：室内静态不透明可见结构三角形 + AABB BVH，支持 `raycastHit` / `overlapSphere`）；`scene.h/.cpp` 与 `glbscan.h/.cpp` 提取室内可见结构相机遮挡网格（排除 `COL_*` / `OVERLAY_*` / `PROP_*` / `SEAL_*` / 动态 `PART_*` / 透明材质，覆盖墙 / 地板 / 屋顶 / 楼梯 / 扶手）；`GameSession` 室内场景切换时构建 `cameraCollision_`，`updateCamera` 改为 `CameraProbe`（`CollisionWorld` COL/动态 `COL_PART` + `CameraCollision` 可见结构）联合查询：肩部偏移用 `cameraShoulderBeforeHit` 球体探测、平滑后的目标点用 `cameraSafeSphereDistance` 再夹紧、吊臂 `cameraSphereDistance` 结果不再被 `kCameraMinDistance` 强行抬高越过安全距离，空间不足时隐藏角色（`kCameraProbeRadius 0.38 / kCameraTargetMargin 0.40 / kCameraMinDistance 0.03`）；修正 origin 已重叠回退。`ThreeTower.vcxproj` / `.filters` / `x64/cmake_build/CMakeLists.txt` 登记新源文件。
- **Shift 冲刺替换翻滚**：`资源/玩法数据/player.json` 删除 `roll` 块、新增 `sprint.speed = 9.0`；`combat_data.h/.cpp` 解析并校验 `sprint.speed` 有限、正值且大于 `moveSpeed`；`input.h/.cpp` 的 `Action::Roll → Action::Sprint`（左 Shift / 手柄 B 按住；`gamepad_map.h` 字段 `sprintHeld/sprintPressed`）；`combat.h/.cpp` 移除 `rollTime/rollCooldown/rollDir/rollSpeed/rolling/rollInvuln_` 与翻滚触发 / 无敌逻辑，新增 `sprinting`；`player.h/.cpp` 删除 `computePlayerPoseDelta` 的翻滚 360° 旋转并新增 `playerStepSpeedOverride`（9.0 m/s 与泥 / 水减速乘法叠加）、`playerMoveClipName`（Idle/Walk/Run）、`playerAnimRate`；`session.h/.cpp` 移速 / 动画切换（静止 `Idle`、普通 `Walk`、冲刺 `Run`）、移除翻滚尘土与风声音效，Boss 扩散环波仅跳跃离地 ≥0.35m / 受击无敌 / 死亡免伤。
- **UI / 文本 / Agent / 文档**：`hud.cpp` 操作提示与暂停菜单改为「Shift 冲刺」；`texts.json` 情境提示 `roll_dodge / hint.roll_dodge` → `sprint / hint.sprint`；`agent.cpp` 动作 `roll` → `sprint`、观测 `rolling` → `sprinting`；同步 `代码/ThreeTower/README.md`、`docs/Agent自动化测试说明.md`、`docs/玩法开发说明.md`、`docs/项目现状.md`。
- **自检**：`selftest.cpp` / `selftest_full.cpp` 迁移翻滚相关旧断言为冲刺语义，新增冲刺移速 / 减速叠加 / 动画选择与速率断言、无 COL 的可见墙 / 屋顶遮罩与 6 室内场景 1440 次相机采样回归断言（同时校验不把距离抬高到危险值）。
- **验证**：MSVC `Release|x64` 与 MinGW g++ 构建通过；`--game-selftest` 297 项 PASS / `0 failure(s)`（MSVC 与 MinGW 各一次）；`--selftest selftest_shots` 23 张截图 / `0 failure(s)`。

## 2026-12-24 · feat: 羊群改为蒙皮动画羊（ani_sheep）

- 资产：`village_outdoor.glb` 不再生成低模 `GP_Sheep_01..03`；`manifest.json` 的 `beaconReliefNodes` 只保留 `GP_Caravan_Cart`，新增 `village.beaconReliefSheep`（3 只 `third_party/majo/ani_sheep.glb`，位置沿用原三处、yaw 各异）；CREDITS 同步。
- 数据：`VillageSheepDef { model, position, yaw }` 与 `VillageAssetData::sheep`（解析可选 `beaconReliefSheep`，缺省为空）；`GameSession::debugSheepCount()`。
- 引擎：`session.cpp` 在 `loadVillageNpcSkins` 追加羊群 `loadSkinned(..., isNpc = true)`（`sceneGroup 0`，按 `|Idle` 选 Idle clip），`updateVillageNpcSkins` 室外按 `clean_[2]`（烽火塔解放）切换可见并写 `place / yaw` + `updateSkinned`（16 关节、2.5k 面、内嵌贴图）。
- **验证**：MSVC `Release|x64` 与 MinGW 构建通过，双 `--game-selftest` 0 failure(s)（新增“3 只蒙皮羊解析自 ani_sheep.glb 且含 Idle clip”断言）；`tools/full_clear.py` 回归 S0–S5 全部 PASS（S1 磨盘 22.2s / S2 泥沼怪 22.4s，脚本修复见对应 `test:` 提交）；S3 灰烬守卫一阶段仍超时（**既有遗留**：G6 后 5.5s 周期灭灯与脚本单灯施法节奏不匹配，非本次改动引入）。

## 2026-12-24 · feat: 村民替换为 VRoid 蒙皮角色并接入待机 / 行走 / 对话动画

- 新增 `资源/模型/Gameplay/villagers/{chief,miller,wheelwright,keeper,shepherd,merchant1}.glb`（6 个，共 15.5 MB，CC0）：由 `scripts/merge_vroid_anim.py` 从 majo-no-tabitabi 的 VRoid 角色（`char_town_a/b_v2`、`char_villager_a/b/c_v2`、`char_granny_v2`，pixiv VRoid 样例 + Moonveil Miko 服装）与共享动画库 `anim_ual` / `anim_miko` 离线合并：删除 morph targets 并重排 accessors / bufferViews；按节点名把动画通道重映射到角色节点；仅 `J_Bip_C_Hips.position` 按 `hipsHeight / 0.887` 缩放；clip 重命名 `idle_loop / idle_fold_loop / idle_lantern_loop / walk_loop / talk_loop / wave`。
- 引擎：`scene.h/.cpp` 新增 `ItemTag::Npc` 与 `SkinnedInstance::isNpc`、`loadSkinned(..., bool isNpc)`；NPC 绘制项按 `showBuildings` 显隐，不计入敌人索引 / 覆盖层。`session.h/.cpp` 新增 `npcSkins_`：外景绑定时从 `Gameplay/villagers/` 加载 6 个蒙皮村民（`sceneGroup 0`），`tickVillage` 每 tick 写 `place / yaw / visible` 并按 `VillageNpcActor::desiredClip()` 切 clip（移动 `walk_loop`、对话前 1.6s 播一次 `wave` 再 `talk_loop`、其余各自 `idleClip`）；`GP_Smile_NPC_*` 头顶笑脸改用 `ItemVisual::usePlace` 跟随当前脚底（修复守塔人迁移后笑脸留在原地）；`applyVillagePoses` 对蒙皮村民跳过旧刚体五部件位姿。
- 数据：`village_data.h/.cpp` 支持 NPC `model` / `idleClip` 字段（有 `model` 时 `partPrefix` 与颈 / 肩锚点可省略，仍校验 `smileNode` 与 `footAnchor`）；`village_props.h/.cpp` 新增 `VillageNpcActor::idleClip / talkElapsed_ / desiredClip()`（纯逻辑）；`glbscan` 新增 `scanSkinnedGlbSummary`。
- 资产：`build_gameplay_assets.py` 不再生成 `PART_GP_NPC_*` 五部件，保留 `ANCHOR_GP_NPC_*` 与头顶 2.15m 的 `GP_Smile_NPC_*`；manifest `npcs` 段改为 `model / idleClip / yaw / foot / smileNode / footAnchor`；CREDITS 补 VRoid / UAL / anim_miko 署名。
- **验证**：MSVC `Release|x64` 构建通过；`--game-selftest` 0 failure(s)（新增“6 个村民 glb 含蒙皮 / 图集贴图 / idle·walk·talk·wave clip / 无 morph targets”断言，G7 改为 desiredClip 纯逻辑断言含 `wave → talk_loop`）；查看器 `--selftest` 23 图 0 failure(s) 且与基线 23/23 逐像素一致；`--shot` 实机截图确认 6 位村民（含抱臂 / 提灯等待机姿势）、贴图图集（2048²）与朝向（面向玩家）正确。

## 2026-12-24 · asset: 村庄房屋 / 道具 / 作物 / 环境点缀改用 majo-no-tabitabi CC0 资产

- 新增 `资源/模型/Gameplay/third_party/majo/`（21 个 CC0 模型 + `SOURCES.json` 逐项记录作者 / 许可 / 原始来源 URL，约 1.8 MB）：经 `scripts/sync_majo_assets.py` 从 majo-no-tabitabi 仓库 `assets/models` 同步，全部 CC0（Quaternius / Kay Lousberg–KayKit）。
- 新增 `scripts/majo_lib.py`（Blender 导入助手）：烘焙节点变换并合并为单对象、按高度 / footprint 归一化、`recolor` 兼容纯色材质（Principled Base Color）与顶点色材质（Mix 常量色 B）、`scatter` 批量复制合并、解析冻结 `terrain_preview.glb` 顶点色生成沙色道路 1m 栅格掩膜。
- `scripts/build_gameplay_assets.py` 的 `build_village_outdoor()`：
  - 7 栋房屋换为 `bld_house_fantasy` ×5 / `bld_mill_house` ×2（含静态风车叶片），按原设计换屋顶色（红 / 蓝 / 绿 / 金），缩放到 footprint 5.5 m；`COL_GP_House_0N` 按模型实际尺寸重建，门锚点沿用契约；
  - 新增水井 `GP_Well`（村中心）、集市摊位 `GP_MarketStand`（商人旁）、木栅栏 `GP_Fence_01..08`（梯田北侧，无碰撞），各带对应 COL；
  - 可燃物换为 `prop_barrel_large` / `prop_cart` / `prop_hay_sheaf` 草垛，商队货车换为 `prop_cart` + `prop_crate_large`（合并为 `GP_Caravan_Cart`，节点名与 COL 不变）；
  - 梯田干 / 绿秧苗换为 `plant_wheat_1`（染麦黄）与 `plant_rice_1` 各 20 株；
  - 环境点缀 35 件 `GP_Tree_*` / `GP_Bush_*` / `GP_Rock_*`（固定种子，避开道路 3m、坡度 > 18°、房屋 / 交互点 / 梯田 / 练习场与六座建筑堡垒 16–18m 排除区，无碰撞）。
- `CREDITS.md` 由脚本重新生成：列出第三方 CC0 模型作者与来源（不再声明“未使用第三方资产”）。
- **验证**：Blender 5.1 重建四个包（`[decor] placed=35/35`）；`--game-selftest` 0 failure(s)（含 BFS 可达性与贴地高度断言）；`--shot` 实机截图核对村庄全景 / 近景 / 梯田 / 可燃道具显色与新模型正确。

## 2026-12-24 · fix: 引擎读取 glTF 材质色并支持贴图 alpha 与多贴图图集

- **根因修复**：独立玩法道具包（`资源/模型/Gameplay/*.glb`）的颜色写在材质 `baseColorFactor` 里、没有 `COLOR_0` 顶点色，而引擎此前只看顶点色，导致村庄房屋 / 村民 / 宝箱等整片纯白。
- `scene.h/.cpp`：`DrawItem` / `SkinnedAssetItem` 新增 `baseColor`（`baseColorFactor`，线性 RGB）；不透明、阴影、透明 pass 在 `resolveNodeStyle` 之后执行 `tint *= it.baseColor`（复用 `uTint`，不改着色器主路径）。cgltf 对未设置材质默认填 1.0，冻结资产 `export/*.glb`（全部 `COLOR_0`）输出逐像素不变。
- **贴图 alpha**：主片元着色器在 Lit 且 `uUseTex == 1` 时取 `texel.a`，MASK 裁剪 / BLEND 混合改为 `vColor.a * texAlpha * uOverlayAlpha`；BLEND 且带贴图的项进入透明 pass 且不投不透明阴影；透明排序同距离时以 DrawItem 顺序做 tie-break（供 VRoid 面部层使用）。
- **多贴图图集**（蒙皮路径）：内嵌图多于 1 张时以最大图为 cell、`grid = ceil(sqrt(n))` 拼成单张 `GL_SRGB8_ALPHA8`（cell 内边缘延展、CLAMP_TO_EDGE、`GL_TEXTURE_MAX_LEVEL = 5`），按材质 `baseColorTexture` 把 UV 重映射进各自 cell，无贴图材质 `texture = 0`；单图资产（Nexo）与无图资产走原路径不变。
- `glbscan` 新增 `countNonWhiteBaseColorMaterials`；`--game-selftest` 新增断言“四个道具包非白材质 > 0”（village_outdoor=248 / extra_s1_props=3 / extra_s4_wind=6 / extra_s5_water=17）。
- **验证**：MSVC `Release|x64` 构建通过；`--game-selftest` 0 failure(s)；查看器 `--selftest` 23 图 0 failure(s) 且与 `selftest_shots_baseline` 23/23 逐像素一致；`--shot` 实机截图确认房屋红 / 蓝屋顶、村民衣帽、旗帜路牌均恢复配色。

## 2026-12-24 · docs: 全量玩法 G10（下）最终文档同步（README 键位 / Agent 说明 / 接入规范 26.6）

- `README.md`：当前状态更新为 G0–G10 上完成（`--game-selftest` 292 项 / 查看器 23 图 109 项）；快速开始补 `--shot` 与 `--puzzle-check`；新增「操作与调试热键」一节（移动/魔法/锁定/提示/手柄 + F1–F6/F12 调试键位）。
- `docs/Agent自动化测试说明.md`：追加 §9「G1–G10 增量」——动作名（`basic_magic` / `charged_magic` / `lock_on` / `help`，无 `melee`）、`observe` 新增字段（`player.lock_* / gamepad`、`progress.chests / heart_shards / causal_links / hours / weather / night / pollution / heat_points`）、`debug` 新增 `set_hours / set_weather`、`interact` 宝箱路径、`--shot` / `--puzzle-check` 用法、游戏内调试热键，并明确记录「尚无完全禁用 debug.teleport 的严格通关脚本」。
- `资源/模型/ThreeTowers/OPENGL_AI接入规范.md`：在 §26 末尾追加 26.6「独立玩法道具包（外挂资产接口）」——4 个道具包 glb 与 manifest 位置、`GP_` 前缀命名与 `GP:` 渲染 assetId、引擎 Z-up 坐标与 `ItemVisual::place` 偏移语义、`gameplayPacks` 场景归属、`COL_GP_*` / `ANCHOR_GP_*` 与合并扫描、`village_data` 清单校验、坡地抬升与存档 v3；不改既有 § 编号与冻结资产。
- 未完成项（如实记录）：无 debug 捷径（禁用 `teleport / grant_orbs / solve_puzzle / set_flag`）的严格全流程通关脚本；`full_clear.py` 仍仅用 `debug.teleport` 赶路与站位。

## 2026-12-24 · feat: 全量玩法 G10（上）F1–F6/F12 调试工具、`--shot` 自动截图与 `--puzzle-check` 谜题检查

- **调试热键**（`main.cpp` 游戏帧内按物理键盘边沿检测，Agent / `--shot` 步进不响应）：**F1** 无敌开关（`CombatRuntime::setInvincible` 在 `damagePlayer` 统一拦截全部玩家伤害，HUD 右下角「无敌 ON」小字 + toast）；**F2** 全宝珠（保留）；**F3** 传送菜单（ImGui 窗口列出村庄出生点 + 6 个场景入口 + 全部保存点共 32 条，鼠标点击或数字键 1–9 直接传送，Esc 关闭；`debugTeleportTo` 走真实 `applySceneSwitch`）；**F4** 碰撞/触发器/感知可视化（`debugViz_` 开启时 `applyFrameState` 用 `vfxBeams` 画敌人 `detectRadius` 蓝圈 / `leashRadius` 橙圈 / 攻击扇形红边与弧、反应目标 AABB 绿框、燃烧火格橙框、水面青框与场地状态区圈）；**F5** 事务式重载（`reloadDataTransaction` 先读临时 `EnvironmentData` / `TextData` 校验成功再替换并重配风场/昼夜/天气/污染，失败保留现状并 toast 报错，谜题/宝珠/生命/存档进度不受影响；`SceneRenderer::reloadShaders` 抽出 `buildProgramSet`，全部新 program 编译链接成功才删除旧 program，失败保留旧 program）；**F6** 截图到 `screenshots/shot_XXXX.png`（`.gitignore` 新增 `screenshots/`）；**F12** ImGui 调试面板（场景/时刻/天气/污染/生命/宝珠/解放/Boss/未解谜题摘要、时刻滑块、晴/雨/雾/自动按钮、无敌复选、玩家移速与当前生命滑块实时生效）。
- **`--shot <out.png>` 自动截图**：支持 `--scene <id>`（走 `debugTeleportTo`）、`--pos x,y,z`、`--cam x,y,z --cam-target x,y,z`（换算为会话相机的 yaw/pitch/距离）、`--frames N`（先推进 N 帧再冻结存图）；默认新档并使用独立 `saves/shot_save.json`、跳过开场叙事；非法参数（`--pos`/`--cam` 缺 3 分量、`--frames < 0`、`--cam == --cam-target`）非 0 退出；渲染走完整游戏帧（含 HUD / 后处理）。
- **`--puzzle-check <id|all>` 谜题检查**：无窗口启动 `GameSession`，以数据表里的真实反应事件序列（`debugHandleReaction`，非 `solve_puzzle` 捷径）驱动并断言解开：`S4_bell_gate`（三铃序列开门）、`S1_vane`（叶片满 → `S1_lift` 链 → 木箱推满 → `S1_door`）、`S2_trough`（冲泥 → `S2_well` 链 → 左槽注水 → `S2_tank` → `S2_switch`）、`S5_tide_valve`（主阀至 A=2 + 副水道至 B=3）、`S6_brazier_gate`（四火盆序列开门）；逐条打印 PASS/FAIL，未知 id 报错并以 1 退出，全部通过退出码 0。
- **验证**：MSVC / MinGW 双构建通过，双 `--game-selftest` 0 failure(s)（新增 `G10/session` 断言：32 条传送条目、事务重载保留进度、F1/F4 开关），查看器 `--selftest` 23 图 0 failure(s)；`--puzzle-check all` 5/5 PASS 退出码 0、`--puzzle-check nope` 退出码 1；`--shot` 输出有效游戏帧 PNG（已看图核查村庄场景与 HUD）。

## 2026-12-24 · feat: 全量玩法 G9 昼夜循环与夜景光照、晴/雨/雾天气与雨丝、污染色阶后处理与火焰热扭曲

- **昼夜循环接入会话**（纯逻辑 `DayNightClock` 在 G1 已落地，本次真正驱动画面）：`initGameplayEnvironment` 按 `environment.json` 的 `dayNight` 配置昼夜时钟（600s 一圈、8:00 起始、烽火解放后拨到 22:00 保持 120s）；`applyFrameState` 取 `dayNight_.palette()` 并以**正午调色板为基准归一**（正午光照与查看器默认白昼值逐项一致，其余时段按比例变化），输出 `sunDir/sunColor/skyColor/groundColor/fogColor/skyTop/skyHorizon/fogDensity`；夜晚为冷蓝低强度月光（22:00 日照 2.60 → 0.54），点光颜色随 `nightFactor` 最高 ×1.6 让灯火在夜里更突出。室内场景预设（`sunScale/skyScale/fogDensity` 等）仍在昼夜之后叠加。
- **晴 / 雨 / 雾天气**：`WeatherState` 按 `environment.json` 的 `weather` 配置自动轮换（晴 110s → 雨 42s → 晴 → 雾 50s），并支持手动锁定/恢复自动；`FrameState.fogDensity` 取昼夜基准与 `fogDensityBoost` 的较大值（雨 0.0035、雾 0.016；室内按 0.55 折减叠加）。雨天压暗日照（×0.42）、天空与雾转冷灰；雾天减弱日照（×0.62）、地平线抬亮发白。**雨天露天火网格阻燃并浇灭**：`outdoorFireGrid_.tick(dt, windField_, weather_.rainWet())` 与 `surfaceZones_.tick(dt, rainWet, rainGroundDouseSeconds)`（剧情烽火网格 `beaconFireGrid_` 与室内火盆保持 `false` 豁免）。
- **雨丝与水花视觉**：室外雨天在 `applyFrameState` 中以 `vfxBeams` 池化生成玩家周围 40×40 的 220 根细雨丝（含风向斜角，上限 ≤256）与 14 个贴地扩张淡出的水花小环（`terrain_.heightAt` 贴地，0.6s 换位）。
- **污染色阶后处理**：`FrameState` 新增 `pollutionGrade`（外景取三座建筑平均、建筑/堡垒室内取对应通道、其余 0）与 `heatPoints`（世界坐标 + 强度）；`GameSession::tickDayNightWeather` 每 tick 对齐 `clean_/corrupt_`，守护者击败/队长击败首次置位时启动 `PollutionState` 的 3s 解放补间（读档已净化直接 0），污染同时给 `fogColor` 叠紫雾。`post.h/.cpp` 新增 `pollutionGrade / pollutionTint / heatSources / heatTime`，合成 shader 增加 `uPollution / uPollutionTint / uHeatCount / uHeatSources[12] / uAspect / uTime`：**仅当污染 > 0.0001 或热源非空时**才走额外分支（去饱和 0.35、紫黑暗调与暗角），否则执行与原来逐字相同的采样与 ACES/vignette 公式（查看器 `--selftest` 23 图 0 failure）。
- **火焰热扭曲**：火弹（`combat_.projectiles()` 中火元素）、燃烧火盆/灯座/烽火/燃烧火格簇/燃烧可燃点作为热源（`LightCand.heat`，与点光共用候选池，最多 12 个写入 `FrameState.heatPoints`）；`main.cpp` 新增 `applyPostGameplayEffects` 把世界热源经 `st.viewProj` 投到屏幕 uv（带距离半径与剔除）写入 `PostFX::heatSources`，shader 按径向衰减做正弦扰动采样（`drawSceneFrame` 内统一处理，查看器与 `--shot` 路径同样生效）。
- **Agent 观测与调试**：`observe.progress` 新增 `hours / weather / night / pollution / heat_points`；`debug` 新增 `set_hours`（0..24 立即设时刻）与 `set_weather`（clear/rain/fog，可锁手动）。
- **验证**：MSVC / MinGW 双构建通过，双 `--game-selftest` 0 failure(s)（新增 `G9/session` 断言：正午 vs 深夜光照与冷蓝月光、雨天雾浓 + 雨丝 ≤256、雾天最浓、污染色阶补间 1.0 → 0.74 → 0.0）；查看器 `--selftest` 23 图 0 failure(s)。`--agent` 实机冒烟 PASS 并看图核查：初始外景 `pollution=1.00` 的紫灰污染色、22:00 夜景冷蓝月光 + 暖黄灯火、正午雨天雨丝与地面水花、雾天远景发白、余烬岗 4 火盆 `heat_points=4`。

## 2026-12-24 · feat: 全量玩法 G8 Q 锁定、手柄映射、三层提示（H 提示 / 角色提示 / 因果光线）与 HUD/反馈完善

- **Q 锁定（相机跟随与魔法自动朝向）**：`lock_on.h` 纯逻辑评分选目标（`chooseLockCandidate`），会话 `lockCandidates()` 只收同场景、存活且胸口到玩家无遮挡（`collision_.segmentHit`，`hit.t + 0.25 < dist` 判遮挡）的敌人；`tickLockOn` 处理 Q 边沿切换、目标死亡 / 消散 / 超 24m 自动解除、锁定后 1.2s 相机强跟随、鼠标大幅移动立即让回；锁定期间准星与施法方向改指向目标胸口（`aimPoint = lockTargetPos_`），HUD 绘制菱形锁定标记 + 名称与距离（`drawLockMarker`）。换场景 / 重生清锁定。
- **手柄完整映射**：`gamepad_map.h` 纯逻辑（左摇杆移动、右摇杆视角、RT 基础魔法、LT 强化魔法、A 跳跃、B 翻滚、X 交互、LB 轮盘、R3 锁定、Start 暂停、Y 提示，带死区与键位合并），`input.h/.cpp` 新增 `applyGamepadToRaw` 与 `InputState::poll(window, gameplayEnabled, pad)`，会话 `sampleGamepad` 用 `glfwJoystickIsGamepad(GLFW_JOYSTICK_1)` + `glfwGetGamepadState` 并入 `Action` 原始位；`HudSnapshot.gamepadConnected` 在暂停菜单提示手柄映射。
- **三层提示**：
  - 环境提示——因果光线（`vfxBeams` 低亮束 + 3 颗沿束跑光点 + 末端地面金环，受「谜题提示」开关控制）。`rebuildCausalLinks()` 对当前场景「当前可做」的谜题（未解且依赖已满足）：起点取未完成步骤目标锚点（sequence 从当前序号起，counter 取阀门目标），末端优先本谜题或下游依赖链第一处 `disableCol`（要开的门），其次 `partMove` 部件；1m–60m 之外不连线，最多 4 条。机关真正动作（`partMove` 补间启动）时 `causalRunFx_` 0.8s 沿束增亮跑光一次。
  - 角色提示——靠近村民（≤5m）每场景每名一次，底部弹出带名字的短语音字幕（`texts.json` `hint.npc.<id>`），不打断操作。
  - H 键主动提示——`showPuzzleHint()` 取当前场景未完成谜题在 `texts.json` 的 `puzzleHint.<id>` 一句话（6s 提示），相关机关部件（步骤目标的 `part` 与 `linkedParts`）`NodeTint.emissive` 金色脉冲 2.5s，并在首个步骤目标处放一次金色扩张环（`vfx_.ring`，2.4s），2s 冷却；暂停菜单「谜题提示（H 键）」关闭后按 H 只 toast 已关闭，情境提示同步停用。
- **HUD 对齐 §8.2**：生命心下方新增 4 枚菱形心之碎片槽（`heartShards / heartShardSlots`）；底部居中新增机制进度条 + 文本（`mechanicProgressText`：Boss 护盾冲刷、S5 双水位 `A x/4 · 水道 B y/4` 常驻、S1 叶片 % / 木箱轨道 %、S2 淤泥 / 左槽 / 右槽、风铃与火盆序列、S3 火蔓延 %），与元素槽上下错开不重叠；暂停菜单新增「谜题提示（H 键）」「底部操作提示」「指南针（右上角）」三个复选框（原 H 键切换底部说明改为菜单开关，开场 26s 内淡出逻辑保留）。
- **镜头聚焦与光效预算**：谜题新解开时 `triggerCameraFocus` 把镜头温和引向这一步真正推动的机关（`linkedParts` 枢轴或目标中心）：0.6s、5s 冷却、`approachAngle` 限速 0.21 rad/tick、施法中不抢瞄准、鼠标移动立即打断/解除；守护者解放 3s 净化期 `bloomIntensityScale()` 额外 ×1.55 渐退；点光候选按 `强度 / (1 + 距离)` 降序排序后取前 16 盏（`LightCand`），暗处也能优先保留近处灯笼。
- **Agent 观测与动作**：`observe` 新增 `player.lock_active / lock_target / lock_distance / gamepad` 与 `progress.causal_links`（谜题 id + 两端世界坐标，供脚本定位截图）；`step` 动作新增 `lock_on`（Q）并入 `hello.actions`。
- **验证**：MSVC / MinGW 双构建通过，双 `--game-selftest` 0 failure(s)（新增 `G8/input` 手柄轴 / 键合并断言与 `G8/session` 两条断言：仅存活可锁目标 / 机制进度与 H 提示随场景、因果光线 60m 上限与跑光计时、指南针开关）；查看器 `--selftest` 23 图 0 failure(s)。`--agent` 实机冒烟 PASS 并看图核查：S4 按 Q 锁定 `S4_shade_01`（HUD 菱形标记「蚀影 · 4m」）、按 H 弹出风铃提示、风车磨坊显示因果光线与 H 提示金色发光、暂停菜单三个复选框；`observe().progress.causal_links` 返回 `S1_vane (0,5,0.6) → (5.3,5.3,7.3)`。

## 2026-12-24 · feat: 全量玩法 G7 独立道具包接入村庄恢复三终态、宝箱心碎片收集与外景保存点

- **村庄道具包（`GP:village_outdoor`）真正进入游戏世界**：`GameSession::bind` 在 `applySceneSwitch` 之前按 `gameplayPacksForScene(outdoor)` 追加 `loadGlb`，使 7 套房屋、6 名村民、4 个宝箱、3 块梯田、牧人商队、路牌旗帜与练习场三件套进入渲染、`COL_GP_*` 碰撞与锚点解析（查看器与 `--selftest` 不加载，23 图不变）。新增 `village_data.h/.cpp` 读取 `资源/模型/Gameplay/manifest.json` 的 `village` / `s1` 段（房屋 / NPC / 宝箱 / 梯田 / 练习场 / 室外可燃点 / 厚藤），并在 `GameSession::init` 用 `scanSceneWithGameplayPacks` 对外景 + S1 的真实节点与锚点做启动内容校验（清单里 NPC 部位按前缀匹配）；`scanStaticGlb` 新增 `meshNodes` / `nodeAssetIds`，`scanSceneWithGameplayPacks` 支持外景（`file` 为空）只扫道具包。
- **修复道具包节点显隐与外景部件位姿两处硬伤**：`hiddenParts_` 之前固定按 `activeScene_` 下发 `ItemVisual`，而道具包节点的 `assetId` 是 `GP:xxx`，导致 G2/G3 的 S1 厚藤烧毁隐藏实际无效——现按 `nodeAssetId_`（`collectPartPivots` 从真实 `DrawItem` 采集）下发；`scene.cpp` 的 PART 位姿分支原为 `it.isPart && it.sceneGroup > 0`，外景（group 0）永远拿不到 `partPoses`，现放开到 `it.isPart`（查看器默认不下发 partPoses，截图逐像素不变）。
- **村庄恢复三终态**（数据全来自清单，无魔数）：风车解放 → `GP_FlourBread_Group` 面粉面包上摊；水车解放 → 三块梯田水面由 `waterLowOffsets` 平滑升到满槽（0.26s⁻¹，约 2.6s）并在 60% 处把 `GP_Seedling_Dry_0x` 换成 `GP_Seedling_Green_0x`；烽火解放 → 商队货车与 3 只羊出现、牧人与商队首领激活、守塔人沿地形步行迁回烽火塔下（读档 / 重进外景直接落位），任一建筑解放后全体村民显示笑脸节点。三终态各配一条 `once` 情境提示（`texts.json` `village_flour` / `village_terrace` / `village_beacon`）。
- **村民关节动画**：`VillageNpcActor::computeDeltas` 输出的 Body/Head/Hat/ArmL/ArmR 世界左乘矩阵逐 tick 写入 `partPoses_`（`tickVillage` 末尾 `refreshPartPoses`），实现待机呼吸、走路摆臂、靠近转身、对话点头与右手挥动；练习场叶片绕 `ANCHOR_GP_PracticeWind_Hub` 转动、水面按灌水进度上升、木靶燃烧期间按 `fireCharIntensity` 整件着色烧焦。
- **4 宝箱 + 心之碎片收集**：新增 `ChestCollection` / `HeartShardWallet` 会话实例，宝箱盖绕清单铰链点与铰链轴开合（开角取负值使盖前缘上抬，0.6s 平滑），开启后碎片节点隐藏。E 交互**不进 `interactions.json` 冻结白名单**，走独立数据 / 代码路径（`updateChestProximity` + `openChest`），与场景交互点共用同一提示优先级（`prompt.chest`）。4 枚碎片自动兑换 +1 颗心：`CombatRuntime::setMaxHpHalf` 抬高上限并回满新增半心，HUD 心形与 `max_hp_half` 自动跟随。
- **存档升级 v3**：`SaveData` 新增 `heartShards`（累计获得 0..99）与 `progress.chests`（已开启集合），`writeSaveAtomic` 落盘；`loadSave` 接受 v1/v2/v3，v1/v2 缺字段自动取默认（v1 仍先做整心 → 半心迁移），v4 及越界值拒绝。`resetProgressForNewGame` 一并清空收集进度并把生命上限退回基础值后重下发显隐。
- **坡地道具按地形抬升**：清单 z 与高度图在坡地有最多约 1m 采样差（自检实测 chest_3 偏 1.07m、台地偏 0.3m），`syncVillageProgress` 按 `terrain_.heightAt` 计算抬升组（宝箱 base/lid/shard、台地 base/water/dry/green），经 `ItemVisual::usePlace` 整体抬升，铰链与交互点同步抬升；清单 `terraces` 段补 `anchorNodes` / `baseNodes`、`practice` 段补 `fireNode` 与实测 `waterRiseMeters: 0.8`（`manifest.json` 与 `scripts/build_gameplay_assets.py` 同步）。
- **外景保存点补齐**：`scenes.json` 外景新增 6 个 `checkpoints`（三座堡垒门口 + 三座建筑门），`handleWorldTriggers` 外景分支按 6m 半径先落保存点再判门触发；`triggerRespawn` 外景分支与 `init` / `bind` 读档路径改为回到最近的外景保存点（无有效保存点仍回村庄出生点），从室内走回外景仍清空。
- **配套**：`agent.cpp` 观测新增 `progress.chests` / `heart_shards`，`interact`（无 id）在玩家贴近宝箱时改走「靠近 + 真实按 E」的宝箱路径并回报 `opened` / `shard_gained` / `max_hp_up`；`texts.json` 新增牧人、商队首领两组对话与收集文案；`puzzles.json` 村庄 NPC 交互坐标对齐清单落位并新增 `G7_npc_shepherd` / `G7_npc_merchant1`（`requiresFlag: boss:S3_ashguard`）；顺带修正 G6 自检里 `sd->boss.windowDamageCap` 断言因误写分号而未生效的问题。
- **验证**：MSVC/MinGW 双构建通过、双 `--game-selftest` 0 failure(s)（新增 G7 断言：外景保存点覆盖、清单数量与节点归属、道具高度与高度图一致且运行时抬升匹配、新档隐藏、真实 E 开箱、盖角动画与位姿下发、4 枚兑换 +1 心、存档 v3 往返与读档重建、三终态显隐与守塔人迁移），查看器 `--selftest` 23 图 0 failure(s)。实机 `--agent` 冒烟已看图核查：宝箱开启前后与坡地 chest_3 抬升、村庄房屋 / 旗帜 / 路牌、梯田台地、商队货车与羊群、村民标记与笑脸、`E 开启宝箱` 提示、潮闸堡门口检查点写档、练习场三件套真实施法得到 `practice:fire/wind/water/all`。

## 2026-12-24 · feat: 全量玩法 G6 三队长与三守护者机制数值全量还原（扩散环波 / 场地表面区 / 任意序护盾点）

- **数值按设计 §6 全量还原**：三队长与三守护者 HP 统一 20 点（`enemies.json`），50% 进二阶段；队长伤害统一 1 心（近战/技能 `damageHalf=2` 半心，接触沿用 0.5 心）；守护者输出窗口 10 秒、窗口伤害上限 8 → **10 点**（`windowDamageCap` / `roots.damageCap`）。破盾节奏：老磨盘 3 根须**依次**每团 2.0s、泥沼怪 3 发光点**任意序**每点 3.0s、灰烬守卫 4 灯座**任意序**点亮。
- **扩散环波系统真正接入战斗**（`ring_wave.h` + 新增 `BossEvent::RingWaveSpawn`）：治水官水波改为地面扩散水圈（速度 5.2 m/s、最大半径 6.5m）、守夜长火圈改为外扩火环（一阶段到 `ringRadius`，二阶段到 7.8m），老磨盘拍地改为冲击波（不再瞬发扣血）；`GameSession::tickBossRingWaves` 在 `tickGameplayEnvironment` 内结算——脚底离地 ≥0.35m（跳跃）或翻滚/受击无敌即躲过，每环最多命中一次，并驱动扩张环 VFX、震屏、命中停顿与音效。
- **场地表面区接入 Boss 战**（新增 `BossEvent::SurfaceZoneSpawn` → `SurfaceZoneSystem::addZone`）：泥沼怪一阶段起按 3.4s 周期泼洒淤泥留下减速池、二阶段落点池更大（2.4 → 3.8m）；治水官二阶段水圈留减速水洼（0.55 移速）；守夜长二阶段火圈留燃烧地面（1 秒 0.5 心，可由雨水熄灭）。
- **三队长差异化**：信使长二阶段召 3 只蚀影（`scenes.json` 新增 `S4_summon_03`）+ 冲刺冷却 6 → 2.8s；治水官不再召唤、改为水圈连发 3 道 + 水洼；守夜长不再召唤、改为火圈外扩连发 2 道 + 燃烧区。
- **灰烬守卫二阶段「点 1 灭 1」抢时间**：每次点亮一盏后进入 `ashPhase2.counterDelay=1.25s` 黑雾准备，倒计时结束才熄灭**另一盏**已亮灯；若在倒计时内抢满 4 盏同亮，`openGuardianWindow` 立即破盾并取消该次灭灯；一阶段保留 5.5s 周期黑雾灭灯（任意已亮灯，可任意序重燃），灯座前摇 0.6s 与 `Attack_Extinguish` clip 对齐。
- **宝珠附三队长日记**：`S5_orb_water` 补 `diaryKey: diary.TideFort_02`（与书桌日记同 key 去重），三堡垒宝珠交互现均直接记录对应队长日记（设计 §6.3）。
- **新增/同步自检**：新增磨盘冲击波事件（伤害半心 = 拍地伤害、`text=wind`、半径 > 4m）、会话侧环波「站地扣血 / 空中躲过」两项断言与 `session.h` 调试注入接口；同步 30 余处旧断言（HP 16 → 20、伤害门 8 → 10、冲刷 1.2/2.0 → 2.0/3.0、`chargeStyle` `ring` → `ring_wave`/`fire_ring`、治水官/守夜长零召唤断言、宝珠日记 key、M6 日记引用 18 处 / 唯一 17 篇）。
- **验证**：MSVC/MinGW 双构建通过、双 `--game-selftest` 0 failure(s)，查看器 `--selftest` 23 图 0 failure(s)；`--agent` 实机在真实潮闸堡场景触发 CaptainWarden，站地连续吃到扩散水圈（生命 5 心 → 4 心 → 3 心，每次 1 心），截图已看图核查。

## 2026-12-24 · feat: 全量玩法 G5 S5 自由调水与第二水道双水位联动、S4 导风口绕柱

- **独立玩法道具包接入框架（S4/S5 先行落地）**：`world.h/.cpp` 新增 `gameplayPacks()` / `gameplayPacksForScene()` / `gameplayModelDir()` / `scanSceneWithGameplayPacks()`（原生 GLB 与 `资源/模型/Gameplay/*.glb` 合并扫描锚点/PART/OVERLAY/COL），`ensureSceneLoaded` 加载场景时自动追加加载其独立道具包渲染、碰撞与锚点；`puzzle_data` 与自检目标扫描同步使用合并扫描。冻结 ThreeTowers 资产未改动。
- **S5 潮闸堡解锁 0–4 自由调水**：移除 `S5_tide_valve` 的 `lockAfterSolvedTargets`，注/排水阀在解开后仍可任意过注或排干。主浮桥通行规则改为仅 `A==2` 可通行（0/1 格浮桥未升到岸面浸水、≥3 格桥头淹水，均关闭 `PART_TideFortInt_Bridge` 碰撞，落水走既有水位危险区回检查点，不丢进度不锁死），并补低水位提示 `toast.tide_low`。
- **S5 排水阀迁至出发南岸可达**：原生排水阀 `(9.58,52.9,2.05)` 位于北岸且距南岸超 14m；`S5_valve_drain` 目标加 `offset [-15.08,-10.1,0]`、`refreshPartPoses` 对 `PART_TideFortInt_Valve_Drain` 叠加平移+原位旋转矩阵，将转轮视觉与反应目标共同放到南岸 `(-5.5,42.8,2.05)`，5 个南岸站位射线全部无遮挡且距离 <12m，并更新守闸人日记文案。
- **S5 第二水道（副水道水位 B）**：新增 counter 谜题 `S5_side_water`（目标 `S5_valve_b_fill`/`S5_valve_b_drain`，0–4、目标 3）与 GP 包阀门目标；存档 `SaveData` 新增 `tideLevelB` 读写恢复。副吊桥 `PART_GP_S5_SideBridge` 绕铰链 `(6.6,43.8,0.88)` 平滑在 65° 抬起与 0° 放下间切换（碰撞矩阵与渲染同步），仅在 `A==2 && B==3` 放下开放通往奖励围院 `bonusRewardPos` 的路；`PART_GP_S5_LevelB_Column` 按 B/4 缩放显示刻度。首次抵达秘宝台记录 `S5:side_bonus_reached` flag 并回满生命（4 宝箱实体在 G7 统一放置）。
- **S4 导风口**：`environment.json` 新增 `s4WindDuct`（入口 `(-2.8,49,3.4)` 半径 1.15、出口 `(-2.6,55,4.8)`、`outletDir` 指向铃 3 `(0,56,5)`、rangeEfficiency 0.9）。`CombatQuery` 新增 `ducts`：风弹线段进入入口球且入口前无遮挡时从出口沿 `outletDir` 射出（关闭追踪避免拐回石柱，保留射程效率与速度），绕过 `(0,52)` 的 `COL_Pillar_Bell` 石柱；入口/出口持续显示风的流线提示方向。风铃 1→2→3 序列与错序三铃复位完全保留。
- **验证**：MSVC/MinGW 双构建通过，双 `--game-selftest` 0 failure(s)，查看器 `--selftest` 23 图 0 failure(s)。新增自检覆盖：S5 0–4 自由 counter、副水道 counter、主/副桥在真实 `CollisionWorld`（含 GP COL）上的步行跨桥与落水对比、排水阀南岸 LOS 与 offset 一致、导风口几何遮挡/出口通畅/入口可射、风弹入管出管命中铃 3 并发 `ring`、序列错序复位与正序开闸、会话 B 水位联动及 `tideLevelB` 存档重载。实机 `--agent` 冒烟 PASS：风弹吹入导风口入口在 1→2 后吹响铃 3 解开 `S4_bell_gate`（直吹第 3 铃在错误顺序下触发复位）；基础水球从南岸打出 A `2→4→3→1→2` 自由调水；B=3 且 A=2 后玩家真实步行穿过副吊桥抵达奖励台（`y≈54.5`、`S5:side_bonus_reached` 置位），截图已看图核查。

## 2026-12-24 · feat: 全量玩法 G4 S1/S2 建筑谜题去 E 自动化与平台真实乘坐

- **S1（风车磨坊）**：`S1_lift`、`S1_door` 改为 `chain`（分别 requires `S1_vane`、`S1_crate`），叶片满即自动解锁升降台动力（去根须），木箱被风吹推满进度后自动开核心门并链式触发 `S1:core_open`；删除 `S1_lift_interact`/`S1_door_interact` E 交互与 Lift/Crate 一次性补间冲突。`PART_Crate` 由 `progressOf("S1_crate")` 平滑驱动沿 arc（170°→45°, r=7.5）连续滑动到压板 `(5.3,5.3)`，新增 `CombatRuntime::moveReactionTargetCenter` 使木箱反应目标中心实时跟随当前位置（烧毁隐藏期停住，3s 起点重生归零）。
- **S2（水车磨坊）**：`S2_well`（requires `S2_trough`）与 `S2_switch`（requires `S2_tank`）改为 `chain` 自动完成；删除 `S2_well_interact`/`S2_lift_up`/`S2_lift_down`/`S2_climb_up`（攀台瞬移）/`S2_switch_interact` 共 5 条 E 交互。冲淤泥水位浮点直接驱动浮台从井底浮到一层停靠位 `0.4815`（顶面 z≈0），之后浮台与 S1 升降台共用 `ShaftLiftController` 纯逻辑状态机（`prop_anim.h`）：站板停留自动上行/下行（到站防立即折返）、一层井口附近自动召台下降，平台顶面移动同步带动 `COL_` 碰撞并平稳载角色升降（穿过原楼板 `x[-10,-6] y[-2,2]` 开口）。二层左槽有水进度连续驱动右槽浮箱上浮，左槽满即自动压开关开核心门；水车在水槽贯通后即转动（解放时保持）。提示文案 `texts.json` 同步更新。
- **`tools/full_clear.py`**：S1 改为验证 `S1_lift` 链自动解锁 + 追踪实时木箱坐标吹推压板自动开门；S2 改为冲泥后站上浮台真实乘上二层、左槽注水自动开核心门，去掉全部 E/瞬移步骤。
- **验证**：MSVC/MinGW 双构建通过、双 `--game-selftest` 0 failure(s)，查看器 `--selftest` 23 图 0 failure(s)；新增 `ShaftLiftController` 纯逻辑上下往返与防立即折返断言及无头站板乘梯/召台断言。实机 `--agent` 冒烟实测：S1 玩家站升降台 Z 轨迹 `1.28→2.48→3.68→4.88→6.08→7.0` 平稳到位、木箱沿弧连续滑动并自动解开 `S1_crate`/`S1_door`/`S1_path_open`/`S1:core_open`；S2 强化水冲泥后 `S2_well` 自动解开、玩家乘浮台 Z 轨迹 `0→0.76→…→6.76+` 上二层、左槽注水自动解开 `S2_tank`/`S2_switch`/`S2_path_open`，全程无 E、无场景瞬移 hack，截图已看图核查。

## 2026-12-24 · feat: 全量玩法 G3 1m 网格火蔓延、局部风向驱动与 S3 两步火盆烧藤/真火蔓延组合谜题

- **1m 网格火蔓延接入会话**：`environment.json` 新增 `beaconFire` / `outdoorGrassFire` 配置；S3 四层沿干草带→斜跨干草绳→远端火盆燃料盘铺设真实燃料格（`FireGrid` Dry/Wet/Burning/Ash、0.5s 概率蔓延、固定种子），村庄南侧草地样区同步铺设可燃网格。火焰格进入远端火盆范围时通过新增的 `PuzzleRuntime::completeProgress` 正规完成 `S3_hay_spread` 并链式触发 `S3_path_open`（发 effects 与升桥 3m）；若中途火灭未烧到，2s 后自动复原干草燃料与提示，永不死局。浇水会浇湿/扑灭网格格。
- **风魔法局部风向驱动**：`reactions.json` `hay_windfire.wind` 由旧的直接 `ignite_downwind` 改为 `sway`（`grass` notes 同步更新），风只向 `WindField` 注入局部阵风改变蔓延方向（含右键持续风通道与飞行风弹经过火场时节流续风），`WindField` 同权重阵风改为新吹出的优先。草地 shader 新增 `uGrassWindDir`/`uGrassGust` 与 `uGrassCharSpots` 焦化/余烬 uniform（默认值严格保持原公式，查看器 23 图不变）；燃烧区有火焰/烟雾粒子与燃烧簇点光。
- **S3 1–3 层“先点火盆再火烧藤蔓”两步**：从 `S3_brazier_01..03` 的 effects 移除自动去藤，藤蔓以运行时目标 `S3_vine_01..03` 挂载（不进冻结白名单 `targets.json`）。未点亮本层火盆、火盆被水浇灭或藤蔓处于湿阻期时烧藤被拒并提示；点亮后火烧藤永久隐藏 `PART_BeaconInt_Vine_0x`、禁用碰撞与 `OVERLAY_` 并写 `S3:vineBurnedX` flag 持久化。G2 遗留的 S1 厚藤帘 `S1_thick_vine` 烧穿后也接上永久隐藏禁碰与 `S1:thickVineBurned` 持久化。
- **配套**：`initGameplayEnvironment()` 从 `bind()` 移到 `init()`（修复无头会话 `envDataReady_` 一直为 false 的问题）；`agent.cpp` `targets` 快照对运行时目标用 `rt.reaction` 填充反应动作；`tools/full_clear.py` 更新为三层烧藤 + 环形 32.8m 地面站位 `(5.2,5.8)` 点火与风吹蔓延流程。
- **验证**：MSVC/MinGW 双构建通过，各自 `--game-selftest` 0 failure(s)，查看器 `--selftest` 23 图 0 failure(s)；内置 `--agent` 实弹冒烟通过（未点火盆烧藤被拒、三层火盆→火球烧藤实弹全成、火球点燃干草→风魔法把火顺风吹到远端火盆并链式解开 `S3_path_open`），截图已人工看图核查。

## 2026-12-24 · asset: 独立卡通玩法道具包（Blender 程序化生成 4 个 GLB + manifest + CREDITS）

- 新增 `资源/模型/Gameplay/`：`village_outdoor.glb`（7 栋木筋房与碰撞、6 套五部件 NPC 与笑脸、羊群货车、序章练习场三件套、4 宝箱与心之碎片、路牌旗帜、面粉面包、梯田水位与秧苗、5 个室外可燃点）、`extra_s1_props.glb`（二层厚藤帘与 `COL_PART`）、`extra_s4_wind.glb`（绕石柱导风铜管与进出风锚点）、`extra_s5_water.glb`（副水道阀 B、水位柱、吊桥式副桥与封闭奖励台），附 `manifest.json` 精确枢轴/锚点清单、`CREDITS.md` 原创版权说明与可复现脚本 `scripts/build_gameplay_assets.py`。全部原创代码几何、不触碰冻结 `ThreeTowers` 资产；Blender 5.1 无头构建成功并出 4 张预览图核查布局。尚未接入 C++（G7 接入）。

## 2026-12-24 · feat: 全量玩法 G2 湿阻燃、厚藤强化火烧穿、木箱烧毁重生、火盆吹旺/水熄同步、场地减速火区、黯蚀雾与序章练习场

- **新增纯逻辑模块 `reaction_world.h/.cpp`**（登记 `.vcxproj/.filters`，纳入 `selftest_full` 纯逻辑测试，模块断言由 82 增至 91 项）：
  - 湿阻燃：可燃障碍/木箱被水 `wet` 后 `wetPropSeconds`（默认 8s）内免疫火 `burn/ignite_spread/ignite_downwind/ignite`（拦截时不进入谜题/守护者护盾/通用染色，冒水汽并节流提示），湿动作同时清零厚藤烧穿进度。
  - 厚藤蔓/厚木闸：新增 `TargetDef.thick`（可选 `thick` JSON 字段，默认 false）；基础火拦截并提示需强化火，强化火每 tick 累积 `thickBurnSeconds`（默认 1.2s），途中仅出火花与烧穿百分比飘字，满进度一次性放行单次 `burn` 并幂等锁定（持续喷射不重复触发）。S1 厚藤帘 `S1_thick_vine` 在 `syncCombatScene` 按独立道具锚点 `ANCHOR_GP_ThickVine_S1` 运行时挂载（待 G7 道具 GLB 加载即生效），不污染静态 `targets.json` 的冻结导出锚点白名单自检。
  - 轻型木箱烧毁重生：`S1_crate` 火 `burn` 烧毁后隐藏 `PART_Crate` 并禁用碰撞、拦截烧毁期间风推；3s（`crateRespawnSeconds`）后在轨道起点重生——恢复显隐/碰撞/着色，并在谜题未解时 `PuzzleRuntime::resetProgress` 复位木箱进度与 `PART_Crate`/`PART_Plate` 位移（已解保护不复位，防死局也不破坏已完成机关）。
  - 火盆吹旺与水熄同步：`fan_flame` 累积火苗亮度加成与风向倾斜角（随时间衰减），沿风向喷出更亮更高火苗粒子并增强火盆自发光；水 `extinguish` 熄灭任何火盆（含 S6 已点亮的序列盆）并 `PuzzleRuntime::onExtinguishStep` 把未解序列 `seqIndex` 回退到被浇灭步，已解谜题保留 `solved` 不重新锁门但视觉火苗与点光同步熄灭（`extinguishedBraziers_` 覆盖集），随后立即可用火球重新点亮（火盆不被湿阻燃卡火）。
- **场地状态区接入会话固定步（`SurfaceZoneSystem`）**：玩家脚底采样的减速倍率通过 `PlayerInput.speedOverride` 平滑作用（翻滚不被覆盖），燃烧地面按 `damagePerSecond` 累积半心队列经 `combat_.debugDamagePlayerHalf` 扣血（受既有受击无敌保护），燃烧区定期播火星环境粒子。G6 队长/守护者泥池、水洼、火圈场地效果将直接写入该系统。
- **黯蚀雾 `CorruptFogSystem` 接入会话与存档**：`environment.json` 新增 `fogZones`（2 处室外非主路侧翼、1 处 S1 凹地，均解析现有锚点加偏移定位，不阻塞无宝珠主线）与 `gameplay` 阈值段；强化风锥命中累积曝光吹散、写 `save_.flags`（`fog:<id>`）并落盘，重进场景/读档瞬时恢复吹散态；普通风弹接近给节流提示；烟团体按 `visibility` 浓度渐隐绘制。
- **序章练习场三件套状态机接入（`PracticeYard`）**：在村口空地（村庄地标旁 +6,-10 / +13,-5 / +17,2 处，避开敌人警戒圈与门触发圈）生成 `Practice_FireTarget`（基础火烧）、`Practice_WindModel`（基础风吹转）、`Practice_WaterBucket`（基础水灌满）三个反应目标，自动吸附到后续 Blender 模型锚点 `ANCHOR_GP_Practice_Fire/Wind/Water`；正确元素进度飘字与反馈粒子、错元素不触发、练习火靶 3s 燃烧后 6s 焦痕复原；学会状态写 `practice:fire/wind/water` flag 持久化，首次各里程碑弹对应教学提示、全掌握弹总结提示。
- **新增文案**：`texts.json` 增加湿阻燃、厚藤提示、木箱重生、黯蚀雾、练习场四类教学等 12 条 `toast.*` 文案。
- **测试与验证**：`selftest_full` 新增湿阻燃到期恢复、厚藤基础火拒绝/强化 12 tick 单次烧穿锁定/水浇清零进度、木箱 3s 倒计时重生与期间禁推、火盆吹旺倾斜/水熄/立即重燃等断言；`selftest.cpp` 新增 G2 序列水熄回退（未解回退、已解不锁回）、`resetProgress` 前置满足后复位与已解保护、`thick` 字段默认 false、12 个 toast key 存在断言。验证：MSVC 与 MinGW 双构建通过、两套编译器 `--game-selftest` 均 `0 failure(s)`，查看器 `--selftest` 23 图 `0 failure(s)`。

## 2026-12-24 · feat: 全量玩法 G1 键位与数值回归文档、右键持续强化流、移除玩家近战及后续模块纯逻辑底座

- **键位回归（`input.h/.cpp`、`session.cpp`）**：左键 `BasicMagic` 按住/按下连发基础魔法（Idle 受冷却限制），右键 `ChargedMagic` 按住蓄力 1.2s 满蓄自动进入持续元素流（`Channeling` 每 0.1s tick 结算伤害与反应，持续按住持续喷射，松开右键立即结束并进入 3s 冷却；未满 1.2s 早松取消不释放且无冷却；单次安全上限 `activeDuration` 8s 自动收束）；无对应宝珠按右键弹出提示 toast（`texts.json` 新增 `toast.no_*_orb`）；普通鼠标滚轮切元素，Ctrl+滚轮调镜头距离，1/2/3 与 Tab 轮盘保留；Esc 暂停/切场景/死亡取消手势规则适配新状态机（Channeling 取消进 3s 冷却）。
- **移除玩家近战与数值还原**：彻底删除玩家三段近战（`MeleeDef`、左键近战、`applyNeutralHit`、`meleeSlash` 与挥击事件），保留敌人近战 `meleeHitTest` 与连携/追踪；`player.json` 还原 `maxHpHalf=10`（5 心）、`moveSpeed=6.0`（新增字段强校验）、翻滚 `4m/0.4s/无敌0.4s/CD0.8s`、受击无敌 1.0s；`spells.json` 还原基础触发 `LMB_press`、强化 `RMB_hold_stream`，风/水/火基础 CD `0.5/0.6/0.8`、伤害 `0.5/1/1`、射程 `12/14/14`，强化蓄力 1.2s、CD 3s。同步修正 `texts.json` 日记/提示不再描述按 E 或旧三一二顺序。
- **Agent 接口适配（`agent.cpp`、`docs/Agent自动化测试说明.md`）**：动作表改为 `basic_magic` / `charged_magic`（`magic` 兼容别名指向强化流），删除 `melee`；`cmdCast` 左键短按基础弹体、右键按住至满蓄并持续 `hold_s`（默认 1.2s）后松开。
- **后续里程碑纯逻辑底座（先行编写并 82 项断言实测通过）**：新增 `environment.h/.cpp` + `environment.json`（污染等级 3s smoothstep 消退、局部风场 `WindField`、昼夜时钟 `DayNightClock`、晴/雨/雾天气 `WeatherState`、减速/火区 `SurfaceZoneSystem`）、`fire_grid.h/.cpp`（S3 1m 四态网格火蔓延/湿阻/雨灭/焦土）、`corrupt_fog.h/.cpp`（黯蚀雾强化风持续吹散/渐隐/场景过滤）、`prop_anim.h`（枢轴旋转矩阵）、`village_props.h/.cpp`（宝箱开盖与首次开启、4 碎片换 1 心、序章练习场三件套状态机、NPC 五部位手势位姿）、纯头文件 `ring_wave.h`（G6 水波/火圈外扩：跳跃或翻滚躲避、单环最多命中一次）、`wind_duct.h`（G5 S4 导风口风路重定向与线段扫掠命中）、`lock_on.h`（G8 Q 锁定候选选择）、`gamepad_map.h`（G8 手柄死区/触发器/按键边沿映射）；全部登记 `ThreeTower.vcxproj`，由 `selftest_full.h/.cpp` 汇总 82 项纯逻辑断言接入 `runSelfTest`（`runSelfTest` 末尾统一执行）。
- **自检与修复（`selftest.cpp`、`combat.cpp`）**：全量适配新键位/数值/删除近战断言并新增 G1 专项断言（含按住满蓄自动转流、25 tick、松手 3s CD、早松无 CD 取消、暂停手势取消、左键按住连发、滚轮映射等）；顺带修复 `tryBeginCharge`/`tryBasicCast` 冷却阈值严格 `>0.0f` 导致冷却末帧残留微秒时拒发的 1 帧死区（改为 `1e-4f` 容差）；`environment.h`/`fire_grid.h` 统一 `class` 前置声明消除 MSVC C4099。
- **验证**：MSVC `Release|x64`（输出至独立目录 `x64/MsvcWork` 避免干扰本机已运行的游戏进程）与 MinGW `build_gcc.ps1`（`x64/MinGWRelease`）均构建通过；两套编译器二进制 `--game-selftest` 均 `0 failure(s)`；MSVC `--selftest` 23 张截图 / `0 failure(s)`（截图与日志写入系统临时目录，未污染仓库）。

## 2026-12-24 · docs: 玩法设计 v0.2 全量无折扣实施计划

- 新增 `docs/全量玩法实施计划.md` 并登记 `docs/README.md`：记录用户已确认的全量范围（P0/P1/P2 与加分项全做，推翻 D1–D6 相关删减）、独立新建卡通模型资产方案（不动冻结资产）、键位回归文档（左键基础魔法、右键按住蓄力持续喷射、滚轮切元素、移除玩家近战、保留追踪/连携等手感加法）与数值/机关去 E 化/Boss 机制/三层提示/调试工具/验收方案及 G0–G10 里程碑。纯文档变更，未改代码；基线 `--game-selftest` 已复核 `0 failure(s)`。

## 2026-12-24 · test: Agent 自动化测试协议与全流程通关脚本

- **内置 Agent 协议（`--agent --port <port>`）**：新增 `代码/ThreeTower/src/game/agent.h/.cpp`，以**隐藏 GL 窗口 + 虚拟时间逐帧步进**运行完整 `GameSession` 与真实渲染；本地 TCP JSON Lines 提供 `hello / observe / step / look_at / move_to / cast / interact / ui / wait / screenshot / debug / quit`。`debug` 为显式调试捷径（teleport/grant_orbs/set_flag/solve_puzzle/set_hp），其余动作只注入玩家可产生的输入（InputState Action 边沿、相机角、世界移动方向）并走真实玩法逻辑。
- **虚拟输入接入（最小改动）**：`InputState::update(raw, moveAxis)` 新重载（`poll` 复用）；`GameSession` 增加 `friend PlaytestAgentImpl`、虚拟输入/相机角字段（`agentInputActive_ / agentRaw_ / agentMove_ / agentLook_ / agentYaw_ / agentPitch_`）与 `lastToast` 记录；`update` 在虚拟模式下用 `input_.update` 取代 `poll` 并跳过 GLFW 光标读写（`setCursorCaptured` / `recenterCursor` 加守卫）；`main.cpp` 抽取 game 帧 lambda 供正常 `--game` 与 `--agent` 共用，`--agent` 隐藏窗口且默认存档独立为 `saves/agent_save.json`；`combat.h` 新增只读 `targets()`。
- **结构化观察与语义动作**：`observe` 输出模式/场景/玩家/进度/锚点/门/出口/交互点/谜题/反应目标（含各元素 basic/charged action）/敌人/Boss 护盾点/可燃点；`cast` 通过旋转真实越肩相机瞄准并复刻右键手势（基础/蓄力/2.5s 通道）；`interact` 支持真实接近 + E 边沿 + 日记自动关闭；`ui` 覆盖标题新游戏/继续、跳过叙事/演出、日记、对话选择/关闭、终章摘要返回标题、暂停/恢复；`screenshot`/`step.screenshot` 在 swap 前抓帧。
- **Python 客户端与全流程脚本（仅标准库）**：新增 `代码/ThreeTower/tools/agent_client.py`（启动/端口选择/日志/命令/`wait_for`/审计 debug 调用）与 `full_clear.py`（标题 → 开场 → 村庄 NPC 对话 → 风线 S4/S1 → 水线 S5/S2 → 火线 S6/S3 → 终章叙事 → 摘要 → 返回标题；输出 `report.json`、`summary.txt`、`commands.jsonl`、游戏日志与 19 张阶段截图）。解谜、战斗、交互、宝珠、门/渐黑、Boss、终章全部真实操作；仅用 `debug.teleport` 赶路/站位/回检查点治疗（报告可审计，实测 321 次全部为 teleport）。
- **工程**：`ThreeTower.vcxproj` 加入 `agent.cpp/.h` 与 `ws2_32.lib`、`ThreeTower.vcxproj.filters` 登记；本地被忽略的 `x64/build_gcc.ps1` 补 `-lws2_32`（不入库）。
- **文档**：新增 `docs/Agent自动化测试说明.md`（协议/快照/动作/debug 边界/脚本/限制/排查），登记 `docs/README.md`；更新 `代码/ThreeTower/README.md`、`README.md`、`docs/项目现状.md`。
- **改了哪些路径**：新增 `代码/ThreeTower/src/game/agent.h`、`agent.cpp`、`代码/ThreeTower/tools/agent_client.py`、`full_clear.py`、`docs/Agent自动化测试说明.md`；修改 `代码/ThreeTower/src/game/{input.h,input.cpp,session.h,session.cpp,combat.h}`、`代码/ThreeTower/src/main.cpp`、`代码/ThreeTower/ThreeTower.vcxproj`、`ThreeTower.vcxproj.filters`、`代码/ThreeTower/README.md`、`README.md`、`docs/{README.md,项目现状.md,CHANGELOG.md}`。
- **验证**：MSVC `Release|x64`（MSBuild）与 MinGW `build_gcc.ps1` 均构建通过；`--game-selftest` 271 项 PASS / `0 failure(s)`；`--selftest selftest_shots` 23 张截图 / 109 项 PASS / `0 failure(s)`；两套二进制分别运行 `python 代码\ThreeTower\tools\full_clear.py --out <temp>` 全部 7 阶段 PASS（wall 约 85s，虚拟 `play_time=270.9113s`、`deaths=2` 两次完全一致；`debug_count=321` 全为 `teleport`）；人工抽检标题、Boss 击败、终章摘要截图正常渲染。

## 2026-12-24 · feat: 配乐试听导出（`--bgm-export [dir]`）

- **无窗口试听导出**：`代码/ThreeTower/src/main.cpp` 新增 `--bgm-export [dir]`，在创建窗口 / GLFW 前直接调用 `synthesizeBgmLibrary()`，把 6 首配乐写成 16-bit 单声道 22050Hz PCM WAV：`01_title.wav`、`02_overworld.wav`、`03_ruins.wav`、`04_combat.wav`、`05_boss.wav`、`06_ending.wav`（默认输出 `bgm_preview/`，可指定目录）；打印曲名 / 时长 / 路径，写完退出。不依赖资产 / GL / 音频设备，方便直接用系统播放器试听。
- **文档**：`代码/ThreeTower/README.md` 快速开始补充试听命令；`docs/项目现状.md` 运行约定补充 `--bgm-export [dir]`。
- **改了哪些路径**：`代码/ThreeTower/src/main.cpp`、`代码/ThreeTower/README.md`、`docs/{CHANGELOG.md,项目现状.md}`。
- **验证**：MinGW g++ 与 MSVC `Release|x64` 构建通过；两套二进制 `--bgm-export <dir>` 均 6/6 WAV（`file` 校验为 RIFF/WAVE PCM 16 bit mono 22050 Hz，约 0.67–1.18 MB/首）；`--game-selftest` 271 PASS / 0 failure(s)；`--selftest selftest_shots` 23 图 / 109 PASS / 0 failure(s)。

## 2026-12-24 · feat: 程序化配乐（6 首代码合成曲目 + 场景自适应切换）

- **代码合成（无外部音频资源）**：新增 `代码/ThreeTower/src/game/bgm.h/.cpp`（登记 `ThreeTower.vcxproj` / `.filters`）。C++ 直接合成 22050Hz 单声道 16-bit PCM，6 首确定性循环曲目：`title` 雾中三塔（D 小调 72 BPM / 26.7s）、`overworld` 麦溪晨风（G 大调 100 BPM / 19.2s）、`ruins` 尘封回廊（A 小调 84 BPM / 22.9s）、`combat` 蚀影来袭（E 小调 126 BPM / 15.2s）、`boss` 塔心守卫（D 和声小调 142 BPM / 20.3s）、`ending` 三塔重明（C 大调 88 BPM / 21.8s）。合成器含 Pad / Strings / Choir / Flute / Bell / Pluck / Bass / Brass / Arp / Sine 音色与 Kick / Snare / Hat / Shaker / Rim / Tom / Crash 鼓组；尾音越界回绕到开头实现无缝循环，DC 去除 + 峰值归一 0.86（约 3.5MB 内存，不新增二进制资产）。
- **流式播放 / 交叉淡化**：`audio.h/.cpp` 扩展 `BgmTrack` 与 `playBgm / stopBgm / setBgmDuck / update / currentBgm / hasBgm / bgmLoadedCount / bgmReady`；独立 waveOut 设备 + 8×1536 采样缓冲轮转，`update()` 每帧补齐完成缓冲；切曲 1.2s 交叉淡化（重置旧队列避免延迟）、停曲 0.6s；暂停/死亡、对话/演出/轮盘、叙事/摘要分级平滑压低；主音量同时作用于音效与配乐（配乐 ×0.34）；未初始化 / 无音频设备 / 无设备句柄时全部安全 no-op。
- **场景与战况自适应**：`session.h/.cpp` 新增 `BgmSelection` / `selectBgmTrack` 纯逻辑与 `desiredBgmTrack / updateBgm`：标题与开场字幕 → Title；外景探索 → Overworld；室内堡垒/谜题 → Ruins；杂兵 Chase/Attack/Hurt 触发 Combat 并保持 4s 防抖；队长/守护者进入战斗阶段触发 Boss 并保持 3s 防抖（优先于 Combat）；终章字幕/摘要与三建筑全解放外景 → Ending；切场景 / 重生 / 新游戏 / 返回标题清空保持计时。每次切歌 stdout 记录 `[audio] bgm -> <id> (<name>)`。
- **HUD / 存档**：暂停菜单音量滑块标签改为「主音量（音效 + 配乐）」，继续复用 `masterVolume` 与 0.4s debounce 写盘，不新增存档字段。
- **自检**：`--game-selftest` 267 → **271 项**（新增 4 条：6 首曲目确定性 / 非静音 / 峰值归一不削波 / 循环接缝 / 校验和互异；上下文选择优先级；未初始化 AudioSystem 的 BGM API 安全 no-op；会话开场/外景/室内/返回标题映射）；`--selftest` 23 张截图 / 109 项 / `0 failure(s)` 保持不变。
- **改了哪些路径**：新增 `代码/ThreeTower/src/game/bgm.h`、`bgm.cpp`；修改 `代码/ThreeTower/src/game/{audio.h,audio.cpp,session.h,session.cpp,hud.cpp,selftest.cpp}`、`代码/ThreeTower/ThreeTower.vcxproj`、`ThreeTower.vcxproj.filters`；同步 `docs/{CHANGELOG.md,项目现状.md,玩法开发说明.md,下一步开发计划.md,游戏测试问题汇总.md}`、`README.md`、`代码/ThreeTower/README.md`。
- **验证**：MSVC Visual Studio 18 `Release|x64`（`ThreeTower.slnx`）与 MinGW g++ C++20 `x64/build_gcc.ps1` 均构建通过（0 错误，触及文件消除 C4244）；两套二进制 `ThreeTower.exe --game-selftest` 均 **271 PASS / 0 failure(s)**；`--selftest selftest_shots` 23 张截图 / 109 PASS / 0 failure(s)；实机窗口冒烟 `--game --new` 输出 `sfx loaded 22/22, bgm generated 6/6, ready=1` 与 `bgm -> title (雾中三塔)`，`--game --spawn -45 17.6` 输出 `bgm -> overworld (麦溪晨风)`，stderr 为空。**验证边界**：自动化覆盖合成质量指标、曲目选择与真实设备打开/切曲日志；尚未由人工完成听感验收。

## 2026-12-23 · fix: 代码审查修复（冻结资产合规恢复 / 部件跨局残留 / 相机穿墙与遮挡残留 / PRNG / 数据校验 / HUD 细节）

- **冻结资产违规改动恢复（AGENTS.md §3）**：HEAD `0e40e37` 曾重导出 `资源/模型/ThreeTowers/export/scene_beacon.glb` 并修改 `资源/模型/ThreeTowers/scripts/build_scene_beacon.py`、`deliver/S3_Beacon/scripts/build_scene_beacon.py`（后者还含 Python 循环变量泄漏 `a0/a1` 导致的重复悬空护栏）。现已将三者字节级恢复为冻结版本（与 `31a964c` 完全一致）；S3 塔内壁与低护栏碰撞修正迁移到 `CollisionWorld::build`（`collision.cpp`）运行时三角覆盖：`COL_BeaconInt_Wall_Inner` 替换为 24 边形圆筒（内顶点半径 7.99m，贴合可见 r=8 塔壁，不再用外接方筒四角 11.31m 留空气墙），`COL_BeaconInt_Railing` 替换为贴合可见扶手的低护栏（坡道 r=4.82 高 ~1m、二/三层与四层平台内侧弧 r=3.3、顶部梯井护栏；去掉原 5 边形贯穿 z=-0.1..36 的全高空气墙，一层平台内侧 150..195° 不设碰撞护栏以保证楼梯处火球跨空洞命中火盆 01，同时去掉原脚本泄漏产生的额外悬空碰撞弧）。对 `GameSession` 与自检所有 `build()` 调用统一生效。
- **P1 部件状态跨场景 / 跨周目残留**：`applySceneSwitch` 此前只清补间表但不清 `PartStates`，未解谜题的半途移动部件会把旧位置（及旧渲染/碰撞位姿）带进新场景；`resetProgressForNewGame` 也不重置 `parts_`，「返回标题 → 新游戏」后已升起的门/浮台残留旧值。现两处均在 `refreshPartPoses()` 前执行 `parts_.reset()` 并清理 `partTweens_ / partPulses_ / pendingColDisable_ / hiddenParts_ / overlays_`，再由已解谜题 `restoreScene` 重放、linkedParts 与水位同步恢复应有状态。
- **P2 返回标题模态残留与 0 血写盘**：`returnToTitleFromEnding`（同时被暂停菜单「返回标题」调用）现统一清理 `cinematic_`（skip 不触发 endEffects）、开场/终章叙事、对话、日记、轮盘、死亡演出与待处理按钮 action，并在 `hpHalf_ < 1` 时恢复满血内存值；`saveNow` 写盘血量下限夹取为 1，死亡演出中返回标题不会再把 `hpHalf=0` 写进存档。
- **相机越肩/防穿墙与贴镜头敌人遮挡**：室外越肩偏移同样经过肩部碰撞探测与头到目标点回缩，`COL_*` 建筑吊臂改用 `cameraSphereDistance` 球体扫掠（原单射线起点入墙后失效，TT23-13 贴墙看镜头进墙修复更彻底）；贴镜头敌人隐藏记录到 `cameraHiddenSkins_` 并在每次 `updateCamera` 末尾统一恢复/重算，演出/标题/终章摘要/叙事期间不做跟随相机遮挡隐藏——修复原先敌人被隐藏后进入 Boss 演出在演出机位里仍不可见的问题。`updateCamera` 在各早退分支均会执行，恢复覆盖全部模态路径。
- **演出与终章世界时钟冻结**：`simTime_` 与风/水磨坊、风向轮角度在 `cinematic_.active()` 期间不再递增（原在演出分支前递增，注释声称冻结但实际仍转）；`worldFrozenForRender()` 补入 `cinematic_.active() || endingSummary_ || deathSequenceActive_`，主循环 `view.animTime` 在演出/摘要/死亡演出期间同步冻结。
- **数据与 PRNG 修复**：`targets.json` `offset` 由 `double` 转 `float` 后补 `std::isfinite` 校验（拒绝 `1e100` 溢出为 `inf` 导致目标不可命中）；`VfxSystem::randState_` 从 `float`（只有 24 位有效尾数且原代码把状态掩码到 23 位后反复 float 截断，伴随 MSVC C4305 警告）改为 `std::uint32_t` 标准 xorshift32，取高 24 位映射 `[0,1)`，消除 MSVC C4305 警告。
- **HUD 细节**：`drawInteractPrompt` 左侧已有 E 键帽时去掉正文开头的「按 E 」（`std::string_view` 字节安全前缀剥离），不再显示成「[E] 按 E 取走…」并按正文宽度重算框宽；罗盘下方距离标签补半透明深色底胶囊，避免浅色草地上几乎不可读。
- **自检回归**：新增 2 条 `ch.check`（`targets.json` offset 超 float 范围拒绝；部件跨新游戏归零 + 死亡/对话模态返回标题状态清理 + 磁盘血量 ≥1），PRNG 离散度断言并入 VFX 预设测试；`--game-selftest` PASS 行 265→267。
- **改了哪些路径**：`资源/模型/ThreeTowers/export/scene_beacon.glb`（恢复冻结版）、`资源/模型/ThreeTowers/scripts/build_scene_beacon.py`（恢复）、`资源/模型/ThreeTowers/deliver/S3_Beacon/scripts/build_scene_beacon.py`（恢复）、`代码/ThreeTower/src/game/{collision.cpp,collision.h,session.cpp,session.h,hud.cpp,vfx.h,vfx.cpp,combat_data.cpp,selftest.cpp}`、`docs/{CHANGELOG.md,项目现状.md,游戏测试问题汇总_2026-12-23.md}`。
- **验证**：MSVC Release|x64 全量 Rebuild 零错误零警告通过；`--game-selftest` 267 PASS 行 / 0 failure(s)（MSVC 与 MinGW `build_gcc.ps1` 各自实跑二进制均通过）；`--selftest selftest_shots` 23 张截图 / 0 failure(s)，与基线 `selftest_shots_baseline` 22/23 逐像素一致（仅 `view_ui` FPS 文字差异）；实机窗口冒烟 `--game` 室外风车门前 `--spawn -45 17.6`（TT23-13 原穿墙点）角色在楼外正常渲染、S3 存档标题背景场景加载正常，stderr 均为空、退出码 0。冻结三文件与 `31a964c` 逐字节一致。

## 2026-12-23 · docs: 新增实机试玩测试问题汇总（2026-12-23）

- **只读实机测试**：按用户指定从 `启动游戏_新存档.bat` 启动，实机覆盖标题/继续/新游戏/暂停设置、基础操作、NPC 对话、外景门锁、三堡垒入门、S1–S6 首检查点、S4 队长登场→取宝珠→手记→回传、S5 注水阀→水位 2→过桥→治水官登场、S6 战斗/死亡重生、终章字幕→摘要（返回标题仅 Tab+Enter 可用）、已通关存档续玩。
- **结果**：新记录 14 项（P1×1：终章摘要“返回标题”鼠标点不到；P2×7：演出期底部 HUD 未隐藏、S6 进度标签误为“风铃之门”、toast 盖罗盘、Boss 条压目标条、村长指路方向错、取宝珠回传后检查点未更新、启动 bat 在 UTF-8 代码页失败；P3×6）。上轮 PT-01/PT-03/PT-07 通过，PT-02/PT-06 部分通过，PT-04/PT-05 未复测。
- **改了哪些路径**：仅文档——新增 `docs/游戏测试问题汇总_2026-12-23.md`，登记 `docs/README.md`、`docs/CHANGELOG.md`；未改动任何代码、数据或资产；证据在未入库的 `playtest_evidence/2026-12-23/`。
- **验证**：不涉及构建；游戏进程均正常关闭；仓库 `saves/save.json` 已被 `--new` 重置（原档备份于 `%TEMP%\threetowers_playtest\save_before_1223.json`）。

## 2026-12-23 · fix: 可玩性阶段 4 终审修复（死亡暂停冻结 / 有限锥端盖 / 设置回归补全 / 文档同步）

- **D5 暂停冻结死亡计时**：死亡演出分支改为 `deathSequenceActive_ && !paused_`，暂停菜单打开时不再推进 0.8s 计时/重生；`debugAdvanceDeathSequence` 同样在 paused 时返回 false；新增 `debugSetPaused` 自检钩子，D5 断言补「暂停 0.9s 仍演出、恢复后重生」。
- **B11 有限锥几何**：`pointInConeRadius` 改为有限锥体三段判定（内部 / 端盖圆盘 / 有限侧面母线距离），修复射程外球近似误命中；自检新增 15.5m/22°/1m 端盖反例不命中（水射程 14m）。
- **C7 设置回归补全**：新游戏后自检读取磁盘 `settings` 断言四项（sensitivity/masterVolume/fovDeg/invertY）全部保留，并验证重载会话字段。
- **文档**：`docs/项目现状.md` 修正 B8 表述为「硬直或背身均 ×2」；`docs/可玩性审查与修复方案.md` §11 补 D6 统计为当前会话累计、新游戏清零；根 `README.md` 状态/自检计数更新为 258 项与可玩性阶段 0–4 完成。
- **改了哪些路径**：`代码/ThreeTower/src/game/{session.h,session.cpp,combat.cpp,selftest.cpp}`、`docs/{CHANGELOG.md,项目现状.md,可玩性审查与修复方案.md}`、`README.md`。
- **验证**：MinGW 构建通过；`--game-selftest` **258 PASS / 0 failure(s)**；`--selftest selftest_shots` 23 张截图 / 0 failure(s)。

## 2026-12-23 · fix: 可玩性阶段 4 审查修复（新游戏保留设置 / 死亡演出冻结玩法 / 近战背身×2 / 吸附锥边与方向 / 设置 debounce / 文档延期项）

- **C7 新游戏保留设置（P1）**：`init` 在 `startNew / --spawn` 时先读取磁盘存档中的 settings 再重置进度；`resetProgressForNewGame` 暂存并恢复 sensitivity/masterVolume/fovDeg/invertY；自检新增「设置 → 新游戏 → 重载仍保留」断言。
- **C7 设置写盘 debounce**：`drawHud` 回写只标记 `settingsDirty_` + 0.4s 计时，`update` 到期再 `saveNow`（暂停退出 / 返回标题时立即落盘），拖动滑块不再逐帧写盘。
- **D5 死亡演出冻结玩法**：`deathSequenceActive_` 期间短路普通 gameplay 块（输入 / 交互 / 固定步模拟 / 交互触发），只推进演出计时、镜头与主角死亡姿态；计时结束再 `triggerRespawn`；自检路径保持。
- **B8 背身 ×2 + 三段连招**：近战对硬直或背身目标 ×2（1.2 + 1.2 + 1.92 = 4.32 ≥ Knight 3 HP），自检新增 Knight 背身三段连招击杀断言；正面测试目标改为面向玩家避免误吃背身倍率。
- **B11 锥边相交 + 命中方向**：`pointInConeRadius` 增加角半径扩展（目标球与锥面相交即命中，覆盖 26°/4m/1m 目标）；`hitActorWithSpell` 传入吸附后的 `useDir`，Knight 正面盾挡方向与实际通道一致；自检补锥边用例。
- **D6 新游戏重置用时**：`resetProgressForNewGame` 清零 `playTime_`（死亡次数已清零）；摘要统计为当前存档会话内累计（跨进程统计未持久化，已在方案 §11 注明）。
- **文档**：`docs/可玩性审查与修复方案.md` 追加 §11「实施记录与延期项」（明确 B9 场地效果 / C7 全屏重绑定 / C1 残影等延期项与偏离数值）；`代码/ThreeTower/README.md` 与 `docs/下一步开发计划.md` 移速说明 6→7.5 m/s；CHANGELOG 修正 C5 “固定步调用”为按帧 tick。
- **改了哪些路径**：`代码/ThreeTower/src/game/{session.h,session.cpp,combat.cpp,selftest.cpp}`、`docs/{CHANGELOG.md,项目现状.md,可玩性审查与修复方案.md,下一步开发计划.md}`、`代码/ThreeTower/README.md`。
- **验证**：MinGW 构建通过；`--game-selftest` **258 PASS / 0 failure(s)**；`--selftest selftest_shots` 23 张截图 / 0 failure(s)。

## 2026-12-23 · feat: 可玩性阶段 4 — P2 打磨（B8/B9/B10/B11/C5/C6/C7/D5/D6/D7）

- **B8 近战伤害**：`player.json` melee `baseDamageScaleVsFireBasic 0.333333→0.6`；`combat.cpp` 对已硬直目标伤害 ×2（背身不额外加成）；自检正常 0.6 / 硬直 1.2。
- **B9 队长 / 守护者数据差异化**：AshGuard `extinguish.cooldown 5→3.5`；三队长 dash / ring 3.8 / ring 4.0 与时长差异；三守护者 3/3/4 护盾点与 roll 速度差异（自检断言）。方案建议的场地效果（风痕减速带 / 周期水位 / 火环燃烧区）未实现，保留为后续增强。
- **B10 磨盘滚动对齐**：`enemies.json` Millstone `roll.windup 0.5→1.2`、`roll.duration 0.5→0.8` 对齐 `Attack_Roll` clip；自检按 export report 前摇表断言 6 个 Boss 全部动作 windup 与 clip 差 ≤0.15s。
- **B11 强化通道瞄准**：`combat.cpp` 新增 `pointInConeRadius()`（反应目标按 halfExtents 球近似判定，不再要求中心点入锥），并在 `settleChannelTick` 增加 +10° 目标吸附（严格锥外但扩展锥内的最近反应目标）；自检验证 22° 吸附命中 / 35° 不命中、水锥 28° 靠半径命中 / 60° 不命中。
- **C5 移动锁宽限**：`MoveGate` 增加 `lockTimer`（`lock(0.25s)` 自动放行；松开方向键仍立即解锁）；会话固定步调用 `tick(dt)`；自检 0.3s 后自动解锁且 filter 放行。
- **C6 移速**：`PlayerConfig::moveSpeed 6→7.5`；既有固定位移基线测试（坡面 / 胶囊墙 / S4 闸门 / S6 台地）显式 pin `moveSpeed=6` 或 `accel=0`；新增 C6 断言。
- **C7 设置持久化 + FOV / 反转 Y / 返回标题**：`SaveData` 新增 `sensitivity/masterVolume/fovDeg/invertY`，`save.cpp` 校验并读写可选 `settings` 对象；会话 init 读取、bind 应用音量、`effectiveFovDeg` 基准改用用户 FOV、鼠标 Y 可反转；暂停菜单新增「视野 FOV」滑块、「反转 Y 轴」复选框与「返回标题」按钮；设置变更写档；自检验证写读/重载/FOV 基准。全屏/分辨率/按键重绑定未实现。
- **D5 死亡演出**：新增 `startDeathSequence`（0.8s 红色渐晕 + 「你倒下了」+ 失败原因文案）→ `triggerRespawn`；落水/坠落/被击败都走同一演出；`deathCount_` 统计；HUD 新增死亡遮罩；自检验证 0.4s 仍演出、0.9s 后重生满血并计数。
- **D6 终章摘要**：终章 2 句字幕后进入摘要面板（用时 / 倒下次数 / 日记收集统计 + 「返回标题」按钮），`updateCamera` 在摘要期间拉远至 9m（不修改用户镜头设置）；返回标题后保留存档；自检验证流程。
- **D7 S5 注水阀**：`PuzzleDef.lockAfterSolvedTargets`（`puzzles.json` S5_tide_valve 配置 `S5_valve_fill`）；已解后只允许补回到目标水位 2、不允许超过（避免误触 3 格淹桥；仍允许排水后补回，避免硬锁软锁）；自检验证不超 2、排水到 1、补回 2。
- **自检与文档**：新增 10 条断言（D7/B8/B10/B11/C5/C6/C7/D5/D6/B9）；`--game-selftest` 248 → **258 PASS**；`--selftest` 23 张截图 / 0 failure(s)。既有测试按新数值/新语义同步（S5 clamp→锁定语义、近战比例、移速基线 pin 6）。
- **改了哪些路径**：`代码/ThreeTower/src/game/{save.h,save.cpp,input.h,player.h,combat.cpp,puzzle_data.h,puzzle_data.cpp,puzzle.cpp,world? no,session.h,session.cpp,hud.h,hud.cpp,selftest.cpp}`、`资源/玩法数据/{puzzles.json,enemies.json,player.json,texts.json}`、`docs/CHANGELOG.md`、`docs/项目现状.md`。

## 2026-12-23 · fix: 可玩性阶段 3 审查修复（外景 Shade 元素 / 外景 AI 碰撞坡度 / 路线覆盖 / 检查点重复回血 / 实际击杀时间与真实通道回归）

- **D1 外景 Shade 战斗元素**：新增 `GameSession::sceneActorElement()`，外景（`def.element` 为空）Shade 战斗元素默认 `wind`，与视觉变体一致（风 1 击 / 其他 2 击）；`syncCombatScene` 与 Shade 变体共用该函数。
- **D1 外景 AI 碰撞与坡度**：新增 `GameSession::outdoorAiBlocked()`（地形上坡 >42° 视为阻挡 + 外景 `CollisionWorld::segmentHit`），`makeAiQuery()` 外景分支接入；自检断言平地可走、陡坡边（(4,47)→(5,47)）被挡。
- **D1 路线覆盖**：新增 3 条路边日记（`OUT_diary_04..06`，位置 (-78,55)/(60,-70)/(42,68)）与对应文本，三条路线各 ≥2 个路边日记（共 6 条），M6 日记总数 14 → 17；D1 自检补路线象限计数与间距覆盖。
- **D1 数据校验**：`world.cpp` actor `position` 校验有限值与外景安全边界（±149m、z -8..84），并检查可选 `anchor` 字段类型错误。
- **D2/D3 自检补足**：新增 headless 锚点覆盖 `debugSetAnchorOverride`，D2 自检真实调用 `debugRunInteraction("S4_orb_wind")` 断言传送后坐标 = 入口锚点 + 日记模态 + 持珠；检查点逻辑抽为 `applyCheckpoint()`，同一检查点受伤后再踩也回满并写档（新增 `debugTriggerCheckpoint` 自检断言 hp 3→10、存档 hpHalf=10、重复踩回满）。
- **B6 数值与自检**：为满足「实际击杀时间差 ≤25%」，风基础伤害 0.75→0.8、火基础冷却 0.8→0.7（Knight 3 血保持）；基础 DPS 风 1.60 / 水 1.67 / 火 1.93（差异 20.6%）；B6 自检新增 `CombatRuntime` 实际连发击杀时间（队长 12.95/11.97/10.62s，背向 Knight 1.97/1.77/2.05s，差异均 ≤25%）与数值断言。
- **B7 真实通道回归 + AshGuard 窗口配置**：B7 自检改为真实 `CombatRuntime` 强化风通道（连续目标 S1_root_01/02 + 每 0.1s 反应转发 `boss.onRootReaction`）验证 2.5s 单通道破 2 点，再验证窗口期 4s 低频砸地；`enemies.json` 为 AshGuard 显式配置 `slam` 块（radius 3.5 / windup 1.0 / damageHalf 2 / cooldown 3.0），窗口反击使用配置参数而非默认值。
- **改了哪些路径**：`代码/ThreeTower/src/game/{world.cpp,session.h,session.cpp,selftest.cpp}`、`资源/玩法数据/{scenes? no,puzzles.json,texts.json,enemies.json,spells.json}`、`docs/CHANGELOG.md`、`docs/项目现状.md`。
- **验证**：MinGW 构建通过；`--game-selftest` **248 PASS / 0 failure(s)**；`--selftest selftest_shots` 23 张截图 / 0 failure(s)。风线指标：杂兵 5.0s、队长 13.3s、老磨盘 32.2s。

## 2026-12-23 · feat: 可玩性阶段 3 — P1 节奏与奖励（D1/D2/D3/D4/B6/B7）

- **D1 外景填充**：`scenes.json` outdoor 新增 6 个野外敌人（3 组：Shade+Knight，世界坐标 `position`，分别位于风语哨垒 / 潮闸堡 / 余烬岗方向的路线上）与 3 条路边日记交互（`puzzles.json` + `texts.json` `diary.Road_*`）；`SceneActorDef` 支持可选 `position`（`world.h/.cpp` 解析校验，validateAnchors 跳过位置 actor），`spawnActorsForScene` 幂等加载外景 actor（`applySceneSwitch` 外景调用），`syncCombatScene` / `syncAiScene` 支持世界坐标（外景 z 取地形）；Shade 外景默认风变体。M6 日记计数 11→14。
- **D2 取宝珠传送 + 杂兵不重生**：`puzzle_data` 新增 `InteractionDef.returnToEntry`；三处宝珠交互（S4_orb_wind / S5_orb_water / S6_orb_fire）配置 `returnToEntry:true`，`runInteraction` 取珠后传送回当前堡垒 `entryAnchor` 并提示 `toast.return_entry`、锁存出口；新增 `GameSession::minionDormantOnSceneLoad()`，队长已击败（`defeatedCaptains` 或 `boss:S*_captain` flag）时该堡垒杂兵载入即 `dormant`（隐藏且不参与战斗）。
- **D3 检查点回血**：新增 `healToFull()`；检查点触发时回满生命并写档，toast 改为 `toast.checkpoint_heal`（「检查点已保存 · 生命已恢复」）；新增 `debugSetHpHalf / debugHealToFull` 自检钩子。
- **D4 奖励时序修正**：`FrameState` 新增 `sealBroken[3]`；`GameSession` 新增 `sealBroken_[3]` 与 `buildingSealBroken()`。宝珠只置 `sealBroken`（`scene.cpp` SEAL 强度 1.7），守护者击败（BossEvent::Defeat / flag）才置 `clean`（OVERLAY 隐藏 / 叶片水轮启动 / SEAL 2.8），队长击败置对应 `corrupt_[fortressIndex]=false` 净化堡垒外景；`BossDef` 新增 `fortressIndex`（三队长 0/1/2 + `defeatFlag` boss:S4/S5/S6_captain）；`applyOrbCleanState` 按存档完整恢复三态；查看器 `sealBroken=clean` 保持 `--selftest` 23 图不变。更新 5 条旧断言（宝珠不再直接 clean）并新增 D4 断言。
- **B6 数值重平衡**：`spells.json` 风基础伤害 0.5→0.75、风强化 damagePerTick 0.125→0.2、火强化 0.25→0.2；`enemies.json` Knight hp 4→3、Knight/Shade detectRadius 8→12、Knight attackWindup 0.8→0.7、三守护者 hp 20→16、windowDamageCap 10→8、磨盘/泥沼怪 exposureNeeded 2.0→1.2（偏离方案 1.5：2.5s 单通道破 2 点需每点 ≤1.25s）；`player.json` 翻滚冷却 0.8→0.6。基础 DPS：风 1.5 / 水 1.67 / 火 1.75（差异 16.7% ≤25%）。
- **B7 强化循环与窗口反击**：`CombatRuntime::startCharge` 开始计时冷却（3.0s），`updateChannel` 结束时只保留剩余冷却（风线循环 6.7s → 3.7s），早松取消清零；`BossRuntime::tickGuardianWindow` 每 4s 一次小范围砸地（`slamRadius` 内 `slamDamageHalf`，发出 RingBurst 事件）；磨盘/泥沼怪单次通道可破 2 个护盾点。
- **自检与文档**：新增 D1/D2/D3/D4/B6/B7 共 6 条断言；按新数值更新既有断言（法术值/演员血量/连招/通道/翻滚冷却/盾挡/伤害门/磨盘与灰烬守卫护盾门与窗口上限/Sludge 数据/A2 血量/B3 警觉/C3 冷却）；`--game-selftest` 242 → **248 PASS**，`--selftest` 23 图 / 0 failure(s)。风线脚本指标：杂兵 10.6→5.0s、队长 21.2→13.8s、老磨盘 77.8→32.2s。
- **改了哪些路径**：`代码/ThreeTower/src/scene.h`、`代码/ThreeTower/src/scene.cpp`、`代码/ThreeTower/src/main.cpp`、`代码/ThreeTower/src/game/{world.h,world.cpp,combat_data.h,combat_data.cpp,puzzle_data.h,puzzle_data.cpp,session.h,session.cpp,combat.cpp,boss.h,boss.cpp,selftest.cpp}`、`资源/玩法数据/{scenes.json,puzzles.json,texts.json,spells.json,enemies.json,player.json}`、`docs/CHANGELOG.md`、`docs/项目现状.md`。

## 2026-12-23 · fix: 可玩性阶段 2 审查修复（A4 目标筛选 / B3 真实风弹警觉 / A5 提示排队 / C1 后仰方向 / C2 碰撞速度 / C3 触发词 / C4 施法排队与文案）

- **A4 目标筛选修正**：`objectiveText()` 之前误把带 `requiresOrb` 的建筑门当作未取宝珠目标；新增 `orbForFortressScene()`（scene_wind_outpost→wind / scene_tide_fort→water / scene_cinder_ridge→fire），目标文本只遍历无 `requiresOrb` 的堡垒门，按未取宝珠筛选最近堡垒；罗盘标记同步复用该映射。自检补 `orbForFortressScene` 断言。
- **B3 真实风弹回归 + 防无限硬直**：`ActorRuntime` 硬直施加改为「已硬直或 0.35s 免疫期内不刷新/不重施」（`ActorStatus.staggerImmunity`），避免连续风弹把杂兵永久锁在硬直；`AiRuntime` 在受击警觉期间处于硬直时状态记为 Chase（仍不移动），硬直结束立即追击。自检改为真实 `CombatRuntime` 风弹 9m 命中：命中当帧即进入 Chase（dt=0），不再用无元素物理命中绕过。
- **A5 提示排队**：`showHint` 遇到高优先级 toast（宝珠获得等）时把提示放入 `hintQueue_`，待当前 toast 结束后由 `flushHintQueue()` 依次弹出，避免覆盖宝珠提示或同帧多条提示互相覆盖。
- **C1 后仰方向**：受击姿态 pitch 改为负值（yaw=0 面朝 -Y 时正 pitch 为前倾），通道姿态改为前倾；自检断言 hurt.pitch < 0、蓄力后仰、通道前倾。
- **C2 碰撞后速度**：地形/网格模式在位置与胶囊推离解析后按实际位移回写水平速度（边界 clamp / 墙体推离后清除残留速度，贴墙不再全速 Run）；Run 播放速度随实际移速缩放（0.35–1.35×）且切换 clip 不再清零时间；自检补边界处 speed 归零断言。
- **C3 触发词元数据**：`spells.json` 基础 trigger 改为 `RMB_press`（controls 同步），`magic.cpp` 校验期望值更新，自检元数据断言同步；不再与「按下即发」行为矛盾。
- **C4 施法期间排队 + 文案**：新增 `GameSession::handleElementHotkey()`：Idle 立即切换；Charging/Channeling 期间记录为 `queuedElement_`，施法回到 Idle 的固定 tick 立即切换；HUD 底部提示与轮盘副标题更新为「1/2/3 直接切元素 / 再按 Tab 取消」；自检补会话级热键切换断言。
- **改了哪些路径**：`代码/ThreeTower/src/game/{actor.h,actor.cpp,ai.cpp,player.cpp,session.h,session.cpp,hud.cpp,magic.cpp,world.h,world.cpp,selftest.cpp}`、`资源/玩法数据/spells.json`、`docs/CHANGELOG.md`、`docs/项目现状.md`。
- **验证**：MinGW 构建通过；`--game-selftest` **242 PASS / 0 failure(s)**；`--selftest selftest_shots` 23 张截图 / 0 failure(s)。

## 2026-12-23 · feat: 可玩性阶段 2 — P1 引导与手感（A4/A5/A6/A7/B3/B5/C1/C2/C3/C4）

- **A4 罗盘 / 目标方向**：`hud.h/.cpp` 新增 `compassBearingDeg()`（相机前向 `(-cos yaw,-sin yaw)`，0=正前、+右）、`compassDirectionIndex()`（8 向索引）、`projectWorldToScreen()`；`HudSnapshot` 新增 `compassVisible/compassMarkers`，`drawHud` 顶部绘制罗盘条（外景三堡垒未取宝珠 / 已取宝珠后未解放建筑，方位 + 距离 + 元素色）；`objectiveText()` 追加「最近的未取宝珠堡垒：名称（方向 Nm）」；`texts.json` 新增 6 个罗盘名 + 8 个方向 + `ui.objective.nearest`。
- **A5 情境提示系统**：`texts.json` 新增 `hints`（magic_basic / roll_dodge / knight_shield / orb_charged / indoor_magic / guardian_shield / interact 共 7 条）；`TextData` 解析并校验 id 唯一 / textKey 存在；`GameSession::showHint` / `updateContextualHints` 按状态与事件触发（村庄开场、12m 内遇敌、盾挡、得宝珠、进室内、见守护者、出现 E 提示），`once` 只弹一次；自检 `debugShowHint` 验证首次 true / 再次 false。
- **A6 NPC 可见标记**：`HudWorldMarker` + `drawWorldMarkers`（脚底双圈 + 名牌 + 距离，30m 内）；会话在 `drawHud` 对 `dialogueKey` 交互点（4 个村庄 NPC）做 `hudViewProj` 投影填充；名牌取 `dialogues.speakerKey`。
- **A7 俯仰下限放宽**：`camPitch_` 下限 `-0.20 → -0.75 rad`（约 43°）。**偏离方案说明**：方案建议 -0.50，但按实际施法原点（`castOrigin` 前移 0.45m、地面 z=1.5、铃盒 1.3m）计算，站在铃南 3m 时 -0.50 弹道在盒底下方，-0.75 可在 3m 命中；自检用真实 `scene_wind_outpost.glb` 锚点断言 -0.75 命中 `S4_bell_01` 发出 `ring`、旧 -0.20 未命中。相机室外高度图采样 / 室内 raycast 避障沿用既有逻辑。
- **B3 受击警觉**：`ActorRuntime` 每个 actor 记录 `hitAlertTime=2.0s`（applyHit/applyNeutralHit 置位、tick 递减、重生清零），新增 `hitAlerted()`；`AiRuntime` 受击 2s 内强制 `canDetect=true` 且 leash ×1.5；自检 9m（>8m 探测）命中后进入 Chase（用无元素物理命中避免风硬直打断 FSM）。
- **B5 接触伤害**：`kContactExtraRadius 0.5 → 0.2`；`enemies.json` Knight / 三队长 `contactDamageHalf 2→1`（0.5 心）、Millstone/Sludge/AshGuard `2→0`；自检 radius+0.3 不触发、近身触发 1 半心、逐敌人配置正确。
- **C1 程序化主角动画**：`SkinnedInstance` 新增 `animOffset/animScale/animPitch/animRoll/animPivotZ`（默认单位变换；`scene.cpp` 仅在非单位时叠加，`--selftest` 23 图不变）；`player.h/.cpp` 新增纯逻辑 `computePlayerPoseDelta`（翻滚绕前向 360°+压低 0.25m、跳跃拉伸 1.08、落地压缩 0.9、受击后仰、死亡 0.8s 倒地、蓄力/通道轻倾）；会话在角色渲染处写入姿态，并在施法/手势期间让角色面向相机瞄准方向；落地时置 0.12s 压缩。
- **C2 移动加减速 + 朝向角速度**：`PlayerConfig` 新增 `accel=50 / decel=60 / airAccel=20 / turnRateDeg=720`（`accel<=0` 回退旧瞬时行为）；`player.cpp` 水平移动改为速度逼近（地面/空中/停止用不同加速度），朝向改为最短角插值；`PlayerState.speed` 取实际速度。既有坡面贴地测试设 `accel=0` 保持原 20 帧位移可比；自检 0→90% 速度 0.12s、停止 0.10s、单帧转角 ≤720°/s 且不瞬转。
- **C3 基础魔法按下即发**：`processMagicGesture` 改为按下（Idle、冷却结束）立即 `tryBasicCast`（1 帧内生成弹体）；按住 ≥0.25s 且有宝珠进入 Charging（`chargeTime` 延续按住时长，满蓄仍 1.2s），松开未满取消、不补发；无宝珠按住不蓄力、释放不补发。同步改写既有 5 条 P1 手势断言为新语义并新增「按下 1 帧内生成弹体」断言。
- **C4 数字键直接切换元素 / 轮盘 Tab 开关**：新增 `elementFromHotkeySlot()`；会话正常 gameplay 下 1/2/3 立即 `selectElement`（不冻结世界，对话/轮盘分支优先消费）；`WheelRuntime::Input` 新增 `toggleClose`，松开 Tab 不再取消、再按 Tab 关闭；HUD 轮盘/暂停/底部提示文案同步。
- **改了哪些路径**：`代码/ThreeTower/src/game/{hud.h,hud.cpp,texts.h,texts.cpp,actor.h,actor.cpp,ai.cpp,combat.h,combat.cpp,player.h,player.cpp,scene?}`（scene 在 `代码/ThreeTower/src/{scene.h,scene.cpp}`）、`代码/ThreeTower/src/game/{session.h,session.cpp,selftest.cpp}`、`资源/玩法数据/{texts.json,enemies.json}`、`docs/CHANGELOG.md`、`docs/项目现状.md`。
- **验证**：MinGW g++ 构建通过；`ThreeTower.exe --game-selftest` **242 PASS / 0 failure(s)**（233 → 242，新增 9 条 + 改写 C3 手势断言）；`ThreeTower.exe --selftest selftest_shots` 23 张截图 / 109 项 / `0 failure(s)`。
- **已知验证边界**：C1 姿态与 A3/A4/A6 视觉、A5 提示节奏仅做了纯逻辑/投影/数据断言，尚未由人工实机观感确认；A7 采用 -0.75 rad（偏离方案 -0.50，理由见上）。

## 2026-12-23 · fix: 可玩性阶段 1 审查修复（A1 门口触发解析自检 / B1 预警圈半径 / B2 真实 COL 墙与跃砸撞墙回归）

- **A1 集成自检**：新增 `resolveOutdoorDoorTrigger()`（`world.h/.cpp`，纯逻辑：跳过 disarmDoorId、水平 ≤ radius 且 |dz| ≤ 3.5、门控通过记 `door` / 未通过记 `lockedDoor`），`session.cpp::handleWorldTriggers` 改为统一调用该函数；自检用真实外景门锚点验证 3 扇门控 / 3 扇无门控 / disarm / 离开触发圈 / grantOrb 写档后重新读档持珠可触发。
- **B1 预警圈**：红环半径改为 `attackRange + 0.35`，与 `meleeHitTest` 的 extraRange 一致（圈 = 危险区）。
- **B2/B4 自检加强**：绕墙测试改用真实 `CollisionWorld::segmentHit`（与 session `makeAiQuery` 同款查询），断言 4s 内到达 `attackRange + 0.35` 且距离变差 tick < 60；新增 Sludge 二阶段跃砸撞墙回归：不产生 `LeapSplash`、无位移、玩家满血。
- **改了哪些路径**：`代码/ThreeTower/src/game/{world.h,world.cpp,session.cpp,selftest.cpp}`、`docs/CHANGELOG.md`、`docs/项目现状.md`。
- **验证**：MinGW 构建通过；`--game-selftest` **233 PASS / 0 failure(s)**（232 → 233）；`--selftest selftest_shots` 23 张截图 / 0 failure(s)。

## 2026-12-23 · feat: 可玩性阶段 1 — P0 阻断修复（A1 门控 / B1 近战判定 / B2 绕障 / A2 护盾反馈 / A3 准星，含 B4）

- **A1 建筑门宝珠门控**：`scenes.json` 的 `door_windmill / door_watermill / door_beacon` 增加 `requiresOrb`（wind/water/fire），三座堡垒门不设门控；`world.h/.cpp` 新增 `DoorDef::requiresOrb`、`doorOrbGateOpen()` 与非法值拒绝；`session.cpp::handleWorldTriggers` 未持对应宝珠时不传送并每 2s 提示 `toast.seal_locked_*`，室内以无宝珠状态进入守护者场景时开场提示 `toast.need_orb_*`；`texts.json` 新增 6 条文本。自检断言数据/纯逻辑/文本/会话状态（无宝珠三建筑门关闭、风宝珠仅开风车、全宝珠全开）与非法 `requiresOrb` 拒绝。
- **B1 杂兵近战距离 + 扇形判定**：`AiAttackEvent` 增加 `range / arcDeg / facing`；`ai.h/.cpp` 新增公共 `meleeHitTest()`（水平距离 ≤ range+extra、扇形 arcDeg、高度差 < 1.8m），会话消费 AI 攻击事件时按当前玩家位置判定，Boss 近战改为同一实现；预警红环半径改为 `attackRange`（圈 = 危险区）；`enemies.json` Knight/Shade 增加 `attackArcDeg=120`。自检断言圈外/弧外/高度差落空、事件字段、翻滚无敌帧仍免疫。
- **B2/B4 遇障碍滑动+绕行、无地面拒绝、Boss 冲刺撞墙硬直**：`ai.h/.cpp` 新增 `slideMoveToward()`：直接朝目标走 → 被挡时先完整试探绕行侧扇形 ±30°..±150°、再试探反侧 → 持续被挡 >0.3s 进入 1.2s 绕行（按 actor seed 稳定选边）；非飞行单位 `ground` 无结果视为阻挡；AI `moveToward`、Boss 队长/守护者逼近与冲刺全部接入；Boss 冲刺撞墙改为 0.6s 硬直且不再在墙边结算落点 AoE；`enemies.json` Shade `flying=true`，`EnemyAiDef` 增加 `flying / attackArcDeg` 解析与校验。自检：AI 隔墙 6s 内绕行到攻击距离；非飞行单位被无地面挡住、飞行单位通过；Boss 冲刺撞墙无位移无伤害且 6s 内不重复冲刺。
- **A2 护盾期命中反馈**：`EnemyHitEvent` 增加 `gated`（伤害门完全拦截标记）；`session.cpp` 对 gated 命中显示「护盾」飘字 + 盾面火花 + 低沉音效（0.35s 节流），不播命中音效/受击闪白。自检：伤害门 0 时事件 gated 且 0 伤害、血量不变；关闭伤害门后同一发命中不再 gated 且有伤害。
- **A3 屏幕准星**：`hud.h` 新增 `CrosshairState` 与 `computeCrosshair()`，`HudSnapshot` 增加 `showCrosshair`；`drawHud` 在屏幕中心绘制元素色圆点 + 四向刻度，蓄力外扩进度环、冷却暗环、通道双环；暂停/渐黑/叙事/对话/轮盘/标题隐藏。自检：三元素颜色不同、冷却比例、蓄力进度、通道状态、暂停/渐黑隐藏。
- **改了哪些路径**：`代码/ThreeTower/src/game/{world.h,world.cpp,ai.h,ai.cpp,boss.h,boss.cpp,combat.h,combat.cpp,combat_data.h,combat_data.cpp,hud.h,hud.cpp,session.h,session.cpp,selftest.cpp}`、`资源/玩法数据/{scenes.json,texts.json,enemies.json}`、`docs/CHANGELOG.md`、`docs/项目现状.md`。
- **验证**：MinGW g++ 构建通过；`ThreeTower.exe --game-selftest` **232 PASS / 0 failure(s)**（227 → 232，新增 5 条）；`ThreeTower.exe --selftest selftest_shots` 23 张截图 / 109 项 / `0 failure(s)`。既有 227 项断言全部保持通过。
- **备注**：B4（敌人不进入无地面区域 / Shade 飞行）原属阶段 2，因与 B2 共用 `slideMoveToward()` 一并实现并验证。

## 2026-12-23 · fix: 可玩性阶段 0 审查修复（BFS 边碰撞 / 严格步进 / 指标真实化）

- **审查修复（阶段 0 独立审查 warning）**：
  - **BFS 边碰撞**：外景 `COL_*` 网格预计算 XY 包围盒（扩展 1.5m），对靠近建筑/堡垒的每条 1m 栅格边按 0.5m 分段做胶囊 r0.6 推离检查，避免窄碰撞几何落在格点之间被漏检；全图路径仍保持 299×299 栅格（300m 范围两侧各留 1m 边距，修正文档 300×300 口径）。
  - **严格步进复核**：真实 `PlayerController` 沿 BFS 回溯路径行走时不再跳过航点；BFS 目标改为门外落点 `anchor + returnOffset`（已验证在触发圈外且不嵌入碰撞），到达后再沿正门方向走进触发圈；到门时要求 `grounded`（不允许借下落判定到达）。
  - **可玩性指标真实化**：`deaths` 由三段模拟中实际观察到的玩家死亡累计；移除硬编码 `firstBuilding`，改为 `targetDoor=gate_windwatch`（脚本目标）；`--playtrace` 打印入口说明，注释与行为一致（与 `--game-selftest` 同入口并输出 `[metrics]` 行）。
  - **验证口径诚实化**：风线脚本为 headless 组件级基线（真实 `InputState` + `PlayerController` + `CombatRuntime`/`AiRuntime`/`BossRuntime`/`PuzzleRuntime`），不经过 GL 场景切换与 `GameSession` 的门口/交互半径判定；文档明确标注该边界，真实端到端集成测试留待后续阶段（A1 门控会新增纯逻辑门判定自检）。
- **改了哪些路径**：`代码/ThreeTower/src/game/selftest.cpp`、`代码/ThreeTower/src/main.cpp`、`docs/CHANGELOG.md`、`docs/项目现状.md`。
- **验证**：MinGW 构建通过；`ThreeTower.exe --game-selftest` **227 PASS / 0 failure(s)**；BFS 路径长度：风车 52m / 水车 41m / 烽火塔 198m / 风语哨垒 140m / 潮闸堡 150m / 余烬岗 114m；6 条真实步进全部到达；风线脚本 0 死亡。

## 2026-12-23 · test: 可玩性阶段 0 — 地形可达性 BFS 与风线全流程脚本基线（E1/E2）

- **做了什么**：执行 `docs/可玩性审查与修复方案.md` 阶段 0，建立“可通关 + 可玩性指标”验证基线。
  - **E1 地形可达性 BFS**（`selftest.cpp`）：1m 栅格（299×299，300m 范围两侧各留 1m 边距）、保守坡度 38°（按 0.1m 实际步长采样局部坡度，与 `PlayerController` 的 42° 上限同口径）、胶囊 r0.6 推离外景 `COL_*`；从村庄 BFS/Dijkstra 到 6 个门/闸门锚点，输出路径长度（风车 52m / 水车 39m / 烽火塔 195m / 风语哨垒 139m / 潮闸堡 147m / 余烬岗 114m），断言全部可达。
  - **真实步进复核**：用真实 `PlayerController`（室外地形 + `CollisionWorld`）沿 BFS 路径从村庄步行到 6 个门锚点，全部进入触发半径；确认在 42° 坡度限制下三条山顶堡垒线可通行，**无需放宽 `maxSlopeDeg`**。
  - **风线组件级全流程脚本 Agent（headless）**：真实 `InputState` + `PlayerController` + `CombatRuntime` + `AiRuntime` + `BossRuntime` + `PuzzleRuntime` 驱动：村庄步行 23.2s 到风语哨垒门 → S4 4 杂兵（右键轻按基础风弹 + 风筝走位，10.6s，0 受伤）→ 风铃门（基础风依次命中 3 铃，`PuzzleRuntime` 解开 `S4_bell_gate`）→ 队长信使长（风弹 + 风筝 9m，21.2s 击败 `boss:S4_captain`）→ `S4_orb_wind` 取风之宝珠 → S1 风轮 / 升降台 / 木箱 / 核心门（真实风弹推进进度谜题 + 真实交互，`S1:core_open`）→ 老磨盘（真实长按蓄力强化风通道破 3 根须 → 输出窗口 → 二轮 → 狂怒补刀，77.8s 击败 `boss:S1_millstone`，`clean[0]`）；全程 0 死亡。
  - **可玩性指标**：自检尾部输出 `[metrics] wind-line flow: ...` 可读指标行；`main.cpp` 新增 `--playtrace` 开关（与 `--game-selftest` 同入口，便于后续回归对比）。
- **改了哪些路径**：`代码/ThreeTower/src/game/selftest.cpp`、`代码/ThreeTower/src/main.cpp`、`docs/CHANGELOG.md`、`docs/项目现状.md`。
- **验证**：MinGW g++ 构建通过；`ThreeTower.exe --game-selftest` **227 PASS / 0 failure(s)**（新增 3 条：BFS 可达 / 真实步进 6 门 / 风线全流程）；`--playtrace` 同入口输出指标行。既有 224 项断言全部保持通过。
- **发现（供阶段 3 参考）**：风线老磨盘脚本战耗时 77.8s（破根须每根 6.7s × 3 + 窗口 10s 仅够 1 次通道 + 二轮重复 + 狂怒补刀），印证方案 B6/B7；杂兵战与队长战风筝无伤，印证 B3（受击警觉缺失）与 B5（接触伤害半径）在远距离下不触发。

## 2026-12-23 · docs: 新增可玩性审查与修复方案（只读审查，未改代码）

- **做了什么**：对当前 HEAD `27f34ec` 做只读可玩性审查，新增 `docs/可玩性审查与修复方案.md`：一句话诊断、审查方法与证据边界、**34 项问题总表与详情**（P0×4 / P1×20 / P2×10，每条标注证据等级 A/B/C 与 `文件:行号`）、分阶段修复路线图（阶段 0–4 + 1 天最小补丁包）、数值调整建议表、自动化验证方案（新增自检断言清单 / 键鼠试玩脚本 / 人工验收清单）、待实机确认清单、证据索引与实施须知。
- **改了哪些路径**：`docs/可玩性审查与修复方案.md`（新增）、`docs/README.md`（登记）、`docs/CHANGELOG.md`（本条）、`docs/项目现状.md`（§5 追加一行指向）。**未修改任何代码 / 数据 / 资产**，未构建、未运行 exe。
- **核心结论**：技术完成度约 90%、可玩性约 40%。P0 四项：① 建筑门无宝珠门控（新手会先闯进风车、打到打不动的守护者）；② 杂兵近战前摇结束必中（无距离 / 扇形判定）；③ 敌人与 Boss 遇障碍永久卡死；④ 从未有人完整通关，且"村庄 → 三座山顶堡垒"在 42° 坡度限制下的可达性从未被验证。
- **验证方式**：文档级（markdownlint clean）；代码结论均在附录 A 汇总 `文件:行号`，数值类结论标注"需实机复核"。本次未改动代码，`--selftest`（23 图 / 109 项）与 `--game-selftest`（224 项）计数不变。

## 2026-12-22 · fix: P6 审查修复与 P7 集成验收（双向构建 / 自检 / 性能 / 文档校准）

- **P6 审查修复**：`aimRayHitsReactionTarget` 增加 `projectileRadius` —— 敌人首命中判定改用实际弹体碰撞半径 `def->radius + p.radius`（新增擦边敌人回归到 P4 自检）；P6 自检补充物理死亡（`physical=true`）中性色断言；`effectiveFovDeg` 注明当前产品 FOV 基准固定 45°（无用户 FOV 设置项，天花/归零即回基准；Bloom 返回用户当前 slider 值）。
- **VFX 扩展自检（P6）**：新增 2 项（`--game-selftest` 222 → **224 项**）：敌人死亡元素爆散/双环/20s 焦痕上限 16 与到期/燃烧与水湿环境粒子/破盾碎片/物理死亡中性色；反应 FOV +3°/Bloom ×1.5 峰值→平滑回落精确回到 45°/1.0、冷却期忽略叠加、冷却后强度覆盖、重生零残留。
- **P7 集成 / 兼容验证**：
  - MSVC Visual Studio 2026 `ThreeTower.slnx` `Release|x64` 完整构建通过（`wheel/ignitable/vfx_textures` 等新源均已登记 `.vcxproj`）。
  - MinGW-w64 g++ 16.1 `x64/build_gcc.ps1`（glob 收集 `src/*.cpp`、`src/game/*.cpp`）完整构建通过。
  - MSVC 与 MinGW 构建的 `--game-selftest` 均 **224 PASS / `0 failure(s)`**；`--selftest` 均 **23 张截图 / 109 PASS / `0 failure(s)`**；与升级前基线逐像素对比 22/23 完全一致，仅 `view_ui.png` 因动态 FPS 文本 meanAbs=0.0093。
  - 性能（当前机器 / 1280×720 / 当前画质，`--fpslog`）：室外村庄稳态 **165.0–165.1 FPS / 6.06 ms**（maxMs ≤8.13ms）；S4 风语哨垒室内稳态 **165.0 FPS / 6.06 ms**（maxMs ≤6.80ms）；与升级前基线一致，无持续卡顿。
  - 真实窗口键鼠/截图验证（临时存档、未触碰 `saves/save.json`）：标题主菜单（新游戏/继续禁用与可用）、开场 3 句字幕与跳过、继续恢复、村庄村长对话（1/2 选择 + reply + E 关闭）、H 提示开关、Tab 元素轮盘（四槽/数字/高亮/宝珠与冷却状态/3 切火/松开取消）、右键轻按基础弹、按住蓄满蓄力条与双层法阵+手前 glyph、松开进入通道光束、近战连击不崩、无 GL 错误日志。
  - 文档：`docs/项目现状.md`、`docs/玩法开发说明.md`、`代码/ThreeTower/README.md`、`docs/CHANGELOG.md` 同步 P1–P7 状态、控件新语义、224/227 自检计数与验证边界。
- **已知验证边界（诚实记录）**：未由人工完成 M5/M6 全流程实机通关走图、未在实机窗口用真实输入驱动敌人进入 S4 `S4_barrel_01` 2.5m 燃烧区；上述由 headless 自动化与真实窗口局部验证覆盖。工作区存在非本任务未跟踪文档 `.trae/documents/试玩测试与问题汇总计划.md`（未修改、未提交）。未修改任何 `export/*.glb`、`ThreeTowers.blend` 或 `scripts/*.py`。

## 2026-12-22 · feat: P6 扩展 VFX（死亡/状态/破盾碎片 + 反应 FOV/Bloom 瞬态，含 P3/P4/P5 审查修复）

- **死亡表现**：`VfxSystem::enemyDeath` —— 元素色粒子爆散（18+8，物理击杀中性色）+ 外扩环 + 内收环 + 元素补充粒子 + 轻闪光 + 约 20s 渐淡贴地焦痕（`scorchMark` 独立 `SmokeRing` 贴花，上限 16 回收最旧、寿命到期清除，不计入 900 粒子上限）；会话 `EnemyHitEvent.died` 改调 `enemyDeath`，保持击破飘字/顿帧/震屏/音效。
- **状态表现**：`VfxSystem::statusAmbient(kind,pos,dt)`：kind 0 燃烧 = 上浮小火苗（~9/s）+ 红色脉冲光（~2.5/s）；kind 1 水湿 = 蓝色水滴下落（~6/s）+ 高光星点（~1.8/s）。会话新增 `updateStatusPresentation(dt)` 每帧按 Actor 状态在头顶/身中发射（世界空间 VFX，不改材质/GLB），状态消失即停止；`clear()` 干净清理。
- **守护者破盾碎片**：`VfxSystem::shieldFragments`（Star/Slash 元素色碎片 + 内收环）；接入 `BossEvent::RootBroken`（磨盘/泥沼怪/灰烬守卫共用）。
- **反应 FOV / Bloom 瞬态通道**：`GameSession` 新增 `reactionPunchTimer_/Strength_/Cooldown_`，固定步长推进（暂停/轮盘/叙事/对话等冻结不衰减）；`triggerReactionPunch` 由元素连携（蒸发/扩散）、基础弹体元素反应与守护者破盾触发，0.12s 冷却防刷屏；包络 `smoothstep(remaining/duration)` 从峰值平滑归零。`effectiveFovDeg() = 45 + 3° * envelope`；`bloomIntensityScale() = 1 + 0.5 * envelope`（峰值 ×1.5）。`hudViewProj` 与 `main.cpp` 相机 `makeFrameState(view,...,fov)` 使用同一有效 FOV；`post.bloomIntensity = view.bloomIntensity * scale` 每帧重新乘用户当前值，结束后精确回到用户设置；重生/切场景 `resetCombatFeedbackState` 清零。
- **审查修复（P3/P4/P5）**：
  - P3：`scenes.json` ignitables `position` 字段改为必填（缺失拒绝）；新增 Ember 水熄、单次大 dt 跨多状态、重新 loadScene 清空、IgnitableData 失败保留旧值自检。
  - P4：风系追踪候选仅当燃烧点存在未燃 `spreadTo` 邻点（邻点全燃不锁定）；`aimRayHitsReactionTarget` 比较世界/地形/敌人/可燃点最近命中，仅 ReactionTarget 实际首命中才抑制追踪；新增墙后/敌人先于目标/邻点全燃回归；180° 锥与正反向退化已在前提交修复。
  - P5：修复 layer 2 符号环负角度扇区丢失（改用归一化角度差）并增加上下半圆符号覆盖断言；Ribbon 增加起止颜色 `colorEnd` 纵向渐变并用于弹体拖尾/近战弧光；预算断言改为由共享上限常量与真实 buildFrame 满上限输出计算（`kVfxRibbonMaxVerts`）；暂停时 `simTime_` 不再推进（锁定 glyph 等程序化 VFX 冻结）。
- **自检**：`--game-selftest` 222 → **224 项**（新增 2 项：与 P3/P4/P5 回归断言合并执行；P6 两项：死亡爆散双环+20s 焦痕上限/到期+燃烧/水湿环境粒子+破盾碎片；反应 FOV+3°/Bloom×1.5 峰值→平滑回落精确回到 45°/1.0、冷却/强度覆盖/重生零残留）。`--selftest` 23 图 / 109 项不变。
- **验证**：MSVC `Release|x64` 构建通过；`--game-selftest` 224 PASS / `0 failure(s)`；`--selftest` 23 张 / 109 PASS / `0 failure(s)`。

## 2026-12-22 · feat: P5 VFX 核心（法阵 glyph / Ribbon / 施法-弹体-命中编排，含 P4 审查修复）

- **CPU 法阵纹理**：新增 `src/game/vfx_textures.h/.cpp`（登记 vcxproj）：`generateGlyphTextures` 确定性生成 4 层 512×512 RGBA8 纯几何符文（0 符文环 / 1 六芒星多边形 / 2 符号环 / 3 核心星芒；无字体/GLB，约 1px 抗锯齿边）；自检校验尺寸、确定性、逐层覆盖率与非零半透明、四层哈希互异。
- **渲染（`scene.h/.cpp`, `main.cpp`）**：`SceneRenderer::loadGlyphTextures` 上传独立 `GL_TEXTURE_2D_ARRAY`(512×512×4, mipmap + linear/clamp)，GL 错误检查并失败清理；`shutdown()` 释放；`--selftest`/查看器不调用，旧 20×256 VFX 数组与 23 张截图不变；`FrameState` 新增 `vfxGlyphs` / `vfxRibbons`；`drawGlyphPass`（平面/公告板四边形，4 层）与 `drawRibbonPass`（面向相机折线，外层+核心高光，taper）复用 VFX 着色器与缓冲；游戏模式启动加载 glyph 数组。
- **VfxSystem**：新增 `VfxGlyph` / `VfxRibbon` 数据、`glyph()`（上限 16 回收最旧、spin/寿命淡出）、`ribbon()`（点上限 24 等距重采样、活跃上限 32 回收最旧；宽度 taper / 双色层）、`projectileRibbon()`（三系弹体方向拖尾 Ribbon）、`glint()`；`buildFrame(sprites, beams, glyphs, ribbons)` 四参重载（保留旧两参兼容），最坏顶点预算 32×23段×2层×6=8832。
- **施法与近战编排（`session.cpp`）**：
  - 蓄力：脚下双层法阵（RuneRing + GlyphRing，随 charge 进度展开/旋转）+ 手前公告板星芒；起手 glyph 闪 + glint + 音效。
  - 基础释放：手前法阵闪 + glint + muzzle + 弹体方向 Ribbon（固定 tick 内逐弹体发射）；追踪锁定：目标位置脉动小星芒 glyph（glint 锁定指示）。
  - 强化通道起手：手前星环/符文 glyph 闪 + 原通道光束/末端火花。
  - 命中：`projectileImpact` 增加内环快环 + 爆点 glyph（外层元素环/粒子/闪光保留）→ 双环/粒子/flash。
  - LMB 近战弧光：`meleeSlash` 改用 Ribbon（弧线 9/12 点，外层冷白/金 + 核心高光，第三段更宽更亮），保留火花/终结环/顿帧。
- **P4 审查修复**：`aimRayHitsReactionTarget` 现在与 worldSweep/terrainSweep 比较最近命中距离，仅当 ReactionTarget 是射线实际首个命中才抑制追踪（被墙/地形遮挡不再误关追踪；新增自检）；180° 锥角使用 `cos= -1`（不再把 179.99° 放宽为全球）；正后方反向目标转向使用稳定正交轴退化处理。P4 自检仍 6 项全过。
- **自检**：`--game-selftest` 217 → **222 项**（新增 5 项：glyph 4×512² 确定性/覆盖率/互异；glyph 上限/旋转/淡出/到期/字段；Ribbon 24 点上限/32 活跃上限/淡出/到期；近战弧 Ribbon/弹体 Ribbon/命中双环+glyph/glint/clear；Ribbon 顶点预算上界）。`--selftest` 23 图 / 109 项不变。
- **验证**：MSVC `Release|x64` 构建通过；`--game-selftest` 222 PASS / `0 failure(s)`；`--selftest` 23 张 / 109 PASS / `0 failure(s)`；真实窗口截图验证蓄力双层法阵 + 手前星芒、通道起手 glyph、基础弹释放（无 GL 错误日志）。

## 2026-12-22 · feat: P4 基础弹体自动追踪

- **数据**：`spells.json` 三系 `basic` 新增必填 `homing=true`、`homingTurnRadPerSec=6.0`、`homingConeDeg=60.0`；`SpellCastDef` 增加对应字段，`MagicData::parseCast` 校验 `homing` 布尔、`turn ∈ (0,60]`、`cone ∈ (0,180]`（`homing=false` 合法；缺失/坏值拒绝）。
- **追踪逻辑（`combat.h/.cpp`）**：`Projectile` 记录 `homing`、稳定目标 `homingKind`（1 敌人 / 2 可燃点）与 `homingId`、`homingTurnRadPerSec`、`homingLastPos`（不存裸指针）。`spawnBasicProjectile` 在发射时锁定目标：
  - 手动优先：原始瞄准射线经 AABB 直接命中任一 `ReactionTarget` 时不启动追踪（不抢走谜题手瞄）。
  - 候选：存活非休眠非无敌敌人 + 当前元素有有效动作的可燃点（火=未燃/余烬/焦痕、水=燃烧/余烬、风=燃烧且 `spreadTo` 非空）；排除普通 `ReactionTarget`。
  - 过滤：距离 ≤ `range + radius`、初始方向 `±homingConeDeg` 锥内、`channelPathClear` 世界/地形无遮挡。
  - 评分：`s = c - d / (range * 4)`，`c` 为归一化方向点积；同分按稳定 key（`actor:`/`ignitable:` + id）字典序，确定性。
- **推进**：`updateProjectiles` 每 tick 以最大角速度 `homingTurnRadPerSec * dt` 将 `p.dir` 转向目标（Rodrigues），速度大小 / `traveled` 增量 / `maxRange` 不变，转向后仍走原有 swept 碰撞（世界/地形/敌人/反应目标/可燃点最近命中）。目标失效（死亡/休眠/无敌/熄灭/卸载）时仅 `homing=false` 保留最后方向直飞，不重选目标、不穿墙。新增 `debugCastBasicWithQuery` 供 LOS 自检。
- **自检**：`--game-selftest` 211 → **217 项**（新增 6 项：配置默认值/坏 cone/坏 turn/缺失 homing 拒绝/homing=false；评分排序+tie-break+锥/射程/无敌休眠/LOS 过滤；可燃点按元素动作筛选与失效直飞；手瞄 ReactionTarget 优先与偏离射线允许追踪；转向角速度上限/速度射程不变/收敛命中/目标死亡直飞不重选；homing=false 直线）。`--selftest` 23 图 / 109 项不变。
- **验证**：MSVC `Release|x64` 构建通过；`--game-selftest` 217 PASS / `0 failure(s)`；`--selftest` 23 张 / 109 PASS / `0 failure(s)`。

## 2026-12-22 · feat: P3 环境可燃点数据、瞬时状态机与燃烧区

- **场景数据**：`scenes.json` 新增 `ignitables`：户外 5 点（风车木桶 `outdoor_windmill_barrel` → 木车 `outdoor_windmill_cart` 的 `spreadTo` 链、水车麻袋 `outdoor_watermill_sacks`（hay）、烽火塔木料堆 `outdoor_beacon_woodpile`、余烬岗木料堆 `outdoor_emberhold_woodpile`；坐标由 `windmill/watermill/beacon_tower/emberhold.glb` 网格包围盒 + terrain 高度核对，z 与地形一致）；S4 `scene_wind_outpost` 新增木桶/木箱点 `S4_barrel_01`（-13.0,29.5,0）→ `S4_crate_01`（-14.2,29.8,0），取自 `PROP_WindOutpost_Barrel_01`/`PROP_Crate_01` 实际网格位置，靠近 S4_knight_01 巡逻点（约 4.6m）且避开日记交互与风铃 ReactionTarget。`world.h/.cpp` 解析 `IgnitableDef` 并校验：场景内唯一 ID、有限坐标、radius ∈ (0,20]、type ∈ tree/wood/hay、spreadTo 引用同场景已定义 ID 且无自引用、outdoor ±149m 且 z ∈ [-8,84]、indoor 局部 ±200m。
- **全局规则**：新增 `资源/玩法数据/ignitables.json`（`burningSeconds=8`、`emberSeconds=4`、`scorchFadeSeconds=20`、`burnZoneRadius=2.5`、`burnZoneRefreshSeconds=1.0`、`burnStatus=burn`）；`IgnitableData` 事务式加载校验正值、刷新间隔 ≤ 燃烧时长、burnStatus 引用 reactions.json 且 damagePerSecond>0。
- **纯逻辑运行时**：新增 `src/game/ignitable.h/.cpp`（`IgnitableRuntime`，已登记 vcxproj）：`Unlit→Burning→Ember→Scorched→Unlit` 瞬时状态机；火命中（含重燃/仅刷新时长）、水命中 Burning/Ember→Scorched+Doused 蒸汽、风命中 Burning 只点燃该点 `spreadTo` 邻点（单跳、已燃不重复、环安全）；`tick` 按数据化刷新间隔对 `burnZoneRadius` 内敌人施加现有 `burn` 状态（跳过 dormant/invulnerable，不涉及玩家），DoT 继续走 ActorRuntime 与 Boss 伤害门；`resetStates` 清空（不写存档）。
- **战斗集成（`combat.h/.cpp`）**：`loadScene` 接收 ignitables 与 `IgnitableData*`（默认参数兼容旧调用）；基础弹体 swept sphere 把可燃点球体与世界/地形/敌人/反应目标共同比较最近命中（kind 5，命中即终止并触发元素效果）；强化通道在每次有效 tick 对锥内可燃点逐个 LOS 结算（保留多目标、不做最近独占）；`tick` 末尾推进可燃点计时与燃烧区；`resetAfterRespawn`/`loadScene` 清空状态；`drainIgnitableEvents()` 输出独立 `IgnitableEvent`（不进入 PuzzleRuntime / ReactionEvent / SaveData）。
- **会话表现**：`init` 加载 `ignitables.json`，`syncCombatScene` 传入 `SceneDef::ignitables`；`handleIgnitableEvents` 生成点燃爆燃/扩散火线/水浇蒸汽/余烬烟/焦痕烟与音效 toast；`updateIgnitablePresentation` 每帧按状态发射火焰/火星/烟（Burning/Ember/Scorched）；`applyFrameState` 在锚点/火盆灯之后仅用剩余槽位添加燃烧点光（上限 16 保持，锚点灯优先，满槽时粒子仍显示）。
- **自检**：`--game-selftest` 204 → **211 项**（新增 7 项：ignitables.json 默认值/坏值拒绝；场景覆盖+坐标+负向引用/ID/type/radius/越界拒绝；状态机完整生命周期/水熄灭/风单跳/重燃/环安全；基础弹体最近命中 5 种竞争与终止；通道多目标逐目标 LOS；燃烧区敌伤/玩家免疫/伤害门/离场到期/重生清空；存档 schema 无点燃字段）。`--selftest` 23 图 / 109 项不变。
- **验证**：MSVC `Release|x64` 构建通过；`--game-selftest` 211 PASS / `0 failure(s)`；`--selftest` 23 张 / 109 PASS / `0 failure(s)`。

## 2026-12-22 · feat: P2 Tab 元素轮盘与模态时停（含 P1 审查修复）

- **轮盘逻辑**：新增 `src/game/wheel.h/.cpp`（`WheelRuntime` + `canOpenWheel`）：仅 `alive && !paused && !fade && !cinematic && !diary && !dialogue && !title && !story && CastPhase::Idle && !gesturePending` 可打开；`1/2/3` 选风/水/火并立即提交关闭，`4`/Esc/松开 Tab（未选择）取消且不改元素，选择优先于同帧松开；关闭态无操作。`ThreeTower.vcxproj` 登记新源码。
- **会话接入（`session.h/.cpp`）**：Tab `pressed` 打开（UI 开启音效）；打开期间早返回：不推进固定步（Combat/AI/Boss/Puzzle/部件补间/角色与敌人动画/击退/VFX/飘字/顿帧/震屏/游戏时钟 `simTime_`）、不处理鼠标 delta 与滚轮、不派发 WASD/跳跃/翻滚/交互/LMB/RMB/F2/F3，仅轮盘控制键生效并每帧清边沿；提交时 `CombatRuntime::selectElement` 切换元素（仅存活且 Idle 生效）；关闭帧消费全部边沿并返回，不补发攻击/施法。Esc 在轮盘打开时只关闭轮盘、下一次才暂停；标题/开场/对话/日记等模态分支先于轮盘；切场景/重生/新游戏重置 `wheel_`。暂停进入时立即 `cancelPendingGesture`（P1 审查修复，按住恢复也不补发）。`WheelOpenContext` 便于 headless 校验门控。
- **HUD（`hud.h/.cpp`）**：`HudSnapshot.wheelOpen`；打开时只绘制遮罩与居中轮盘面板（风/水/火/取消 4 槽、数字标 1–4、当前元素金环高亮、宝珠/冷却/可蓄力状态或「未得宝珠 · 仅基础」、取消槽「保持当前元素」、底部键位说明）；不提供鼠标 hover/click。删除元素图标下常驻 `1/2/3` 键标；底部操作提示更新为最终文案（`LMB 普攻 · RMB 元素魔法（轻按基础、按住蓄力）· 按住 Tab + 1–3 选元素 · E 交互 …`）；暂停菜单按键说明同步轮盘。
- **P1 审查修复**：`spells.json` 的 `controls.basic` 与各系 `basic.trigger` 改为 `RMB_tap_release`，`MagicData::parseCast` 校验合法词（旧的 `LMB` 被拒绝）；物理近战击杀改用中性 VFX（不再按当前元素播放弹体命中特效）；物理命中/格挡音效仅由 `MeleeSwingEvent` 每次挥击播放一次（消除每目标重复叠加）；自动转向到位后若在移动则 0.08s 平滑回移动朝向；`cancelPendingGesture` 补 `syncSnapshot`；移除 `MeleeSwingEvent` 未使用的 `dir/targetPos` 字段。
- **自检**：`--game-selftest` 200 → **204 项**（新增 4 项：触发词元数据与旧 LMB 拒绝；轮盘状态机门控/提交/取消/优先级；会话级开场与对话禁用轮盘、1/2/3 提交元素、4/松开取消保持；P1 暂停取消 pending/Charging 手势且按住恢复/松开均不发射）。`--selftest` 23 图 / 109 项不变。
- **验证**：MSVC `Release|x64` 构建通过；`--game-selftest` 204 PASS / `0 failure(s)`；`--selftest` 23 张 / 109 PASS / `0 failure(s)`；真实键鼠截图验证按住 Tab 轮盘显示（四槽/数字/状态/当前高亮）、轮盘中按 3 立即切换火元素并关闭、松开 Tab 取消。

## 2026-12-22 · feat: P1 输入重映射、RMB 手势与左键三段物理近战

- **输入重映射**：`input.h/.cpp` 移除 `Basic/Charge/Wind/Water/Fire` 常驻动作，改为 `Melee`(LMB) / `Magic`(RMB) / `Wheel`(Tab) / `WheelSlot1..4`(1–4，仅轮盘/对话模态使用) 共 15 个 Action；不再有常驻 1/2/3 元素切换（P2 轮盘接入）。会话对话选项改用 `WheelSlot1/2`。
- **右键手势**（`combat.h/.cpp`）：`Magic` 按下仅记录手势与当时元素不发射；释放时若未达 `chargeTime`/无宝珠/冷却允许则只发一次该元素基础弹体；按住达 `chargeTime` 且持有对应宝珠进入 `Charging`，松开进入现有 `Channeling`（走原冷却与通道数值，不新增 burst / 冷却池）；无宝珠长按不会进入 Charging；暂停（边沿被清）/死亡/切场景取消手势且不补发。
- **左键三段普攻**：`player.json` 新增 `melee` 块（`range=2.2`、`arcAngleDeg=120`、`comboWindow=0.45`、`baseDamageScaleVsFireBasic=0.333333`、`finisherMultiplier=1.6`、`finisherKnockbackMultiplier=1.5`、`hitStopSeconds=[0.06,0.06,0.09]`）；`CombatData` 必填并严格校验（含负向自检）。`CombatRuntime::tryMeleeSwing`：仅 `CastPhase::Idle` 响应，按住不连打、连续点击 1→2→3、第三段后/超时重置；扇形身前判定 + LOS/地形阻挡；对弧内最近有效敌人自动转向（`MeleeSwingEvent.yaw`，会话 0.10s 平滑转身）；无元素物理伤害（`ActorRuntime::applyNeutralHit`），不施加任何元素状态；Shade 一律计 `otherElementHits`；Knight 正面未破盾同样格挡物理；Boss 无敌/休眠/守护者伤害门生效；第三段伤害 ×1.6 并施加 `enemy.knockback × 1.5` 击退（`ActorRuntime::applyKnockback/tickKnockback`，会话在 AI/Boss 写位姿后推进）。
- **反馈**：`MeleeSwingEvent` 驱动 `VfxSystem::meleeSlash` 弧光/火花/终结环、命中顿帧（数据化三段秒数）与震屏/音效；`EnemyHitEvent` 新增 `physical/meleeStage`，会话用中性色飘字与音效；挥空仅轻量反馈、不产生伤害/击退。
- **自检**：`--game-selftest` 188 → **200 项**（新增 12 项：melee 数据校验与负向坏值拒绝；RMB tap 单发；阈值边界（72 帧触发 Charging、差帧只发基础）；有宝珠蓄满→通道、全程无基础弹体；无宝珠长按不蓄力、释放只发基础；暂停/死亡/切场景取消不补发；左键单次/按住不连发/1-2-3 连段与重置；弧内命中/背后超距排除/墙体阻挡/单段不重复/无状态；自动转向与无目标挥空；Knight 正面盾挡/背击/硬直后命中；Shade 仅计 other 两击消散；无敌/休眠/伤害门/第三段伤害与击退/通道不被打断）。`--selftest` 23 图 / 109 项不变。
- **验证**：MSVC `Release|x64` 构建通过；`--game-selftest` 200 PASS / `0 failure(s)`；`--selftest` 23 张 / 109 PASS / `0 failure(s)`；真实键鼠测试：S4 读档继续后左键连击不崩、右键轻按发基础弹、按住 1.5s 蓄满显示蓄力条、松开进入通道光束（截图记录）。

## 2026-12-22 · chore: 性能基线与 `--fpslog` 日志开关（升级前基线）

- `main.cpp` 新增可选 `--fpslog`：游戏模式每 2s stdout 输出 `[fps] avg=… avgMs=… maxMs=… frames=…`（仅调试/测性能，不影响玩法与既有开关）。
- 本机（Intel UHD / 1280×720 / 当前画质）升级前基线：外景村庄 `avg≈165 FPS / 6.06 ms`（稳态 maxMs 7.5ms 内，遇首帧加载 100ms）；S4 风语哨垒室内 `avg 151–165 FPS / 6.05–6.60 ms`（maxMs 8–15.6ms）。
- 验证：MSVC Release|x64 构建通过；`--game-selftest` 188 PASS / `0 failure(s)`；真实窗口运行 `--game --new --fpslog` 与室内存档读档日志。

## 2026-12-22 · fix: M6 独立审查问题修复（终章门槛 / 模态冻结 / 渐黑 HUD / 校验）

- 审查（只读 subagent）发现：终章仅按 `clean_[0..2]`（宝珠即置真）触发会早于室内守护者；日记中 Esc 会先开暂停菜单；对话/日记打开后同帧剩余固定步仍推进；渐黑期间新 HUD 元素叠在黑幕上；户外交互可同时带 anchor；自检未覆盖继续恢复/新游戏清理与户外 anchor 负向校验。
- `session.h/.cpp` + `enemies.json`：新增 `liberatedBuildingCount()`（`clean_[i]` 为真且该建筑对应守护者 `defeatFlag` 已写入；`Sludge` 补 `cleanBuilding: 1`），`updateEndingTrigger()` 与 `objectiveText()` 统一使用该完成条件；仅取得三宝珠但未击败守护者不再触发终章，目标显示「宝珠 3/3 · 建筑解放 0/3」，三守护者全部完成后才写 `m6:finale` 并播终章。
- `session.cpp`：日记纸张弹窗改为独立模态分支并优先于 Esc 暂停切换（E/Esc 只关闭日记，提前返回）；对话/日记在固定步内打开时立刻 `accumulator_ = 0` 退出本帧剩余步，并跳过本帧交互提示 / 世界触发 / Actor 动画 / 终章检查。
- `hud.cpp`：渐黑期间（`fadeAlpha > 0.02`）隐藏目标 / 交互提示 / 序列进度 / 对话 / 操作提示；`puzzle_data.cpp`：户外 `position` 交互拒绝同时出现非空 `anchor`。
- `selftest.cpp`：M6 断言强化（仍 188 项）：新游戏重置/继续恢复宝珠与目标进度、主菜单新游戏清理旧进度并写档、三宝珠不得提前触发终章、守护者 flag 齐全后只触发一次、户外交互带 anchor 负向校验拒绝。
- 验证：MSVC `Release|x64` 构建通过；`--game-selftest` 188 PASS / `0 failure(s)`；`--selftest` 23 张 / 109 PASS / `0 failure(s)`。

## 2026-12-22 · feat: M6 主菜单、开场/终章叙事、村庄对话与目标提示

- **主菜单（标题画面）**：`GameSession::init` 在无 `--new`/`--spawn` 时进入 `titleMenu_`，`drawHud` 绘制标题、副标题、新游戏 / 继续游戏（仅在启动时检测到有效存档时可点，否则置灰提示暂无存档）；`update` 在标题画面冻结世界、保持光标可见，处理按钮回调后切回捕获；新游戏重置 SaveData（清宝珠 / clean / 水位 / flags）、原子写档、重置战斗并开始开场叙事；继续关闭菜单恢复存档位置。`--new` / `--spawn` 保持原行为跳过主菜单。
- **开场 / 终章叙事**：`texts.json` 新增 `narratives`（`opening` 3 句、`ending` 2 句）与 `opening.1..3` / `ending.1..2`；`TextData` 解析校验 key 存在。`GameSession` 在 `--new` / 主菜单新游戏时进入开场字幕（黑边 + 逐句 2.8s，E / 空格 / Esc 跳过，世界冻结）；三座建筑 `clean[0..2]` 全为真时触发一次终章（写 `m6:finale` flag 并存档），结束后弹「终 · 三塔重新转动，旅途暂歇」toast。
- **村庄 NPC 对话**：`texts.json` 新增 `dialogues`（村长 / 磨坊主 / 水车匠 / 守塔人，每人 1..2 个选项与 reply，文本全在 strings）；`TextData` 校验选项数 1..2 与文本引用。`InteractionDef` / `puzzles.json` 新增 `dialogueKey` 与可选 `position`（户外数据化世界坐标，由 `PuzzleData` 校验 ±149m 边界且无锚点也可用）；新增 `M6_npc_*` 4 个户外交互点。`GameSession` 新增对话弹窗状态（世界冻结；1/2 选择显示 reply，E / Esc 关闭），`hud.cpp` 绘制说话人 / 正文 / 选项或 reply 面板。
- **HUD 目标与提示**：`HudSnapshot` 新增 `objective`（随宝珠 0..3 / 建筑解放 0..3 切换起点 / 解放 / 终章文案与进度）、`dialogue*`、`title*`、`storyMode`；左上角目标面板（暂停/对话/叙事时隐藏），F3 调试面板下移避让；`Action::Help` 绑定 H 切换底部操作提示（`controlsHintEnabled_`，暂停菜单按键说明同步）。11 个场景日记交互全部存在于 `puzzles.json` 并由对话/日记数据校验覆盖。
- **自检**：`--game-selftest` 184 → **188 项**（新增 4 项：对话 4 个 / 叙事 3+2 句 / 4 个户外 NPC 交互 / 11 条日记覆盖；无存档主菜单禁继续 + 新游戏写档/开场/存档检测与继续；`--new` 开场 + 对话 1/2 选项/reply/关闭 + H 开关；目标随进度变化 + 三塔全解放只触发一次终章并写 `m6:finale`）。`--selftest` 23 图 / 109 项不变。
- **验证**：MSVC `Release|x64` 构建通过；`--game-selftest` 188 PASS / `0 failure(s)`；`--selftest` 23 张 / 109 PASS / `0 failure(s)`；真实运行窗口 + 键鼠截图确认开场字幕、标题主菜单（新游戏/继续可点）、继续恢复、左上角目标与 H 提示、村长对话选项 1/2 与 reply 面板。

## 2026-12-22 · docs: 细化 M6 后战斗魔法升级实施计划

- 将 `.trae/documents/战斗魔法视觉与玩法升级计划.md` 改为可交接实施计划：明确 M5 人工/MSVC 验收与 M6 完成为前置门槛，记录 Tab 数字元素轮盘、LMB 三段普攻、RMB 轻按/蓄力、移除 burst 和常驻 1/2/3、点燃/追踪/VFX 分阶段范围。
- 补充现有接口边界、`scenes.json` ignitables 数据/运行时合同、伤害门/视线规则、纹理数组尺寸、MSVC 工程登记、headless 与真实运行验收、coding agent 自主执行规程。
- 验证：静态交叉核对项目规则、源码、数据与参考素材许可；仅文档改动，未运行构建或游戏自检。

## 2026-12-22 · docs: 校准文档状态（自检计数 / 已修复问题 / 模块描述）

- 统一 `--game-selftest` 计数为 **184 项**（`docs/项目现状.md`、`docs/玩法开发说明.md` §9、`代码/ThreeTower/README.md`）。
- `代码/ThreeTower/README.md`：旧「玩法自检」章节（列的是 69 项 M1/M2 分组）重写为 184 项按能力分组的概览；`magic` 由「仅数据层，不执行实际施法」更正为「数据层，施法由 `combat` 执行」；补全 `资源/玩法数据/` 的 9 个数据文件；PT 回归编号更正为 PT-01/03/04/05/06（PT-02 输入法 / PT-07 UI 靠真实运行验证，无 headless 断言）。
- `docs/游戏测试问题汇总.md`：抬头注明 7 项已全部修复并指向 §10；§6「未纳入问题统计的缺口」按修复后状态更新（暂停菜单 / 调试 HUD / 短音效 / VFX 贴图已落地，BGM 与 NPC 模型仍缺）；§9 标注 5 项回归验收已执行及各自证据类型（真实按键 / 真实截图 / 真实 glb headless 模拟）。
- `docs/下一步开发计划.md`：M2 补「2026-12-22 表现层升级」记录（最小 VFX → 世界空间 VFX、音效、正式 HUD、连携与预警）；M6 标注 HUD 与暂停菜单已完成、只列剩余项；M7 回注 F3 实际为调试信息面板开关（非计划中的「传送到场景/检查点」）；M0 的 103 项标注为当时计数（现 109 项）。
- `docs/README.md`：试玩汇总条目由「仅记录，未修复」更正为「已全部修复，见 §10」。
- `docs/项目现状.md`：玩法底层段落标题由 M1a–M1c 更正为 M1a–M5，修正 `magic`「仅数据层」、移除重复的 `hud` 行、`glowSprites` 更正为 `FrameState.vfxSprites/vfxBeams`、相机描述更正为越肩、`selftest` 171 → 184、补 `puzzles.json` / `texts.json`；角色表与模块表状态行同步为「世界空间 VFX / 音效 / 正式 HUD / PT-01..PT-07 已修复」。

## 2026-12-22 · feat: 元素连携（蒸发 / 扩散）与敌人攻击前摇预警

- **数据**：`reactions.json` 为已有 combos 追加可选参数（不新增 combo 数量）：`water_fire_douse.bonusDamage = 0.5`（水火蒸发）、`wind_fire_downwind.spreadRadius = 4.0`（风助火势扩散）；`magic.h/.cpp` 的 `ComboDef` 解析并校验 `bonusDamage` / `spreadRadius`。
- **战斗**：`combat.h/.cpp` 的 `EnemyHitEvent` 新增 `combo`（0 无 / 1 蒸发 / 2 扩散）与 `spreadTargets`；`hitActorWithSpell` 在命中时检测：水命中灼烧 / 火命中水湿 → 蒸发（清除 wet 与 burn，追加 `bonusDamage` 并受 Boss 伤害门限制；hitsMode 不折算额外伤害）；风命中灼烧 → 刷新主目标灼烧并把灼烧施加到 `spreadRadius` 内其他未水湿、非无敌敌人。`actor.h/.cpp` 新增 `clearWet` / `clearBurn`。
- **会话/VFX/音效**：`session.cpp` 对 `combo==1` 弹「蒸发！」+ 蒸汽爆发 + 光环 + 蒸汽音效 + 轻微闪光/震屏；`combo==2` 弹「扩散！」+ 4m 火环 + 火焰粒子 + 火焰音效；普通敌人（`ai_.managed` 且 `attackDamageHalf>0`）进入 `Attack` 前摇时生成收缩红色预警环（`attackRange+0.4 → 0.25`，时长 `attackWindup`）并播放低音提示；`session.h` 新增 `aiPrevState_`（切场景/重生清空）。
- **自检**：`--game-selftest` 182 → **184 项**：T3 改为验证火命中水湿触发蒸发（1.0+0.5、蒸干水湿、灼烧仍被拒）；新增「水命中灼烧 Knight → 蒸发 1.5 伤害并清灼烧/水湿」「风命中灼烧 → 刷新灼烧 + 4m 内仅干燥邻近敌人被点燃、水湿与范围外不燃」；combo 资源解析断言扩展 `bonusDamage/spreadRadius`。`--selftest` 23 图 / 109 项不变。
- **验证**：MinGW g++ 构建通过；`--game-selftest` 184 PASS / `0 failure(s)`；`--selftest` 23 图 / 109 PASS / `0 failure(s)`；真实键鼠注入截图确认 S4 对「蚀影」水弹→火弹出现「水湿」→「蒸发！」+ 蒸汽云 +「击破！」。

## 2026-12-22 · feat: 世界空间 VFX、音效与正式 HUD/暂停菜单（PT-06 / PT-07）

- **VFX 运行时**：新增 `src/game/vfx.h/.cpp`（纯逻辑 VfxSystem：带纹理粒子、贴地冲击环、带状光束、伤害飘字、屏幕震动 / 命中停顿 / 全屏闪光；三系施法/命中/蓄力/通道/受击/翻滚/落地/拾取/蒸汽/水花预设，确定性随机）。`FrameState` 新增 `vfxSprites` / `vfxBeams`；`scene.cpp` 新增 `loadVfxTextures`（20 张 256×256 CC0 贴图 → `GL_TEXTURE_2D_ARRAY`）与 `drawVfxPass`（公告板 / 贴地环 / 相机朝向带状光束，alpha→加法两批绘制，空数据时零开销、不影响 `--selftest` 截图）。
- **战斗手感与魔法可见性**：越肩相机（目标向右肩偏移，室外 1.15m / 室内 0.65m，距离 4.6m，俯角 0.22）；施法从角色右手前方 `castOrigin` 发出并收敛到「相机眼 + 相机前向」的准星世界瞄准点（修正越肩后准星偏移）；三系基础弹体核心（火/水/风各 3–4 层贴图精灵 + 非加色底衬 + 拖尾粒子）；蓄力脚下双环 + 聚能手球（满蓄力金白脉动）；强化通道双层光束（FireJet / Flame / LightningVine）+ 沿束流粒子 + 末端闪光；`combat` 新增 `ProjectileImpactEvent`（kind 0 射程耗尽 / 1 世界 / 2 地形 / 3 敌人 / 4 反应目标，带命中点与法线）；命中/格挡/击破/元素状态首次触发飘字与顿帧 / 震屏 / 闪光；翻滚尘土、落地尘土、拾取金环、受击红爆。
- **音效**：新增 `src/game/audio.h/.cpp`（WinMM `waveOut` 10 声部池 + WAV 自解码，22kHz 单声道 16-bit；未初始化 / 无音频设备安全 no-op），`资源/音效/` 22 个 WAV（21 个 CC0 + `charge.wav` CC BY 4.0 leohpaz，见 `资源/音效/CREDITS.md`）；`资源/特效/CREDITS.md` 记录 20 张贴图（CC0 Kenney）来源。`session` 接入施法/命中/蓄力/爆炸/受击/蒸汽/水花/拾取/风铃/UI/落地与 `[audio] sfx loaded 22/22, ready=1` 启动日志。
- **HUD / 暂停菜单（PT-07）**：`hud.h/.cpp` 重写——调试信息面板默认隐藏（F3 切换，`Action::DebugHud`）；操作提示去掉调试键并在约 30s 后淡出；暂停菜单改为可交互 ImGui 窗口（继续 / 回到最近检查点 / 退出 / 鼠标灵敏度 / 音效音量 / 按键说明）；新增 Boss 顶部血条与阶段提示、敌人头顶血条与状态点、伤害与「破盾/水湿/灼烧/格挡/命中/击破！」飘字、全屏闪光；`session.drawHud()` 投影世界坐标、汇总设置与菜单动作；`main.cpp` 轮询 `quitRequested()` 正常关窗；`ThreeTower.vcxproj` 增加 `vfx` / `audio` 源文件。
- **自检**：`--game-selftest` 178 → **182 项**（新增 VfxSystem 生命周期与确定性、`ProjectileImpactEvent` 三态、20 贴图 + 22 WAV 资源完整性、音频未初始化 no-op）；`--selftest` 23 图 / 109 项不变。真实键鼠注入 + 窗口截图验证：室外三系基础/蓄力/通道可辨识、室内 S4 击破解敌与火通道、默认无调试 HUD、F3 可开、暂停菜单悬停与点击生效。`docs/游戏测试问题汇总.md` PT-06 / PT-07 标为已修复并补 §10 修复记录。

## 2026-12-22 · fix: 修复试玩 P1 问题（输入法冲突 / S6 碰撞缺口 / S5 落水软锁 / 穿门输入）

- `main.cpp`：PT-02 在窗口创建与重新获焦时对游戏窗口解绑 IME（`ImmAssociateContext` / `ImmAssociateContextEx`，`GLFW_EXPOSE_NATIVE_WIN32` + `glfwGetWin32Window`）；Shift 翻滚不再切换系统输入法，中文模式下 WASD/空格/F2/Esc 不再被吞。`ThreeTower.vcxproj` 补 `imm32.lib;winmm.lib`。
- `collision.h/.cpp` + `world.h/.cpp` + `scenes.json`：新增数据化碰撞补片 `colPatches`（glb 碰撞缺口处的水平支撑面，胶囊推离跳过、仅作地面支撑）——S6 两段缓坡两侧补 4 块台地（y 9–11 z=1.0 / y 19–21 z=2.0，x ±3..20）修复 PT-01；新增水域危险区 `hazards`（矩形 + 固定水位或 `zByTide[5]` + `submerge`）——S5 深沟随水位 0..4、外院水池固定 -0.3（PT-03/PT-05）。
- `player.cpp`：室内网格地面新增「高台立面阻挡」——新位置在当前可迈步高度（+0.26m）之上 1.3m 内仍有地面时视为台面边缘阻挡，不再走入视觉台地下的虚空。
- `session.h/.cpp` + `input.h`：PT-04/PT-05 新增 `MoveGate`（切场景 / 重生后锁移动直到松开方向键）、门 / 出口触发锁存（离开触发圈后才重新武装）、S5 落水判定（脚底没入水面即 `triggerRespawn("落水了 · 回到最近检查点")`，先于站上水下低位浮桥，消除水位 0/1 的软锁）；`collision_.build` 传入 `colPatches`。
- `selftest.cpp`：`--game-selftest` 171 → **178 项**，新增 7 项 PT 回归（S6 补片数据 / S5 危险区数据与规则 / 真实 S6 COL 支撑与侧向阻挡 + 中央坡道通行 / 真实 S5 水位 0 落水判定 + 水位 2 过桥 / MoveGate + 重生移动锁 / 真实 S5 外院水池落水与岸道）。
- 验证：MinGW g++ 16.1.0 构建通过；`--game-selftest` 178 PASS / `0 failure(s)`；`--selftest` 23 张 / 109 PASS / `0 failure(s)`；`probe_ime.py` 启动 `--game` 后 `ImmGetContext(hwnd)==0`（窗口无 IME 上下文）且注入 W/LShift 后存活。

## 2026-12-22 · docs: 新增试玩测试问题汇总（7 项，未修改代码）

- 测试方式：对 `f37d113` 构建的 `ThreeTower.exe` 做真实键鼠与中文输入法交互试玩（Python + Win32 `SendInput`、客户区截图、IME 状态查询、检查点临时存档）；未改动既有存档与资产。
- 新增 `docs/游戏测试问题汇总.md`：记录 7 项问题（P1×4 / P2×2 / P3×1）及复现步骤、证据索引、未覆盖范围与回归验收建议。重点：S6 台地碰撞缺口导致坠落死亡（PT-01）、Shift 与中文输入法冲突吞掉 WASD/空格及 F2/Esc（PT-02）、S5 水位 0 浮桥槽软锁（PT-03）、按住 S 穿门跨越冷却期出口区导致坠亡/进出循环（PT-04）、S5 外院水池落水引导（PT-05）、三系魔法特效近乎不可见（PT-06）、常驻调试 HUD/极简暂停界面（PT-07）。
- `docs/README.md` 登记新文档；`docs/项目现状.md` §5 增加测试记录指向；本机证据 `playtest_evidence/` 通过 `.git/info/exclude` 排除，不入库。
- 验证：仅文档改动；基线复跑 `ThreeTower.exe --game-selftest` 171 PASS / `0 failure(s)`；既有 `--selftest` 23 图/109 项未改动；`saves/m5_accept.json` 测试前后 SHA256 一致；未修改 `代码/`、`资源/`。

## 2026-12-21 · fix: M5 火线独立审查问题修复（粒子颜色 / 同步性能 / endEffects 校验 / 数据化）

- 审查结论：12 项发现中 11 项事实准确；第 1 项前提有误（AshGuard 未配置 `shieldOverlayPrefix` 时实际继承了磨盘默认值 `OVERLAY_Roots_Boss_0`，走的是紫色根须分支而非水蓝），但配合默认值泄漏问题一并修复为显式空前缀 + 按 Boss 场景元素着色。
- `session.h/.cpp`：`RootBroken` 粒子由非磨盘守护者按 Boss 所属场景元素着色（Sludge 水蓝 / AshGuard 火橙）；`syncSceneVisualState` 改为仅在 Boss 事件（破点/复位/熄灯/击败）、谜题可视化状态变化或通用着色写入时执行（移除每 tick 与持续通道的重复全量同步）；S3 灯座 toast 仅在点亮瞬间触发（记录已提示状态，熄灭/重生/切场景复位）；`cleanBuilding` 数据化取代 `boss:S3_ashguard` / `boss:S1_millstone` 代码特判；`disableCol` 若与同部件 `partMove` 补间同时出现则延迟到补间结束（门完全升起）才禁用碰撞；反应处理中的部件/锚点名改由 `targets.json` 的 `part / auxPart / flameAnchor` 与 `puzzles.json` 数据解析。
- `combat_data.h/.cpp` + `enemies.json`：`shieldOverlayPrefix` / `shieldTargetPrefix` 默认值清空，磨盘 / 泥沼怪 / 灰烬守卫显式配置；守护者模板强制非空 `shieldTargetPrefix` 与 `shieldAction` 校验；`cleanBuilding` 字段新增并校验 -1..2；守护者模板不再接受 `phaseThreshold` 字段（仅队长使用）；新增目标可选 `auxPart` / `flameAnchor` 字段。
- `texts.json` + `puzzle_data.cpp`：删除 `S3_ashguard_end` 中无效的 `hideOverlay: OVERLAY_AshShield`；`PuzzleData` 载入时对全部演出 `endEffects` 按场景 glb 校验 OVERLAY/PART 引用。
- `targets.json` + `puzzles.json`：S3/S6 火盆与灯座补充 `auxPart` / `flameAnchor` 数据；`S3_hay_spread` 补隐藏 `OVERLAY_BeaconInt_Vines_Wall_04`（第四圈沿墙藤蔓）；notes 注明 chain flag 为进度标记、门碰撞延迟语义。
- `selftest.cpp`：在不新增断言的前提下扩展现有数据/坏引用断言（endEffects 坏 OVERLAY、守护者漏配 shieldTargetPrefix 拒绝、S3 `Vines_Wall_04` 隐藏与恢复、AshGuard 前缀/cleanBuilding 配置）；`--game-selftest` 实际执行断言仍为 171 项（源码 173 处 `ch.check` 调用点，2 处失败兜底分支未执行）。
- 文档：`docs/下一步开发计划.md` 回注 AshGuard 5s 冷却熄灯与未做 `ANCHOR_weak` 定向弱点的偏差，M5 标记为「自动化实现完成，待人工走图与 MSVC Release|x64 复验」；`docs/项目现状.md`、`docs/玩法开发说明.md`、`README.md`、`代码/ThreeTower/README.md` 同步状态、修复记录与自检计数口径。
- 验证：MinGW g++ 16.1.0 C++20 Release 构建通过；`--game-selftest` 171 PASS / `0 failure(s)`；`--selftest` 23 张 / 109 PASS / `0 failure(s)`；人工走图与 MSVC `Release|x64` 仍待补。

## 2026-12-21 · feat: M5 火线（S6 余烬岗 / 守夜长 / 火之宝珠 / 烽火塔解放 / S3 谜题 / 灰烬守卫）

- `enemies.json` + `combat_data.h/.cpp` + `boss.h/.cpp`：`CaptainNightwatch` 复用队长模板（HP20 / 50% 二阶段 / `Attack_Thrust` / `Skill_FireRing` 环身火圈 / `Skill_Summon` 2 Shade / 触发 `ANCHOR_checkpoint_CinderRidge_03` / 演出 `S6_captain_intro`·`end`）；`AshGuard` 新增 `ashguard` 守护者模板（4 灯座 `S3_lamp_01..04` 强化火 `sealed_lamp` 顺序破盾、`roots` 0.3s/点、伤害门 + DoT 门控、二阶段 `Attack_Extinguish` 熄灭编号最大已亮灯座并保留其余已亮灯、可重新点亮、`Liberate` 4.0s、`boss:S3_ashguard`）；`BossRuntime` 新增 `allRootsBroken()` 防止窗口超时狂怒后护盾状态误判，`slamEnabled` 数据化，守护者阶段切换 tick 内立即关闭伤害门，`boss.cpp` 新增 `ExtinguishLamp` 事件。
- `scenes.json`：S6 增加 2 个 `role=summon` 预备 Shade；`texts.json`：S6 / S3 队长与守护者 intro·end 演出（endEffects 隐藏晶簇/雾并写 `boss:S6_captain` / `boss:S3_ashguard` flag）、字幕、S6 壁画/宝珠/日记文本、S3 日记与火盆/风助燃/灯座提示；`reactions.json`：新增 `sealed_lamp`（仅强化火 `light`）与 `hay_windfire`（火 `ignite_spread` / 风 `ignite_downwind`）。
- `targets.json` + `puzzles.json` + `puzzle_data.h/.cpp`：S6 四火盆 `S6_brazier_01..04` 序列（错序全灭 + showOverlay 灰烬复位，正确后隐藏门根须 / `PART_CinderRidgeInt_Gate_Inner` 1.2s 升起 + `disableCol`）、壁画/toast 与火之宝珠交互（`requiresFlag boss:S6_captain`、`grantOrb fire`、日记）；S3 三层火盆（requires 顺序、隐藏晶簇/沿墙藤蔓 + 新增 `hidePart`/`showPart` 原语隐藏 `PART_BeaconInt_Vine_*` + `disableCol`）、干草带点火 + 风助燃（隐藏干草绳/远端晶簇与藤蔓、`PART_BeaconInt_Bridge_Beam` 2s 升 3.0m）、`S3_path_open` chain；塔顶 4 灯座 `S3_lamp_01..04`（`sealed_lamp` + continuous）；S3 日记交互。`PuzzleData` 校验 `hidePart/showPart` 同场景 PART 引用。
- `session.h/.cpp` + `collision.h/.cpp`：`hiddenParts_`（hidePart/showPart → `ItemVisual` 隐藏，与动态 COL 同步，进场景只重放已解效果）、`syncSceneVisualState()`（S6 火盆 lit/灰烬/自发光/点光；S3 火盆/远端火盆/干草/灯座样式）、外景 `clean[2]` 在 `ANCHOR_flame` 添加线性 `#D9742B` 点光/光晕；反应处理先按谜题同步再着色并避免误亮错序/未解锁目标；`Attack_Extinguish` 黑雾粒子 + toast；炭/火环 VFX 颜色按场景元素；`flag boss:S3_ashguard` 置 `clean[2]` 并隐藏塔顶雾/薄雾，与 `applyOrbCleanState` 读档恢复一致；新增 `CollisionWorld::isPartEnabled` 与 headless 调试钩子（`debugHandleReaction/debugSetActiveScene/debugRestoreActiveScene/debugPuzzleSolved/debugSequenceIndex/debugPartHidden`）。
- `代码/ThreeTower/src/game/selftest.cpp`：`--game-selftest` 156 → **171 项**，新增 M5 回归 15 项：S6/S3 Boss 与反应数据、S6 火盆错序/正确解谜与门三效果、会话火盆视觉/恢复与错序不误亮、火之宝珠仅发一次 + 日记/壁画 + 外景 `clean[2]` 存档恢复、S3 逐层藤蔓隐藏/COL 禁用、干草火+风助燃与桥升 3m chain、会话视觉恢复、S6 真实 `COL_PART_Gate_Inner` 阻挡/抬升禁碰撞通行、S3 真实 `COL_PART_BeaconInt_Vine_*` 移除与桥 COL 升起承重行走、S3 灯座强化火通道连续事件、CaptainNightwatch 火环/二阶段召唤/重生重触发/击败演出、AshGuard 四灯破盾/伤害门/DoT 门控/二阶段熄灯重燃/Window2/狂怒保留已破灯/Liberate 4.0s/重生复位。
- 文档：`docs/项目现状.md`、`docs/玩法开发说明.md` §9、`docs/下一步开发计划.md` M5、`README.md`、`代码/ThreeTower/README.md` 同步 M5 完成与自检 171 项。
- 验证：MinGW g++ 16.1.0 C++20 Release 构建通过；`ThreeTower.exe --game-selftest` 171 PASS / `0 failure(s)`；`ThreeTower.exe --selftest` 23 张截图 / 109 PASS / `0 failure(s)`；`--game` 载入 S6 与 S3 存档场景各 7s 冒烟存活、stderr 空（仅冒烟，未做人工全程走图验收；MSVC Release|x64 未在本环境执行）。

## 2026-12-21 · docs: 校准玩法待办与里程碑状态

- `docs/玩法开发说明.md`：将 §9 已完成的 M1–M4 工作移出待办，明确 M5–M7 剩余范围，并将玩法自检数同步为 156 项。
- `docs/下一步开发计划.md`：将 M3 的 134 项记录标为 M4 开始前的历史验收快照，更新当前下一步为 M5；更新文档日期。
- `docs/项目现状.md`：修正 OverlayState 与完整主线进度描述；`docs/README.md` 更新索引日期。
- 验证：逐项对照当前 README / 项目状态 / M5 计划及 `GameSession` 覆盖层调用；仅修改文档，未运行构建或测试。

## 2026-12-21 · fix: 技术审查修复（后处理 / 击退 / 通道遮挡 / 动画共享）

- `post.h/.cpp` + `main.cpp`：后处理 render targets 以临时 bundle 分配并逐个检查 framebuffer，成功后再交换；失败清理临时资源、保留先前有效目标、直绘默认 framebuffer，并在后续帧重试。
- `player.h/.cpp` + `session.cpp` + `selftest.cpp`：把击退速度折算为每固定步长额外 XY 位移，交给原 terrain / mesh ground 与 capsule collision 路径；新增室外 / 室内撞墙和交互半径边界回归。
- `combat.h/.cpp` + `selftest.cpp`：强化通道对候选敌人与反应目标执行世界 / 地形线段可见性检查，目标自身的碰撞体范围作为射线终点余量；新增可见目标、静态墙、动态门开关测试。
- `scene.h/.cpp` + `main.cpp` + `session.cpp`：蒙皮资产缓存提供不可变共享动画 clip 数据，敌人实例共享 clip tracks、骨架 / joint palette / 播放状态仍独立；Nexo 的排序与循环标记保留实例副本。自检以重复 Knight 实例验证 clip 共享与独立播放。
- P-01 调查后保留线性碰撞扫描：真实 S1 的 396 三角基准中 `groundAt` 4.81 μs / 次、`resolveCapsule` 10.06 μs / 次（MinGW `-O2`），当前规模不支持引入 broadphase；A-01 调查后保留 `GameSession` 作为跨模块协调器，不作拆分。
- `README.md`、`docs/项目现状.md`、`代码/ThreeTower/README.md`：同步 M2–M4 进度与测试数（玩法 156、渲染 109）。
- 验证：MinGW C++20 完整构建通过（现有未使用变量 warning）；`--game-selftest` 156 PASS / `0 failure(s)`；Intel UHD / OpenGL 4.5 上 `--selftest` 23 张截图、109 PASS / `0 failure(s)`。FBO 回归覆盖超限尺寸拒绝、旧目标保留、回退与重试恢复。

## 2026-12-21 · fix: M4 水线审查问题修复（守护者门控 / S2 可达性 / S5 水位与水面）

对 M4 做独立只读审查（4 个 subagent 分域 + 主 Agent 复核）后修复：

- `enemies.json` + `combat_data.h/.cpp` + `boss.h/.cpp` + `session.cpp`：守护者护盾点新增 `shieldAction` 反应动作门控（磨盘 `break_roots` / 泥沼怪 `flush_mud`，基础 `action=none` 不再累积 exposure）；Sludge `exposureNeeded` 3.0→2.0（单次 2.5s 强化水通道内可破一点）；二轮窗口超时狂怒不再清空已破护盾点（`shieldWashing()` 狂怒后为假）；`rootsCount` 校验 1..4；Millstone 补 `meleeClip: Attack_Slam`；护盾点坐标按编号排序，`_00` 等越界序号忽略。
- `collision.h/.cpp` + `glbscan.cpp` + `scene.cpp` + `world.h/.cpp` + `scenes.json`：修复 `scene_watermill.glb` 三个 `COL_PART_*` 平移反向烘焙导致的错位（载入时加倍平移还原规范 §13.4 世界位置，不改 glb）；新增 `openings` 碰撞开口（S1 `COL_Floor_2` / S2 `COL_WatermillInt_Floor_2` 升降台井口 x -10..-6, y -2..2 挖空），玩家可乘浮台/升降台穿过 L2 楼板。
- `puzzles.json` + `puzzle_data.h/.cpp` + `session.cpp` + `texts.json`：S2 浮台可双向（`S2_lift_up` / `S2_lift_down`，后者半径 1.8 仅平台范围内可用）；新增 `S2_climb_up`（`teleportAnchor/teleportOffset` 攀上高台，解决高台开关不可达）；`S2_tank_l` 目标加 `offset` 移到水箱外侧（基础水球可命中）；`S5_orb_water` 移除与 `S5_diary_02` 重复的 `diaryKey`；补 `toast.orb_water/fire`、`prompt.well_down/climb`；治水官日记文案与机制对齐。
- `session.cpp` + `scene.h/.cpp`：S5 深沟 / 外院池程序化水面（`FrameState.waterPlanes`，深沟按 `ANCHOR_water_ditch_TideFort_0..4` 随水位）；水位 ≥3 禁用 `PART_TideFortInt_Bridge` 碰撞（踩上落水）+ S5 `killZ -2.6`；`FrameState.tideLevel` 仅 S5 室内生效（避免外景 `PART_Bridge` 被室内水位误抬）；S2 净化后 `PART_WatermillInt_Wheel`、`S2_tank` 后 `PumpWheel` 持续转动。
- 其他：`puzzle.cpp` 已解 counter 保留实际水位（死亡重生不再改回 2）、`solveState` 不覆盖计数、`debugReloadPuzzles` 带 `counterInit`、`debugSyncPuzzles` 写档不污染 `currentScene`；`save.cpp` `tideLevel` 要求整数；`combat.cpp` 接触伤害跳过 dormant；`boss.cpp` Leap 落点改用移动后位置；阀门旋转循环累计且区分注/排方向；`debugGrantAllOrbs` 同步 clean；`propagateChains` 补解记入 solvedPuzzles。
- `selftest.cpp`：`--game-selftest` 147→154 项（新增 7 项：护盾动作门控数据、S2 交互/开口/目标偏移、水位 3 持久化与 resetUnsolved 保留、真实 S2 COL_PART 位置、L2 开口+乘台升降模拟、基础水命中 S2_tank_l、S1 开口 + S5 水面锚点；并更新 Sludge 2.0s / 狂怒护盾断言）。
- 文档：同步 `docs/项目现状.md`、`docs/玩法开发说明.md`、`代码/ThreeTower/README.md` 计数与状态（修正历史口径：M4a+M4b 实际新增 5 项、M4 共新增 13 项，134→147）。
- 验证：g++ 完整构建；`--game-selftest` 154 PASS / `0 failure(s)`；`--selftest` 23 张 / 106 PASS / `0 failure(s)`；`--game` 外景、S5 室内、S2 室内各 7s 冒烟存活、stderr 空。

## 2026-12-21 · feat: M4c S2 水车磨坊谜题链 + M4d 泥沼怪守护者（M4 水线完成）

- `puzzles.json`：S2 谜题链——`S2_trough`（progress：强化水 `flush_mud` 冲刷 → 隐藏三段水槽淤泥 / 水轮陷泥 + 浮台升起对接 0.4815）、`S2_well`（interact：浮台升顶 + 井底淤泥）、`S2_tank`（progress：左槽 `adjust_water_level` → `PART_WatermillInt_PumpWheel` 联动 + 水管淤泥 + 木箱浮起）、`S2_switch`（interact：石盘下压 + `PART_WatermillInt_Door_Core` 上提禁碰 + 门根须）、`S2_path_open`（chain → flag `S2:core_open`）；S2_well/switch 交互与两则日记。
- `targets.json`：S2_trough / S2_tank_l / S2_glow_01..03（sludge 反应，通道 continuous）。
- `session.cpp` + `world.h/.cpp`：室内可选 `killZ`（scenes.json），低于该高度（S2 井底 -4.5）触发 respawn；`selftest.cpp` 3k-2 S2 谜题链断言 + 临时数据副本 CRLF 归一化。
- `enemies.json`：Sludge boss 块（template sludge：破 3 个泥壳光点——强化水冲刷每点 3.0s，targets 前缀 `S2_glow_0`；整体壳 `OVERLAY_SludgeShell`；窗口 10s 上限 10；二轮 `Attack_Leap` 跃砸 + 落点 3.5m 淤泥池 AoE（LeapSplash）；近战 `Attack_Fling`；召唤 2 Shade；Liberate 4.0s；defeatFlag `boss:S2_sludge`；演出 S2_sludge_intro·end）——守护者模板 sludge 复用 M4a 泛化流程，零新增逻辑分支。
- `texts.json`：S2_sludge_intro / S2_sludge_end（endEffects：隐藏薄雾层 + Boss 泥池 + 写 flag）与两条字幕；`scenes.json` S2 加 2 个 role=summon 预备 Shade + killZ -4.5。
- `selftest.cpp`：新增 3o 泥沼怪 headless（错序忽略 / 3×3s 冲刷 / 窗口 / 二轮召唤 / Leap splash / 狂怒 / Liberate 4.0s → S2_sludge_end → Done）。
- 至此 M4 水线全通：S5 潮闸堡水位 → 治水官 → 水之宝珠 → 水车外景解放 → S2 谜题链 → 泥沼怪。`--game-selftest` 147 项（141 + M4c 3 + M4d 3）。
- 验证：g++ 完整构建；`--game-selftest` 147 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`；`--game` 外景与 S2 室内各 6–7s 冒烟存活、stderr 空。

## 2026-12-21 · fix: exe 路径宽字符化修复 g++ 构建启动崩溃

- `main.cpp` `findAssetRoot`：`GetModuleFileNameA` 返回 GBK 窄字节，libstdc++ 的 `fs::path(窄)` 按 UTF-8 解析中文路径抛 `filesystem_error(Illegal byte sequence)`（MSVC STL 按 ACP 转换无此问题）；改用 `GetModuleFileNameW` + 宽字符构造，MSVC/MinGW 两边一致。
- 验证：g++ 构建后 `--game-selftest` 147 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`。

## 2026-12-21 · feat: M4a S5 潮闸堡水位线与治水官 + M4b 水车外景解放态

- `enemies.json`：`CaptainWarden` 配 boss 块（captain 模板复用：HP20 / 50% 二阶段 / `meleeClip: Attack_Swing` / `chargeStyle: ring` + `chargeClip: Skill_WaterRing` 环身水环 AoE r3.8 / 召唤 2 Shade / 触发锚点 `ANCHOR_checkpoint_TideFort_03` / intro·end 演出 / `defeatCaptain`）；`Millstone` 的二轮召唤改由 `summon` 块数据驱动（原硬编码 2 只清除）。
- `boss.h/.cpp`：守护者流程泛化——磨盘/泥沼怪共用「破 N 个护盾点 → 输出窗口 → 二轮 → Liberate」状态机（点数/暴露/窗口/伤害门/Liberate 时长全部 `BossDef` 数据外置，护盾点数组上限 4）；队长/守护者动作 clip 名数据化（`meleeClip`/`chargeClip`/`rollClip`）；新增水环（ring，原地 AoE + `RingBurst` 特效事件）与跃砸落地 AoE（`rollAoE` + `LeapSplash` 淤泥池事件）；`BossConfig.shieldPositions` 解析护盾点坐标。
- `puzzles.json` + `targets.json`：S5 水位谜题 `S5_tide_valve`（counter 型：注水阀 +1 / 排水阀 -1，clamp 0..4，`counterGoal: 2` 解开开内门；`drivesTide` 标记水位驱动；`linkedParts` 浮桥 ratio 2.0 → 水位 2 桥升满、≥3 顶部被水面淹没）；S5_orb_water / S5_diary_01..02 交互。
- `session.cpp/.h`：`syncTideLevel()`（drivesTide 计数 ↔ `tideLevel_` / `FrameState.tideLevel` / 存档，≥3 淹桥提示）；`SaveData.tideLevel` 持久化（v2 兼容，缺省 0）；`syncLinkedParts` 支持 counter 型；守护者护盾点 VFX（未破点呼吸光点 / 破点爆散，磨盘逐根须覆盖层前缀数据化）；水反应最小反馈（溅水花 + 阀门转动积累）；`applyCinematicEndEffects` 兜底沿用 M3 链路，`S1_millstone_end` 的净化 `hideOverlay` 迁移到演出 endEffects（数据驱动）。
- `scene.cpp/.h`：`PART_Sluice` 纳入 `PartKind::Sluice`——水车磨坊解放态（clean[1]）闸板沿 +Z 提起 1.5m；`PART_Wheel` 绕 X 转 / `SEAL_Water` 点亮 / `OVERLAY_*` 隐藏沿用引擎既有 clean 驱动。
- `glbscan.h/.cpp` + `main.cpp`：新增 `narrowPathAcp`（Windows 下按 CP_ACP 转换路径供 fopen/cgltf 窄字符 API）；修复 libstdc++ `path::string()` 在中文路径上产生 UTF-8 乱码导致 cgltf 加载失败的问题（g++ 构建下原先 6 项自检因此失败，现全部通过）。
- `texts.json`：S5 队长 intro/end 演出（endEffects：隐藏 `OVERLAY_TideFortInt_Crystals_Orb` + flag `boss:S5_captain`）、水位提示 / 淹桥提示 / 水线日记 / `prompt.orb_water`。
- `scenes.json`：S5 增加两个 `role=summon` 预备 Shade。
- `--game-selftest`：新增 6 项（CaptainWarden 数据块；水环原地 AoE 无冲刺；S5 水位 counter 注/排/解开/clamp/counterInit；水位→浮桥 part 值→存档→重载恢复；水之宝珠 clean[1] 解放态），共 141 项 0 failure；`--selftest` 23 张 0 failure。
- 验证：g++ 完整构建（headless）通过全部自检；MSVC `Release|x64` 构建仍需人工确认（本机 MSBuild 被安全策略拦截，同 M3）。

## 2026-12-21 · fix: M4 前置修复（counter 谜题永不解开 / 数据校验补缺 / 硬编码 toast 迁移）

M3 审查遗留问题修复，为 M4 水线铺路：

- `puzzle.cpp`：修复 `onReaction` 的 counter 分支只 clamp 计数、永不 `solveState` 的问题——计数达到 `counterGoal`（默认 `counterMax`）即解开；新增 `counterSteps`（多目标 ± 步进，S5 注水阀 +1 / 排水阀 -1 用）与 `counterGoal`（水位 0..4 中达到 2 即解）支持；`PuzzleRuntime::load` 接受 `counterInit`（counter 谜题计数初值，供存档水位恢复）。
- `puzzle_data.cpp`：引用校验补缺——`stepAction` 必须在 reactions.json 词表内、`cinematic` 效果的 target 必须是 texts.json 中的演出 id、`requiresFlag` 必须有来源（Boss defeatFlag / 谜题或演出 flag 效果）、`counterSteps` 目标须存在于 targets.json 且属同场景、`counterGoal` 须在 [min,max] 内。
- `session.cpp`：`handleReactionEvent` 中「风轮转动 / 干草燃烧 / 火盆点燃 / 火盆熄灭 / 火势被吹动」中文 toast 迁移到 texts.json（`toast.vane_turn` 等 5 键）；新增水反应（`adjust_water_level` / `flush_mud`）最小反馈：目标处溅水花粒子 + 阀门部件转动积累（+0.34/次）。
- `scenes.json`：`scene_watermill` / `scene_beacon` 补 `element: water` / `fire`（此前缺失，Shade 变体选择依赖）；`targets.json` 过期的「M2 最小注册表」notes 更新；`puzzles.json` 补 S1 两处日记交互（M3 审查发现 S1 日记无交互，数据修复）。
- `--game-selftest`：新增 2 项（counter 多目标 ± 步进达到 counterGoal 解开 / clamp / counterInit 恢复；坏 stepAction / 坏 cinematic 目标 / 无来源 requiresFlag 拒绝），共 136 项。
- 验证：全部 `src/game/*.cpp` 通过 `g++ -std=c++20 -fsyntax-only`（本机 MSBuild 被安全策略拦截，与 M3 相同）；纯逻辑谜题回归含在自检中。

## 2026-12-21 · fix: M3 审查修复（Boss 软锁 / DoT 绕门 / 存档恢复幂等）

对 M3 做独立只读审查（4 个 subagent 分域 + 主 Agent 复核）后修复的问题：

- `actor.h/.cpp`：新增 `setInvulnerable/invulnerable`（Boss 未开战 / 演出中免伤免状态）；`ActorRuntime::tick` 增加 `dotCap`/`dotConsumed` 入参，灼烧 DoT 与直接命中共享伤害门额度，且无敌期间照常消耗累积器（避免解无敌后补扣多秒灼烧）。
- `combat.cpp`：`hitActorWithSpell` 对无敌目标直接返回（免伤免状态）；`tick` 将 `damageGateRemaining_` 传给 DoT 结算并按实际消耗递减。修复「灼烧可绕过护盾阶段伤害门磨死守护者」。
- `boss.cpp`：未开战（Dormant / Intro）Boss 置无敌，防止玩家在触发半径外远程击杀却因 `phase_==Dormant/Intro` 不发 Defeat 事件导致宝珠交互永久卡死；改为任意阶段死亡都触发 `enterDefeated()`。
- `session.cpp/.h`：演出启动失败时兜底应用其 endEffects（含 `boss:S4_captain` flag），避免宝珠台单点依赖演出；重进场景 / 读档时幂等重放击败演出的 endEffects（晶簇 overlay 不再重现）；`clean_[0]` 从 `boss:S1_millstone` flag 恢复；respawn 后 Boss 立即恢复无敌、破甲 overlay 复位、先清补间再应用谜题恢复、脉冲部件归零；`reverseParts_` 提前到首次 `refreshPartPoses` 之前；`makeAiQuery` 室内地面查询改为相对当前 z 的窗口（多层室内不再被拉回下层）；`turn` 演示写入让位给进度谜题 linkedParts；`applyPuzzleEffects` 先落「已解」再应用效果；`PuzzleRuntime::load` 补 `propagateChains()`。
- 验证：全部 `src/game/*.cpp` 通过 `g++ -std=c++20 -fsyntax-only` 语法检查；纯逻辑自检（AI / Boss 根须链 / 伤害门 / 灼烧 DoT / 谜题）全部 PASS。因本机 MSBuild 被安全策略拦截，未能用 MSVC 重新构建；含 glb 扫描的 6 项在 g++ 构建下受中文路径 locale 影响失败（原版 MSVC exe 这 6 项 PASS），与本次改动无关。交付前需人工跑一次 `Release|x64` 构建 + `--selftest` + `--game-selftest` 确认 134 项全过。

## 2026-12-21 · feat: 老磨盘 Boss 与 S1 净化（M3 完成）

- `combat.h/.cpp`：新增 Boss 伤害门 `setDamageGate(cap)` / `damageGateRemaining`（窗口内限制对普通 HP 敌人的伤害总量；0 = 无敌；hitsMode 不受限；loadScene / 重生复位）。
- `combat_data.h/.cpp` + `enemies.json`：`BossDef` 新增 Millstone 参数（roots: count/exposureNeeded/decayPerSecond/windowDuration/damageCap；slam: radius/windup/damageHalf/cooldown；roll: windup/speed/duration），`Millstone` 配 HP20 / 根须 3 根 / 2s exposure / 1.5×s 衰减 / 10s 窗口上限 10 / 二轮 Slam r3.5 + Roll。
- `boss.h/.cpp`：Millstone 分支——Shield 根须阶段（伤害门 0；`onRootReaction` 仅当前顺序根须累积 exposure、满 2s 破根 → RootBroken 事件；未命中 1.5/s 衰减）→ Window 10s（伤害门 10）→ 二轮根须重置 + 召唤 2 Shade（RootReset / ActivateSummon）→ Window2 → 超时狂怒移除伤害门；击败 → Liberate 4.5s → end 演出 → Done；`rootHidden/rootExposure/windowRemaining/enraged` 查询。
- `scenes.json`：S1 加 `element: wind` 与 2 个 `role=summon` Shade 预备 actor；`targets.json` 新增 `S1_root_01..03`（corrupt_roots，continuous）。
- `session.cpp`：`handleReactionEvent` 将 `break_roots`（S1_root_0x）转交 BossRuntime；`applyBossEvents` 处理 RootBroken（隐藏 `OVERLAY_Roots_Boss_0x` + 紫色粒子）/ RootReset / WindowStart；`applyFrameState` 为磨盘模型 `OVERLAY_Roots_01..03` 生成 ItemVisual 逐根隐藏（优先于 skinned overlayVisible）；`updateActiveActors` 击败后 Outro/Liberate 保持可见播放 Liberate、Done 后隐藏；`flag boss:S1_millstone` 触发 S1 净化（隐藏 OVERLAY_Haze_Floor）并确保 clean[0]；已击败预置隐藏 Boss + 根须覆盖层；新增 `debugMarkSolved/debugDefeatCaptain/debugReloadPuzzles` 自检钩子。
- `--game-selftest`：新增 3 项（伤害门；老磨盘根须顺序/衰减/窗口/二轮/狂怒/Liberate 4.5s；新档→S4→宝珠→S1 谜题链→磨盘→clean[0] 全流程落盘与重载），总计 134 项；`--selftest` 23 张 / `0 failure(s)`。
- M3 风线样板完成（M3a S4 堡垒线 + 风车解放；M3b S1 谜题链 + 老磨盘 + 净化）。
- 验证：Release|x64 构建通过；`--game-selftest` 134 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`；`--game` 外景 / S4 / S1 各 6s 冒烟存活、stderr 空。

## 2026-12-21 · feat: S1 谜题链

- `combat_data.h/.cpp` + `combat.h/.cpp` + `targets.json`：`TargetDef/ReactionTarget.continuous`（强化通道每 0.1s 都发出反应事件，普通目标仍单次去重）；新增 `S1_crate`（light_crate → push，continuous），`S1_vane` 补 continuous。
- `puzzle_data.h/.cpp`：`InteractionDef.offset`（相对锚点世界偏移，S1 升降台交互落在底层升降井 (-8,0,0)）；`PuzzleRuntime`：progress/counter/sequence 统一接受 requires 依赖门控，`onInteract` 校验 requires。
- `puzzles.json`：新增 S1 谜题链——`S1_vane`（progress 0.25/击、连续通道 0.05/tick；linkedParts 联动 Shaft/Gear_A/B/C，Gear_B reverse；解开隐藏 Roots_Gear_01..03 + Roots_Shaft）、`S1_lift`（interact requires S1_vane，PART_Lift 3s 补间 + 隐藏 Roots_Lift）、`S1_crate`（progress push requires S1_lift，Crate arc 1.2s + Plate 0.5s + 隐藏 Roots_Rail）、`S1_door`（interact requires S1_crate，Door_Core 1.5s 上提 + 禁 COL）、`S1_path_open`（chain requires 四者 → flag `S1:core_open`）；新增交互 `S1_lift_interact`（offset -7）与 `S1_door_interact`。
- `session.h/.cpp`：`syncLinkedParts`（进度谜题 → linkedParts 部件值联动，每固定 tick 同步）；`reverseParts_` 使反向齿轮按负值旋转；交互点应用 offset。
- `--game-selftest`：新增 4 项（S1 数据/offset 校验；风轮进度联动与 requires 门控；升降台→木箱→压板→核心门→chain 效果链；continuous 通道 25 次 vs 普通 1 次），总计 130 项。
- 验证：Release|x64 构建通过；`--game-selftest` 130 PASS / `0 failure(s)`。

## 2026-12-21 · feat: 风车外景解放（M3a 完成）

- `session.h/.cpp`：`applyOrbCleanState`（拥有风/水/火宝珠 → 外景 `clean_[0..2]` 对应置解放：OVERLAY_* 隐藏、SEAL 点亮、可动件启动）；init / 场景切换 / `grantOrb` 同步调用；游戏模式 `angleWindmill_`（clean[0] 0.65 rad/s）、`angleWatermill_`（clean[1] 0.55）、`angleVane_`（0.35）随时间推进；新增 `buildingClean/windmillAngle` 调试钩子。
- `--game-selftest`：新增 1 项（风之宝珠 → clean[0] + `applyFrameState` + 读档保持），总计 126 项。
- M3a 验收点：S4 敌人 FSM / Knight 盾挡 / 风铃之门序列 / E 交互与宝珠日记 / 演出系统 / 队长信使长战 / 风车外景解放全部完成。
- 验证：Release|x64 构建通过；`--game-selftest` 126 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`。

## 2026-12-21 · feat: 队长信使长长战

- `combat_data.h/.cpp` + `enemies.json`：新增 `BossDef`（`boss` 块：template / triggerAnchor / triggerRadius / intro·end 演出 / phaseThreshold / defeatCaptain·Flag / 近战·冲刺·召唤参数）；`CaptainMessenger` 配 HP20、50% 二阶段、Skill_Charge 冲刺（前摇 1s + 12m/s×0.6s）、Skill_Summon 2 只预备 Shade（CD 12s）。
- 新增 `boss.h/.cpp`：`BossRuntime`——Dormant→Intro→Combat→Phase2→Defeated→Outro→Done 阶段机（预留 Shield/Window/Window2 供守护者）；触发半径进入 Intro 演出；近战弧 / 冲刺前摇+位移+命中（每次冲刺一次）/ 召唤休眠 actor 激活 / 50% 破甲事件；输出 BossEvent（StartCinematic / ArmorOff / Defeat / Toast / ActivateSummon / ChargeTelegraph）。
- `scenes.json`：S4 新增 2 个 `role=summon` 的 Shade 预备 actor（休眠，锚点复用 ANCHOR_enemy_captain_01，激活时由 BossRuntime 布置环形站位）；`world.cpp` 允许 role=summon。
- `session.h/.cpp`：`syncBossScene` 构建 Boss 配置（触发锚点 / 召唤位 / 已击败预置）、固定 tick 中 `boss_.tick` + `applyBossEvents`（演出 / 破甲隐藏 actor OVERLAY_* / defeatedCaptains 写档 / 冲刺地面光带预警 VFX）；`finishCinematic` 通知 Boss 推进；`updateActiveActors` 支持 Boss clip（Move_loop / Attack_Slash / Skill_Charge / Skill_Summon）与休眠隐藏 / Death clip 播放；重生重置 Boss（已击败保持隐藏）。
- `texts.json`：新增 `toast.captain_armor_off`。
- `--game-selftest`：新增 4 项（触发→Intro→Combat；冲刺预警+位移+命中 travel≈7.2m；50% 破甲+召唤 2 只；击败 Defeat+End 演出→Done），总计 125 项。
- 验证：Release|x64 构建通过；`--game-selftest` 125 PASS / `0 failure(s)`。

## 2026-12-21 · feat: 演出系统（cinematic）

- 新增 `cinematic.h/.cpp`：`CinematicRuntime`——多镜头时间线（pos/lookAt/moveIn 推近/hold/字幕 textDelay）、`tick` 自然结束、`skip` 跳过、`frame()` 输出 `{camPos, lookAt, subtitle, letterbox}` 纯数据。
- `texts.h/.cpp` + `texts.json`：`cinematics[]`（id / scene / skippable / letterbox / shots / endEffects）解析与文本 key 校验；新增 `S4_captain_intro` / `S4_captain_end`（endEffects：隐藏 `OVERLAY_Crystals_Orb` + flag `boss:S4_captain`）/ `S1_millstone_intro` / `S1_millstone_end`（flag `boss:S1_millstone`）。
- `session.h/.cpp`：`startCinematic`（解析当前场景锚点）/`finishCinematic`（应用 endEffects）；演出期间世界冻结（跳过战斗/玩家固定步）、E/空格跳过、Esc 暂停冻结时间线、禁止场景切换；`syncCamera` 按 camPos/lookAt 换算 target/yaw/pitch/dist 绕过碰撞；`cinematic` 效果 op 触发；HUD 填入 subtitle/letterbox 并在演出时清空提示与进度。
- `--game-selftest`：新增 2 项（演出时间线推进/字幕时序/推近/跳过/黑边；cinematics 加载与机位锚点 glbscan 校验），总计 121 项。
- 验证：Release|x64 构建通过；`--game-selftest` 121 PASS / `0 failure(s)`。

## 2026-12-21 · feat: E 交互与 texts.json 扩展

- `puzzles.json`：新增 `interactions`（`S4_orb_wind` 宝珠台 requiresFlag `boss:S4_captain` + grantOrb wind + 日记；`S4_diary_01` 日记）；`texts.json` 新增 `ui.diary_title` / `ui.bell_gate`。
- `session.h/.cpp`：交互点按场景解析锚点；每帧取最近可用项写 `promptText_`；固定 tick 中 `Interact(E)` 边沿执行交互（效果、`grantOrb` 幂等、日记入档 + 纸张弹窗、`solvePuzzle`）；`requiresPuzzle/requiresFlag` 门控与已取（宝珠/日记/已解谜题）去重；日记弹窗期间世界冻结、E/Esc 关闭；`grantOrb` toast 走 texts.json（`toast.orb_<orb>`）。
- `hud.h/.cpp`：`HudSnapshot` 新增 `prompt / sequenceProgress / subtitle / letterbox / diaryTitle / diaryText`；新增 E 键帽提示、右上角序列进度、纸张样式日记弹窗、演出黑边与字幕绘制。
- `--game-selftest`：新增 1 项（交互 requires 门控 / 宝珠幂等 / 日记入档与落盘）并扩展坏引用拒绝（交互锚点不存在的负向），总计 119 项。
- 验证：Release|x64 构建通过；`--game-selftest` 119 PASS / `0 failure(s)`。

## 2026-12-21 · feat: puzzles.json 底座与风铃序列门

- 新增 `texts.h/.cpp` + `资源/玩法数据/texts.json`：schema 1 字符串表（谜题提示 / toast / 日记 / 字幕），`TextData::load/has/get`。
- 新增 `puzzle_data.h/.cpp` + `资源/玩法数据/puzzles.json`：谜题（sequence / counter / progress / interact / chain）与交互 / 效果原语（partMove / hideOverlay / showOverlay / disableCol / enableCol / grantOrb / diary / toast / cinematic / flag）事务式加载；引用校验：PART/COL 经 World、steps 经 targets.json、OVERLAY 节点与交互锚点经 glbscan 扫描场景 glb、文本 key 经 texts.json、orb 经 spells。
- 新增 `puzzle.h/.cpp`：`PuzzleRuntime`——序列错序复位（resetEffects + resetTextKey toast）、progress/counter 累计、chain requires 依赖、interact、`resetUnsolved`（死亡未解复位）、`restoreScene`（已解幂等重放效果）。
- `session.h/.cpp`：启动加载 texts/puzzles；场景切换 `overlays_.clear()` + `puzzles_.load/restoreScene` + 效果应用（部件补间 `partTweens_` 1.2s、OVERLAY 显隐、COL 禁用、宝珠 / 日记 / flag 写档）；反应事件先交谜题运行时再应用效果；死亡 `resetUnsolved`；新增 `debugApplyPuzzleEffect/overlayHidden/partValue` 调试钩子。
- `puzzles.json` 新增 `S4_bell_gate`（01→02→03 风铃序列 → 隐藏 `OVERLAY_Roots_Gate` + `PART_Gate_Inner` 1.2s 上提 + 禁 `COL_PART_Gate_Inner`）。
- `--game-selftest` 新增 5 项（texts/puzzles 加载校验、序列正确/错序复位、死亡复位与 restore 幂等、会话三效果应用、坏引用拒绝），总计 118 项。
- 验证：Release|x64 构建通过；`--game-selftest` 118 PASS / `0 failure(s)`。

## 2026-12-21 · feat: Knight 盾挡与风破盾

- `combat_data.h/.cpp` + `enemies.json`：新增 `EnemyShieldDef`（`shield` 块：frontAngleDeg / blocks），Knight 正面挡 water/fire。
- `combat.h/.cpp`：`EnemyHitEvent.blocked`；`hitActorWithSpell` 增加入射方向参数——Knight 未硬直时正面 60° 内水/火命中免伤免状态并发出 blocked 事件；风照常命中并施加 `wind_stagger` 破盾（硬直期间盾失效）；背面命中不受影响。
- `session.cpp`：blocked 事件在盾面溅橙白火花粒（无受击闪白 / Hurt 动画）。
- `--game-selftest`：新增 2 项（正面挡水火 + 风破盾后开放；背面受伤）；两处既有 M2 Knight 用例改为背向玩家以继续验证伤害/状态，总计 113 项。
- 验证：Release|x64 构建通过；`--game-selftest` 113 PASS / `0 failure(s)`。

## 2026-12-21 · feat: 敌人 FSM 底座

- 新增 `ai.h/.cpp`：纯逻辑 `AiRuntime`——Idle / Patrol / Chase / Attack / Hurt / Dead；巡逻点循环、发现半径 8m、追击速度 × `speedMultiplier`（硬直 0 / 湿 0.7）、前摇 0.8s 命中帧发出 `AiAttackEvent`、离出生点 >12m leash 回巡逻、休眠 summon 不行动；`AiQuery` 由会话绑定碰撞 / 地面查询。
- `actor.h/.cpp`：`ActorSpawn.dormant`、`ActorRuntime::setPose/setDormant/dormant`（休眠不算存活、重生恢复初始位置 / 朝向 / 休眠）。
- `combat.h/.cpp`：新增 `tryEnemyHitPlayer`（走玩家无敌 / 击退 / 死亡判定）。
- `combat_data.h/.cpp` + `enemies.json`：`EnemyAiDef`（moveSpeed / patrolSpeed / detectRadius / attackRange / windup / recover / cooldown / attackDamageHalf / leashRadius），Knight / Shade 参数外置。
- `session.h/.cpp`：固定 tick 顺序 `combat_.tick → ai_.tick → 攻击命中请求 → player_.step`；`updateActiveActors` 从 `ActorRuntime` 取 pos/yaw 写蒙皮实例并按 FSM 状态选 clip（Move_loop / Attack_Slash / Idle_loop）；Shade 静态资产经 `ItemVisual::usePlace` 跟随 pos 并 z 正弦飘动；`scene.h/.cpp` `ItemVisual` 新增 `usePlace/place/yaw`。
- `--game-selftest` 新增 6 项（巡逻循环 / 发现追击与攻击事件 / 湿减速与硬直停止 / leash / 休眠激活与重生 / Shade 移动后接触伤害），总计 111 项。
- 验证：Release|x64 构建通过；`--game-selftest` 111 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`。

## 2026-12-21 · fix: M2 数据重复小修

- `combat_data.h/.cpp`：新增 `CombatData::variantsOf(kind)`，从 `enemies.json` 读取 Shade 三变体节点名；`session.cpp` 的 `syncCombatScene` / `applyFrameState` 不再硬编码 `Shade_Body*` 列表。
- `session.cpp`：移除 `update` 内的二次 `dt` 钳制（统一由 `main.cpp` 钳制 ≤0.1s）；`main.cpp` 游戏模式不再写入 ViewerState 的 `showEnemies/charAuto/charFollow/showCharacter` 残留字段（只同步相机）。
- 验证：Release|x64 构建通过；`--game-selftest` 105 PASS / `0 failure(s)`。

## 2026-12-21 · feat: 最小 VFX、HUD 与 Shade 静态三变体（M2 完成）

- `scene.h/.cpp`：`FrameState` 新增默认空的 `glowSprites`（独立加法点精灵，不占 16 灯槽）与 `itemVisuals`（逐资产/逐节点显隐与 alpha）；`drawGlowPass` 合并绘制灯光与 glowSprites，`resolveItem` 应用 ItemVisual；默认空 → 查看器与 `--selftest` 23 图不变。
- 新增 `hud.h/.cpp`：`HudSnapshot` + ImDrawList HUD——生命心（支持半心）、三系元素与宝珠解锁状态、施法冷却环、蓄力/通道条、受击红边、渐黑、暂停、toast 与操作提示；`session.drawHud` 改为构造快照调用 `game::drawHud`。
- `session.h/.cpp`：弹体 + 拖尾 / 通道前端光点 / 命中粒子（`vfxParticles_`）写入 `glowSprites`；敌人受击 0.15s 白色闪白（nodeTint）；`Shade` 改为 `loadGlb` 静态加载三变体，按堡垒 `element` 用 `ItemVisual` 只显示对应节点（死亡隐藏）；场景切换 / 重生清理 VFX、闪白与着色。
- `ThreeTower.vcxproj` 登记 `hud.h/.cpp`。
- 验证：Release|x64 构建通过；`--game-selftest` 105 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`；`--game` 外景与 S4 室内各 5s 冒烟存活、stderr 空（Shade 静态加载成功）。

## 2026-12-21 · feat: 元素反应事件驱动部件与着色

- `session.h/.cpp`：`handleReactionEvent` 分派——`ring` 对风铃部件施加 0.35s 摆动脉冲（`partPulses_` 固定 tick 衰减并 `setPartValue` 同步渲染与碰撞）、`turn` 对风轮累进旋转（+0.25 封顶 1）、`burn` 给干草部件加橙红 tint/emissive、`light`/`fan_flame` 给火盆加暖色高亮、`extinguish` 清除（新增 `clearNodeStyle(key)`）；场景切换与重生清空脉冲。M2 仅幂等演示，不解门、不记谜题序列。
- `--game-selftest` 新增 1 项（ring/turn 目标部件须为 rotate 运动），总计 105 项。
- 验证：Release|x64 构建通过；`--game-selftest` 105 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`；`--game` S4 冒烟 5s 存活、stderr 空。

## 2026-12-21 · feat: 战斗运行时接入游戏会话

- `player.h/.cpp`：`PlayerInput.speedOverride` 支持翻滚等速度覆盖（翻滚 10 m/s = 4m / 0.4s）。
- `session.h/.cpp`：接入 `CombatRuntime`——每固定 tick 构建 `CombatTickInput`（相机前向瞄准、移动意图、宝珠掩码）与 `CombatQuery`（室内 COL 线段命中 / 室外地形射线）；翻滚覆盖玩家移动与速度、击退叠加水平位移；`hpHalf_` 与战斗状态同步；玩家死亡与坠落统一走 `triggerRespawn`（重置敌人与动画）；`applySceneSwitch` 构建当前场景 `ActorSpawn` 与 `targets.json` 反应目标（锚点位置 + extrasSize 半尺寸）并重置敌人动画；敌人受击播放 `Hurt`、死亡播放 `Death`（无死亡动画则隐藏），`Hurt` 播完回 `Idle_loop`。
- 验证：Release|x64 构建通过；`--game-selftest` 104 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`；`--game` 外景与 S4 室内各 5s 冒烟存活、stderr 空。

## 2026-12-21 · feat: 纯逻辑战斗核心（ActorRuntime + CombatRuntime）

- 新增 `actor.h/.cpp`：`ActorRuntime` 管理敌人 HP、Shade 按命中次数（本系 1 次 / 非本系 2 次，三变体节点名）、元素状态（硬直 / 水湿减速 0.7x / 灼烧 DoT 3×0.5 心）、wet 阻断与熄灭灼烧、接触伤害冷却、`resetAfterRespawn`。
- 新增 `combat.h/.cpp`：`CombatRuntime` 纯 CPU 实现——基础施法弹体（扫掠最近命中：世界/地形/敌人球体/反应目标 AABB、溅射、状态施加）、强化蓄力通道（宝珠门控、1.2s 蓄力、早松取消、25 tick 锥形伤害、单次通道反应目标去重、3s 冷却）、元素切换、翻滚（4m/0.4s/0.4s 无敌/0.8s 冷却）、受击 1s 无敌 + 击退、死亡判定、反应事件与敌人受击事件队列。
- `ThreeTower.vcxproj` 登记新源文件；`--game-selftest` 新增 11 项 headless 战斗核心断言，总计 104 项。
- 验证：Release|x64 构建通过；`--game-selftest` 104 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`。

## 2026-12-21 · feat: 统一固定步长、存档 v2 半心与进度/部件 API

- `save.h/.cpp`：存档升级 v2（`hpHalf` 半心单位 1..20，可精确表示 0.5 心）；读 v1 档自动迁移（`hp` 心 ×2 夹到 1..10）；写档始终输出 v2。
- `session.h/.cpp`：接入 `InputState`（Esc 暂停 / F2 调试宝珠 / 移动轴 / 跳跃边沿），暂停与渐黑期间丢弃边沿；固定步长循环统一推进玩家并保留 accumulator 余量（去掉 `steps>=6` 清零）；`hp_` 改 `hpHalf_`（上限取自 `player.json`）；`applyFrameState` 统一驱动 `clean/corrupt/tideLevel/angle*`；新增 `grantOrb/hasOrb/saveNow/debugGrantAllOrbs/setPartValue/setPartEnabled/setBuildingClean/setFortressCorrupt/setTideLevel`；`setPartValue` 同步 `partPoses_` 与 `COL_PART_*`；`init` 加载 `CombatData`。
- `--game-selftest`：更新存档断言到 v2 并新增 3 项（v1→v2 迁移、奇数半心往返、宝珠进度 API 幂等写档与 F2 全宝珠），总计 93 项。
- 验证：Release|x64 构建通过；`--game-selftest` 93 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`；`--game` 外景与 S4 室内各 5s 冒烟存活、stderr 空。

## 2026-12-21 · feat: M2 数据 / 输入 / 查询底座

- `magic.h/.cpp`：`SpellCastDef` 新增 `projectileSpeed/projectileRadius/impactRadius/coneAngleDeg/damagePerTick`；解析 reaction `constraints` 与 combo `direction/effects`；新增 `actionVocabulary` 词表并校验 spell effects / reaction actions / combo effects；`spells.json` 基础法术补投射物参数、强化补 `damagePerTick`（0.125/0.25/0.25）并把 effects 统一为规范词；`reactions.json` 词表扩充 7 个效果词。
- 新增 `combat_data.h/.cpp` 与 `enemies.json` / `player.json` / `targets.json`：敌人参数（Knight HP4、Shade 命中次数 1/2 + 三变体、CaptainMessenger HP20 等）、玩家半心/翻滚/受击/击退参数、M2 反应演示目标表（S4 风铃 / S1 风轮 / S3 干草 / S6 火盆）；`scenes.json` 给 S4–S6 加 `element` 并把 Shade actor 改为 `Shade.glb`；`world` 解析 `element`。
- 新增 `input.h/.cpp`：`InputState` 10 个 Action 的 held/pressed/released 边沿锁存（跨帧保留到 `consumeEdges`）、WASD 移动轴、暂停/渐黑屏蔽；`session` 暂跳过 Shade 蒙皮加载。
- `collision` 新增 `RayHit` / `raycastHit` / `segmentHit` / `overlapSphere` / `setPartEnabled`（按 part 禁用动态 `COL_PART_*`）；`terrain` 新增高度场 `raycast`（0.25m 步进 + 8 次二分）。
- `ThreeTower.vcxproj` 登记新源文件；`--game-selftest` 新增 13 项（数据扩展 / 负向 / targets 锚点部件扫描 / 输入边沿 / 碰撞与地形查询），总计 90 项。
- 验证：Release|x64 构建通过；`--game-selftest` 90 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`。

## 2026-12-21 · 修复：渲染资源释放、蒙皮解析缓存与 sceneGroup 数据驱动

- `scene.cpp/.h`：`loadGlb` 增加显式 `sceneGroup` 参数，删除按 6 个固定资产名硬编码映射（改由 `scenes.json` 驱动，B13）。
- `scene.cpp/.h`：新增 `SceneRenderer::releaseScene(Scene&)` 释放 item VAO / 纹理 / jointTex；`shutdown()` 释放蒙皮缓存纹理（B7）。
- `scene.cpp/.h`：`loadSkinned` 拆为按路径缓存的解析（`getSkinnedAsset`：骨架 / clips / 网格 CPU 数据 / 共享纹理）与实例化（实例仍独占 GPU 缓冲与 joint palette）；同 glb 多 actor 不再重复解析（B7）。
- `main.cpp` / `session.cpp`：接线新签名与退出前 `releaseScene`。
- 验证：Release|x64 构建通过；`--game-selftest` 77 PASS / `0 failure(s)`；`--selftest` 23 张 / `0 failure(s)`，22/23 与基线逐字节一致（`view_ui` 仅帧率文字）；S4 室内冒烟 6s 存活、stderr 空、共享 glb 只解析一次。

## 2026-12-21 · 修复：玩法基线 bug 一批（存档/相机/提示/懒加载/数值安全/地形）

- `session.cpp`：`--new` / `--spawn` 启动立即原子覆盖旧存档（B1）；首次进入外景也按出生朝向初始化相机，去掉 `hadSceneSwitch_` 门控（B2）；`saveNotice_` 改为 6s 超时且成功写档即清空，toast 按优先级显示使死亡提示不被自动存档覆盖（B3）；室内场景加载推迟到渐黑中点，加载前用 `glbscan` 预校验锚点、失败进入 5s 重试冷却，杜绝重复 `loadGlb` 追加资源（B4）。
- `save.cpp` / `world.cpp`：JSON 数值先做有限性与范围检查再转 int，拒绝 `1e300` 等极端值（B5）；`sceneGroup` 要求精确整数；`PartStates::setValue` 夹紧 `[0,1]` 并注明 arc 圆心约定（B6）。
- `collision.cpp`：退化三角形返回最近顶点、推离方向跳过零法线（B8）。
- `player.h/.cpp`：地形模式走出悬崖（单步落差 > 0.45m）进入下落而非瞬移贴地；空中落在 >42° 陡坡不能站立，防止借跳跃吸附爬坡（B14）。
- 文档：修正 M4 浮桥 `+0.40m` 复制残留为 parts.json 的 `maxDist 3.32`；统一 `--game-selftest` 计数为 77 项。
- `--game-selftest` 新增 7 项回归：悬崖下落、陡坡落地、`setValue` 夹紧、极端 version/hp 拒绝、`--new`/`--spawn` 覆盖旧档。
- 验证：Release|x64 构建通过；`--game-selftest` 77 PASS / `0 failure(s)`；`--selftest selftest_shots_new` 23 张 / `0 failure(s)`。

## 2026-12-21 · M2 校验加强：拒绝无效法术配置

- `代码/ThreeTower/src/game/magic.cpp`：基础法术伤害必须为数值（强化伤害仍可为 `null`）；法术的 `appliesStatus` 必须引用同元素状态。
- `--game-selftest` 用临时数据副本新增 2 项负向断言：拒绝基础伤害 `null`、拒绝水法引用火状态；原始强化伤害 `null` 仍加载通过。自检总计 69 项。
- 验证：MSBuild `Release|x64` 通过、0 警告 / 0 错误；`--game-selftest` 69 PASS / `0 failure(s)`；`--selftest selftest_shots` 23 张 / `0 failure(s)`。

## 2026-12-21 · 修复：显式户外出生点越界

- `代码/ThreeTower/src/game/player.cpp`：`PlayerController::resetAt` 在室外模式将 X/Y 夹取到地形安全边界并重采样高度；室内网格地面模式仍保留锚点位置。
- `--game-selftest` 新增 `resetAt` 越界回归，验证坐标 / 地形高度 / 朝向；玩法自检总计 67 项。
- 验证：MSBuild `Release|x64` 通过、0 警告 / 0 错误；`--game-selftest` 67 PASS / `0 failure(s)`；`--selftest selftest_shots` 23 张 / `0 failure(s)`。

## 2026-12-21 · 修复：Windows 存档覆盖原子替换

- `代码/ThreeTower/src/game/save.cpp`：Windows 改用同目录临时文件 + `MoveFileExW(MOVEFILE_REPLACE_EXISTING | MOVEFILE_WRITE_THROUGH)` 替换现有存档；移除「先删除旧档再重命名」的回退，替换失败时保留旧档。
- `--game-selftest` 增加覆盖已有存档的读回断言，以及 Windows 替换失败时旧档仍可读的锁文件回归；当前总计 66 项。
- 验证：MSBuild `Release|x64` 通过、0 警告 / 0 错误；`--game-selftest` 66 PASS / `0 failure(s)`；`--selftest selftest_shots` 23 张 / `0 failure(s)`。

## 2026-12-21 · M2 数据基线：魔法 / 元素反应表加载与校验

- 新增 `资源/玩法数据/spells.json` 与 `reactions.json`：外置三元素基础 / 强化参数、状态、对象反应和两条组合规则；未定义的强化伤害、弹速、锥角、燃烧间隔保持待定，避免编造数值。
- 新增 `代码/ThreeTower/src/game/magic.h/.cpp`：解析并校验 schema 版本、三元素 / 宝珠映射、施法数值、状态引用、反应动作词表与组合规则；`GameSession::init` 启动时加载，配置无效即失败。
- `--game-selftest` 增加 3 组 M2 数据断言（参数、元素状态、反应 / 组合），总计 64 项；**本步仅完成参数数据与加载校验，施法、战斗状态和 VFX 仍未接入**。
- 同步 `docs/项目现状.md`、`docs/下一步开发计划.md`、`docs/玩法开发说明.md` 与本工程 README；更正室内场景懒加载、点光上限及自检数量的陈旧说明。
- 验证：MSBuild `Release|x64` 通过、0 警告 / 0 错误；`--game-selftest` 64 PASS / `0 failure(s)`；`--selftest selftest_shots` 23 张 / `0 failure(s)`；独立 C++20 加载器检查 3 spells / 3 statuses / 10 reactions / 2 combos PASS。

## 2026-12-21 · 修复：主角 Walk/Run 动画停在末帧

- `代码/ThreeTower/src/scene.cpp`：Nexo 的 `Idle / Walk / Run` 在加载后显式标记为循环 clip（不再依赖 `*_loop` 命名），修复查看器持续移动超过 clip 时长后动画停在末帧、位置仍变化的问题。
- `代码/ThreeTower/src/main.cpp`：`--selftest` 增加主角循环标志断言与 Walk/Run 超过两个时长周期的播放回归检查（不删除旧断言与截图）。
- 同步 `代码/ThreeTower/README.md`、`docs/项目现状.md`。
- 验证：MSBuild `Release|x64` 通过无警告；`--selftest selftest_shots` 23 张截图 / 106 PASS / `0 failure(s)`（与旧图逐像素对比 22/23 一致，`view_ui` 仅帧率文字差异）；`--game-selftest` 61 PASS / `0 failure(s)`；无参数启动 `ThreeTower.exe` 实测按住 `W` 超过 2.4s、`Shift+W` 超过 2.4s，角色行走/奔跑姿势持续循环不冻结。

## 2026-12-21 · M1c 复查修复：相机避墙 / 透明排序 / 阴影

- 修复室内相机靠墙时固定 0.8m 下限可能把相机推过碰撞面的情况；射线命中后按安全距离降低有效下限。
- 透明 primitive 按静态网格局部 AABB 中心排序；对顶点半透明或覆盖层淡化的 BLEND 项跳过不透明阴影。
- 验证：MSBuild `Release|x64` 重建通过、无编译警告；`--game-selftest` 61 PASS / `0 failure(s)`（含近墙相机距离回归）；`--selftest` 23 张截图、`0 failure(s)`，与现有基线逐像素一致。

## 2026-12-21 · M1c：渲染补齐（透明 / 逐节点覆盖层 / 室内光照 / 灯上限 16）

- 透明：`scene` 读取 glTF `alphaMode`（OPAQUE / MASK / BLEND）并保存顶点 alpha；新增 `drawTransparentPass`（按距离相机由远到近排序、不写深度、`GL_SRC_ALPHA, GL_ONE_MINUS_SRC_ALPHA`，不投影阴影）；仅当顶点 alpha < 0.999 或覆盖层透明度被调低时走透明 pass，alpha=1 的 BLEND（敌人 `M_Corrupt` 等）仍走不透明 pass，避免排序/阴影回归。
- 逐节点覆盖层：`Scene::overlayNodes` + `DrawItem::overlayNode` + `FrameState.overlayAlpha`；新增 `OverlayState`（精确节点优先于最长前缀；`setHidden` / `setAlpha` / `setGroupHidden` / `setGroupAlpha` / `apply`），`GameSession` 每帧写入 `FrameState`（`OVERLAY_Haze_Floor` 可单独调 alpha，室内 53 个 `OVERLAY_*` 可逐组或逐根须隐藏）。
- 光照与材质：`kMaxPointLights` 8 → 16（shader `uLightPos[16]`）；`scenes.json` 新增每场景 `lighting` preset（`sunScale/skyScale/groundScale/fogScale/fogDensity/shadows`），`GameSession::applyFrameState` 应用室内预设与 7 盏 `ANCHOR_light_*` 点光（S1–S3 关太阳阴影，S4–S6 半露天保留）；shader 新增 `uFogDensity`、`uAlphaMode`、`uOverlayAlpha`、`uTint`、`uEmissive`（`FrameState.nodeTints` + `GameSession::setNodeStyle` 支持按节点名 / 资产 id / Actor id 设 tint 与自发光）；`BoundAnchor` 也保存 extras。
- 室内相机：`CollisionWorld::raycast`（Möller–Trumbore）供室内跟随相机防穿墙（解决 S2 入口等相机落在墙外的问题）。
- 验证：MSBuild `Release|x64` 通过无警告；`--game-selftest` 60 PASS / `0 failure(s)`（新增 7 项：53 室内 `OVERLAY_*` 全为 BLEND、6 场景×7 灯锚点 42 个 extras 有效、光照预设、`OverlayState` 精确/前缀覆盖与 `apply`、灯上限 16、室内相机射线命中/抬升后穿透）；`--selftest selftest_shots` 23 张 / `0 failure(s)`，与 M1b 旧图逐像素对比 22/23 完全一致（`view_ui` 仅帧率文字差异）；`--game` 截图验证 S1–S6 室内与室外（存档恢复至各场景 checkpoint）：S1 齿轮/风轮可见、S2 室内可见、S3 螺旋坡与暖光可见、S4–S6 外院/卫兵/火盆与 7 灯正常、stderr 为空。

## 2026-12-21 · M1b：COL 碰撞 / 场景框架 / 存档骨架

- 新增 `代码/ThreeTower/src/game/`：`collision`（`COL_*` 三角网格保留、XY 投影地面查询识别楼梯/坡道而非节点 AABB、3 球近似胶囊 vs 三角推离、`COL_PART_*` 随 `PART_*` 变换同步）、`world`（`scenes.json` / `parts.json` 数据加载与启动校验、Actor 列表与按稳定 id 的覆盖层开关、`PartStates` 位姿计算、`FadeController` 0.35s×2 渐黑）、`save`（版本化 JSON、临时文件+rename 原子写、坏档/版本不符回退）、`glbscan`（无 GL 的 glb 元数据/锚点 extras/COL 扫描，供自检）。
- `player`：新增网格地面模式（室内地板/楼梯支撑、台阶/跌落、坡度限制、墙体/天花板推离）与室外 `COL_*` 墙体碰撞；M1a 地形行为与断言保持不变。`scene`：`DrawItem` / `SkinnedInstance` / `Anchor` 增加 sceneGroup 与 extras（size/color/intensity/radius）、保留 `COL_*` 三角与 `PART_*` 位姿、室内 `PART_*` 随数据驱动、Actors 按场景分组显隐与每实例 `overlayVisible`。`session`：懒加载 6 个室内场景（世界原点）、场景门/闸门/出口触发与 0.35s 渐黑往返、checkpoint 自动存读档、死亡/坠落回最近 checkpoint、室内 7 锚点点光与按场景更新 Actor；`main.cpp` 新增 `--new` / `--save <path>`，`--game` 不再加载村庄南侧 7 个预览敌人。
- 数据：新增 `资源/玩法数据/scenes.json`（1 外景 + 6 室内、6 扇门/闸门映射、入口/出口/检查点/日记/Actor/巡逻锚点、Actor 容量规则）与 `资源/玩法数据/parts.json`（6 个室内场景全部 55 个 `PART_*`、运动方式/轴/行程与 `COL_PART_*` 对应）。风语/潮闸/余烬岗外景只作入口；烽火塔正门因 `COL_Base` 平台占位采用 4.4m 触发半径与 −5.2m 返回偏移。
- 验证：MSBuild `Release|x64` 通过无警告；`--game-selftest` 53 PASS / `0 failure(s)`（保留 M1a 22 项，新增：场景/部件/Actor 引用与 55 部件完整性、6 室内锚点与 6 外景门闸锚点存在、锚点 extras、部件位姿、合成平地/斜坡/墙与动态碰撞、真实 S1/S4 COL、S4 楼梯坡面与闸门抬升通行、6 个外景入口可达与返回点安全、渐黑 0.35s、存档原子写/往返/坏档与版本回退）；`--selftest selftest_shots` 23 张截图 / `0 failure(s)`；`--game` 冒烟（外景新游戏、S1/S4 存档恢复含 Actor、坏档回退）各运行 5–7s 存活且 stderr 为空。
- 说明：`Shade` 静态三变体可视化生成的 Actor 延后到 M3（当前 Actor 列表已登记，`glb` 为空跳过蒙皮加载）；室内透明 `M_Corrupt` / 逐节点 `OVERLAY_*` / 完整室内光照 preset / 灯上限 16 仍按计划在 M1c 处理。

## 2026-12-19 · M1a：地形贴地与角色控制

- 新增 `代码/ThreeTower/src/game/`：`json`（轻量 JSON DOM，无第三方下载）、`terrain`（`terrain_meta.json` + 16-bit 高度图 `stbi_load_16_from_memory` + 双线性 / 法线 / 坡度 / 地标）、`player`（胶囊 r0.4×h1.7、6 m/s、跳跃 1.0m、重力 20、坡度上限 42°、土狼 0.10s、跳跃缓冲 0.12s、边界夹紧）、`session`（60Hz 固定步长、第三人称跟随相机、鼠标视角、滚轮 3–12m、高度图相机避障、`GLFW_CURSOR_DISABLED` 捕获、Esc 暂停、HUD、Nexo `Idle/Run` 手动循环）、`selftest`（`--game-selftest`）。
- `main.cpp`：新增 `--game`、`--game-selftest`、`--spawn x y`；游戏模式分支不改动默认查看器与 `--selftest` 行为；修复 C4305（`4.2` → `4.2f`）。`ThreeTower.vcxproj(.filters)` 纳入新增源文件；`.gitignore` 新增 `saves/`、`selftest_shots/`。
- 验证：MSBuild `Release|x64` 通过、无警告；`--game-selftest` 22 PASS / `0 failure(s)`（已知点高程 delta ≤0.001m、行走 6.00m/1s 贴地、跳跃顶点 1.001m、坡度阻挡、边界夹紧）；`--selftest selftest_shots` 23 张截图 / 103 PASS / `0 failure(s)`；`--game --spawn -45 20` 冒烟运行 5s 无崩溃、stderr 为空。
- 同步：`代码/ThreeTower/README.md`、`docs/项目现状.md`。

## 2026-12-19 · 开工前评审与决策落地

- 新增 `docs/开工前评审纪要.md`：基线与资产实测（`--selftest` 23 图 / 103 PASS / 0 FAIL；地形高度 11 点对齐）、渲染/架构/玩法/美术/工程缺口清单、外部参考，以及已确认决策 D1–D6。
- 重写 `docs/下一步开发计划.md`：按 D1（堡垒试炼/队长/宝珠全部在 S4–S6 室内，外景只作入口）重排 M1a/M1b/M1c/M2–M7；VFX 最小系统提前到 M2；补充 `--game` / `--game-selftest` 验收与存档规格。
- 同步 `docs/README.md`（登记评审纪要）、`docs/项目现状.md`（新增评审状态行）、`docs/玩法开发说明.md`（§4 注记外景试炼锚点为遗留）、`AGENTS.md`（仓库体积说明改为实际约 499MB 并提示不再提交大体积文件）。
- 验证：仅文档变更，未改源码与资产；构建与 `--selftest` 行为不变。

## 2026-12-18 · 文档整理与交接准备

- 建立 `docs/` 目录：新增 `docs/README.md`（文档索引）、`docs/项目现状.md`、`docs/下一步开发计划.md`、`docs/交接说明_队友B.md`、`docs/CHANGELOG.md`。
- 移动 `玩法开发说明（给人看的）.md` → `docs/玩法开发说明.md`（正文未改）；归档 `scripts/TASK_S3_stair_planA.md`、`scripts/TASK_enemy_stageB_multiskin.md` → `docs/archive/`。
- 删除根目录 `阅读文件夹.miora`、`第二回话（人物）.miora`（AI 画布元数据）与 `资源/模型/未命名.blend`（孤立草稿）；`.gitignore` 增加 `*.miora`。
- 新增根 `AGENTS.md`（项目约定 + git 使用规则 + subagent 使用规则）。
- 重写根 `README.md` 为项目总入口；修正 `PROGRESS.md`、`OPENGL_AI接入规范.md`（仅 2 处路径引用）、`敌人与Boss建模需求.md`（路径引用）、`代码/ThreeTower/README.md`（状态同步）中的失效引用。
- 验证：仅文档 / 忽略规则变更，未改源码与资产；构建与 `--selftest` 行为不变。

## 2026-12-18 · 引擎多蒙皮接入完成

- `代码/ThreeTower` 支持每实例独立骨架 / TBO 的多蒙皮：加载 7 个敌人 `_anim.glb`（44 clip），`play()` / `updateSkinned()` / `poseSkinned()`，`ANCHOR_*` 随骨骼更新；`--selftest` 23 张截图全部 PASS（新增敌人攻击姿势截图）。
- 记录：`代码/ThreeTower/README.md`、`OPENGL_AI接入规范.md` §26 顶部接入状态。

## 2026-12-18 · 敌人阶段 A + B 资产交付

- 阶段 A：8 个静态 glb 全部完成（`Knight`、`Shade`、三队长 `CaptainMessenger/Warden/Nightwatch`、三 Boss `Millstone/Sludge/AshGuard`），见规范 §17–§24。
- 阶段 B：7 个蒙皮 glb `export/<EnemyID>_anim.glb` 交付（44 clip，30fps LINEAR、原地无位移），见规范 §25–§26；`Shade` 无蒙皮。
- 记录：`scripts/PROGRESS.md`、`export/<ID>_export_report.txt`、`deliver/*/README.md`。

## 2026-12-17 · 室内场景 S1–S6 全部完成

- S3 烽火塔、S5 潮闸堡、S6 余烬岗室内完成并验收（10/10），至此 S1–S6 六个 `scene_*.glb` 全部交付；S3 按方案 A 修正塔顶楼梯口，S2/S4/S6 完成人形尺度修正。
- 记录：`OPENGL_AI接入规范.md` §11–§16、`scripts/PROGRESS.md`。

## 2026-12-15 · 外部资产与引擎查看器完成

- 外部 9 个 glb（地形 / 草地 / 河面 / 三座建筑 / 三座堡垒）+ 主角 Nexo 完成；`代码/ThreeTower` 查看器实现光照 / 阴影 / HDR Bloom / 风摆 / 河流 / 状态切换 / `--selftest`。
- 提交 `8f8d835 修改`。

## 2026-12-13 · 项目启动

- 初始提交 `c29598e`、`393bdb9 初步修改`；故事稿 v0.2、玩法设计 v0.2 定稿。

## 2026-12-18 · 交接提交

- `d4e3ebc 交接`：打包全部模型、脚本、规范、引擎代码与文档，交给队友 B 做玩法实现。

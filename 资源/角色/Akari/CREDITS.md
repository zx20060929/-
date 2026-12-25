# 主角 Akari 资产来源与许可（`资源/角色/Akari/`）

`akari.glb` 由 `scripts/merge_akari_anim.py` 从本地参考项目 `D:\game\A_Broom_Journey\majo-no-tabitabi\assets\models\`
合并生成（角色本体 + 共享人形动画库 + 女主姿态修正），仅保留本作需要的 14 个 clip。

| 组成部分 | 来源 | 作者 | 许可 |
|---|---|---|---|
| 角色网格 / 贴图（`chars/char_akari_miko.glb`，旅行魔女装） | majo-no-tabitabi 原创（雕塑、服装与贴图图集） | 项目原创（`tools/sculpt/figure`、`tools/costume/witch-traveller.mjs`、`witch-hat.mjs`、`wardrobe-build.mjs`） | 原创 + 下述 CC0 素材 |
| 骨架（含 `J_Sec_*` 次级骨） | pixiv VRoid `HairSample_Female` | pixiv Inc.（VRoid Project） | CC0 1.0 |
| 布料纹样细节 | Poly Haven：Poly Wool Herringbone / Rough Linen（colormass、Rico Cilliers）、Brown Leather（Rob Tuytel） | Poly Haven 作者 | CC0 1.0 |
| 通用动作库（`anim_ual.glb`，本作取 8 个 clip） | Quaternius Universal Animation Library 1 + 2（Standard），由 Moonveil Miko 重定向到 VRoid 人形 | Quaternius / Moonveil Miko | CC0 1.0 |
| 原创动作库（`anim_miko.glb`，本作取 6 个 clip） | majo-no-tabitabi 原创关键帧动画（anim2 pose synthesiser） | Moonveil Miko | CC0 1.0 |
| 女主姿态修正（`heroineRotationTrack`） | majo-no-tabitabi `src/actors/heroine-motion.js`，移植进合并脚本 | Moonveil Miko | 项目原创（随 majo 许可） |
| 服装设计视觉参考 | 《魔女之旅》（Wandering Witch）中 伊蕾娜 / 灯里 的旅行魔女形象 | — | 仅作为同人风格参考，课程非商业使用，不包含原作素材 |

许可原文：

- CC0 1.0 Universal — https://creativecommons.org/publicdomain/zero/1.0/
- Poly Haven — https://polyhaven.com/license
- Quaternius UAL — https://quaternius.com/packs/universalanimationlibrary.html （包内 License.txt：CC0）

## 生成说明

- 剥离 78 个面部 morph targets（引擎不支持 morph，面部保持静态），重排 accessor / bufferView。
- 只合并 14 个 clip，输出顺序固定：`Idle / Walk / Run`（旧查看器与自检契约）→ `jump_start / jump_loop / land / hit / death / cast_fire / cast_water / cast_wind / charge_loop / charge_release / idle_fidget`。
- 按 majo `heroineRotationTrack` 对 `J_Bip_[LRC]_(UpperLeg|LowerLeg|Foot|UpperArm|LowerArm|Shoulder|Hand|Chest|UpperChest)` 的旋转关键帧做姿态修正（idle / run / jump / land / cast 模式）。
- 髋部位移按 `hipsHeight / 0.887` 缩放（Akari `hipsHeight = 0.887`，系数为 1.0）。
- 复现：`python 资源/角色/Akari/scripts/merge_akari_anim.py`（纯 stdlib，可重复运行；源目录可用 `--src` 或环境变量 `MAJO_MODELS_DIR` 覆盖）。

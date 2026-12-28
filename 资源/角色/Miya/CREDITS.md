# 米娅 `miya.glb` 来源与许可

## 基体（CC0）

- majo manifest key：`char_villager_b`（原文件 `models/chars/char_villager_b_v2.glb`，manifest 标称许可 `CC0`）。
- 选择理由：作者注明 `HairSample_Female` 女性身体，原身高约 1.535m，适合缩放为约 1.2m 的少女/娇小 NPC 米娅。
- 作者：pixiv Inc. (VRoid Project) — HairSample_Female body, AvatarSample_D hair; procedural garments (original geometry + textures, .tmp/costume generator), add-ons and conversion by Moonveil Miko
- 原始来源：https://opengameart.org/content/vroid-studio-cc0-models (VRoid sample models by pixiv Inc.; pixiv help https://vroid.pixiv.help/hc/en-us/articles/4402614652569 lists HairSample_Female and β Ver AvatarSample_1-4 (= AvatarSample_D-G) as "CC0 licensed. Copyright is waived")
- 许可：[CC0 1.0](https://creativecommons.org/publicdomain/zero/1.0/)（公有领域，无需署名；此处保留来源备查）。

## 动画（全部 CC0，逐个经 `verify_majo_manifest.verify_key` 校验）

- `idle_loop` / `idle_fold_loop` / `walk_loop` / `talk_loop` ← `anim_ual`（Quaternius (Universal Animation Library 1 + 2, Standard); retargeted to the VRoid humanoid by Moonveil Miko，CC0，来源：https://quaternius.com/packs/universalanimationlibrary.html + https://quaternius.com/packs/universalanimationlibrary2.html (License.txt in each pack: CC0)）。
- `wave` ← `anim_miko`（Moonveil Miko (original keyframed animation, anim2 pose synthesiser)，CC0，来源：original work; skeleton = VRoid humanoid node names as in anim_ual (no third-party motion data)）。

## 本项目离线修改

1. Blender 5.1 对顶点与骨骼 rest（edit_bones head/tail）做世界空间等比缩放（缩放比见 `miya_report.json`），
   骨骼 rest、蒙皮 inverse-bind 与顶点同步缩放，导出后所有节点 scale=1，蒙皮不会错位。
2. 删除全部形态键（morph targets）与基础自带动画，不写入 weights 动画通道。
3. 服装类材质（`cloth_*` / `NeckTowel`，严格排除 Face/Skin/Eye/Hair/Body）改为暖杏色与米黄色。
4. 按节点名映射挂入上述 5 个 CC0 clip 并重命名为 `idle_loop, idle_fold_loop, walk_loop, talk_loop, wave`，
   `J_Bip_C_Hips` 平移按缩放后髋高 / 0.887 缩放。

生成脚本：`tools/experience/build_miya_blender.py`、`tools/experience/build_miya.py`。

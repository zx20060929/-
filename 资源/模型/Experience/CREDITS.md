# 扫帚 / 箱子 / 木桶来源与许可（`资源/模型/Experience/`）

全部素材来自 majo-no-tabitabi `assets/manifest.json` 中许可精确为 **CC0** 的条目，
复制/缩放前均通过 `tools/experience/verify_majo_manifest.py` 的 `verify_key` 校验。
原始 glb 内的 manifest `scale` 已离线烘焙进 POSITION 与节点 translation（法线方向不变），因此游戏加载时节点缩放保持 1。

- **推箱建议**：`prop_crate_medium` 原模型是浅筐（烘焙后高约 0.18m），已一并输出备查；
  牵星线推箱建议主 Agent 使用 **`prop_crate_large.glb`**（约 1.00 × 0.67 × 0.96 m）或自行决定缩放 `prop_crate_medium.glb`。
- 引擎坐标：glTF Y-up 经 `C(x,y,z)=(x,-z,y)` 转为引擎 Z-up（glTF +Y 高度 → 引擎 +Z 高度）。

| 输出文件 | majo key | 原始路径（assets/） | 作者 | 来源 | 许可 | 本项目改动与实测包围盒 |
|---|---|---|---|---|---|---|
| `prop_broom.glb` | `prop_broom` | `models/props/prop_broom.glb` | Kay Lousberg (KayKit) | KayKit Mystery Monthly Series 5 — https://kaylousberg.itch.io/ | CC0 | manifest scale=0.60388 已烘焙进顶点与节点位移，真实包围盒 [0.3133, 1.5, 0.2944] m |
| `prop_crate_medium.glb` | `prop_crate_medium` | `models/props/prop_crate_medium.glb` | Kay Lousberg (KayKit) | KayKit Resource Bits — https://kaylousberg.itch.io/resource-bits | CC0 | manifest scale=0.40965 已烘焙进顶点与节点位移，真实包围盒 [0.7, 0.1843, 0.3731] m |
| `prop_crate_large.glb` | `prop_crate_large` | `models/refined/prop_crate_large.glb` | Kay Lousberg (KayKit) | KayKit Resource Bits — https://kaylousberg.itch.io/resource-bits | CC0 | manifest scale=0.637 已烘焙进顶点与节点位移，真实包围盒 [1.0, 0.666, 0.9623] m |
| `prop_barrel_large.glb` | `prop_barrel_large` | `models/refined/prop_barrel_large.glb` | Kay Lousberg (KayKit) | KayKit Dungeon Remastered — https://kaylousberg.itch.io/kaykit-dungeon-remastered | CC0 | manifest scale=0.55 已烘焙进顶点与节点位移，真实包围盒 [0.99, 1.1, 0.99] m |

## 后处理注记
- `prop_broom.glb` 已烘焙 KayKit 原模型 90° 旋转使长轴沿水平方向（原 glTF 竖直长轴 → 引擎水平 -Y 航向，原点在骑乘座位参考点），并清零节点平移，便于 `ItemVisual` 随角色朝向直接摆放；几何与材质未改。

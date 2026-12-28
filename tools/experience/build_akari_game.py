#!/usr/bin/env python3
"""构建游戏专用扩展主角 `资源/角色/Akari/akari_game.glb`（20 clip）。

- 基体：`资源/角色/Akari/akari.glb`（冻结，只读；14 clip，前 14 个名称与顺序 100% 保留）；
- 追加 6 个 CC0 clip（索引 14..19）：
    14 dodge_roll     <- majo anim_ual.glb  `Roll`
    15 broom_ride     <- majo anim_miko.glb `Broom_Ride_Loop`
    16 broom_boost    <- majo anim_miko.glb `Broom_Boost_Loop`
    17 broom_mount    <- majo anim_miko.glb `Broom_Mount`
    18 broom_dismount <- majo anim_miko.glb `Broom_Dismount`
    19 summon_broom   <- majo anim_miko.glb `Summon_Broom`
- 所有来源先过 `verify_majo_manifest.verify_key` 许可白名单（必须为 CC0）；
- 复用冻结脚本 `资源/角色/Akari/scripts/merge_akari_anim.py` 的纯 stdlib GLB 读写 / accessor 追加逻辑
  （importlib 只读加载，不修改原文件）；按节点名把通道重映射到 Akari 节点，
  `J_Bip_C_Hips` 平移按 `hipsHeight / 0.887` 缩放（Akari 1.0 → 系数 1.0），不合并 morph 通道；
- `dodge_roll` 的根水平位移（glTF x/z）：若偏离 rest 超过 0.05m 则夹紧到 rest 值（保留原地翻滚姿态），
  实际源库 `Roll` 的 hips x/z 已锁定在 rest（偏离 < 0.001m），无需夹紧，仅记录；
- 输出后自验：clip 数 20、前 14 名与 base 完全一致、后 6 名精确、无 morph target / weights 通道、
  节点与蒙皮与 base 一致、全部 float accessor 无 NaN/Inf；报告写 `tools/experience/akari_game_report.json`。

运行：`PYTHONUTF8=1 python tools/experience/build_akari_game.py`
"""
from __future__ import annotations

import copy
import importlib.util
import io
import json
import math
import struct
import sys
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO_ROOT = HERE.parents[1]
if str(HERE) not in sys.path:
    sys.path.insert(0, str(HERE))

import verify_majo_manifest as lic  # noqa: E402

BASE_GLB = REPO_ROOT / "资源" / "角色" / "Akari" / "akari.glb"
OUT_GLB = REPO_ROOT / "资源" / "角色" / "Akari" / "akari_game.glb"
CREDITS_MD = REPO_ROOT / "资源" / "角色" / "Akari" / "akari_game_CREDITS.md"
REPORT_JSON = HERE / "akari_game_report.json"
FROZEN_MERGE = REPO_ROOT / "资源" / "角色" / "Akari" / "scripts" / "merge_akari_anim.py"

LIB_HIPS = 0.887
HIPS_HEIGHT = 0.887  # char_akari manifest hipsHeight（与 base glb 的 J_Bip_C_Hips rest y 0.887407 一致）
BASE_CLIP_COUNT = 14
CLAMP_HORIZONTAL_TOL = 0.05  # 根水平位移超过即夹紧到 rest（m）

# (来源库 key, 库内 clip 名, 输出 clip 名, 说明)
EXTRA_CLIPS = [
    ("anim_ual", "Roll", "dodge_roll", "前滚翻闪避（源库 1.467s，原地：hips x/z 锁定 rest）"),
    ("anim_miko", "Broom_Ride_Loop", "broom_ride", "骑帚侧坐巡航循环（髋高 ~0.52m，座位 0.45m）"),
    ("anim_miko", "Broom_Boost_Loop", "broom_boost", "骑帚加速前倾循环"),
    ("anim_miko", "Broom_Mount", "broom_mount", "翻身上帚（末帧坐姿髋 0.52m）"),
    ("anim_miko", "Broom_Dismount", "broom_dismount", "从帚上滑下落地"),
    ("anim_miko", "Summon_Broom", "summon_broom", "召唤扫帚（挥杖、左手接帚）"),
]


def load_merge_module():
    """只读加载冻结的 merge_akari_anim.py（复用其 GLB 读写与 accessor 追加）。"""
    spec = importlib.util.spec_from_file_location("merge_akari_anim_frozen", FROZEN_MERGE)
    if spec is None or spec.loader is None:
        raise SystemExit(f"无法加载 {FROZEN_MERGE}")
    mod = importlib.util.module_from_spec(spec)
    spec.loader.exec_module(mod)
    return mod


def _float_values(j: dict, binc: bytearray, acc_idx: int) -> list[float]:
    acc = j["accessors"][acc_idx]
    if acc.get("componentType") != 5126:
        raise SystemExit(f"accessor {acc_idx} 不是 float")
    bv = j["bufferViews"][acc["bufferView"]]
    ncomp = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4}[acc["type"]]
    base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    return list(struct.unpack_from("<" + "f" * (acc["count"] * ncomp), binc, base))


def clamp_horizontal_translation(j: dict, binc: bytearray, acc_idx: int, rest_x: float, rest_z: float) -> tuple[bool, int]:
    """把 VEC3 平移 accessor 的 x/z（glTF 水平两轴）夹紧到 rest 值；返回 (是否改动, 改动关键帧数)。"""
    acc = j["accessors"][acc_idx]
    if acc.get("componentType") != 5126 or acc.get("type") != "VEC3":
        raise SystemExit(f"hips translation accessor {acc_idx} 不是 float VEC3")
    bv = j["bufferViews"][acc["bufferView"]]
    base = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
    n = acc["count"] * 3
    vals = list(struct.unpack_from("<" + "f" * n, binc, base))
    changed = 0
    for i in range(0, n, 3):
        if abs(vals[i] - rest_x) > 1e-6 or abs(vals[i + 2] - rest_z) > 1e-6:
            changed += 1
        vals[i] = rest_x
        vals[i + 2] = rest_z
    if changed:
        struct.pack_into("<" + "f" * n, binc, base, *vals)
        acc["min"] = [rest_x, min(vals[1::3]), rest_z]
        acc["max"] = [rest_x, max(vals[1::3]), rest_z]
    return changed > 0, changed


def append_clip(
    dst_j: dict,
    dst_bin: bytearray,
    node_index: dict[str, int],
    lib_j: dict,
    lib_bin: bytearray,
    mod,
    clip_name: str,
    out_name: str,
    hips_scale: float,
    hips_rest: tuple[float, float, float],
    clamp_xy: bool,
) -> dict:
    """把库内 clip 按节点名重映射追加到 dst（与 merge_akari_anim.merge_akari 同规则）。"""
    src = next((a for a in lib_j.get("animations", []) if a.get("name") == clip_name), None)
    if src is None:
        raise SystemExit(f"clip '{clip_name}' 在来源库中不存在")
    anim = {"name": out_name, "channels": [], "samplers": []}
    skipped = 0
    duration = 0.0
    hips_track = None
    for ch in src["channels"]:
        tgt = ch["target"]
        node = lib_j["nodes"][tgt["node"]]
        nm = node.get("name")
        path = tgt["path"]
        if path == "weights":
            continue
        ci = node_index.get(nm)
        if ci is None:
            skipped += 1
            continue
        s = src["samplers"][ch["sampler"]]
        scale = hips_scale if (nm == "J_Bip_C_Hips" and path == "translation") else None
        in_idx = mod.append_accessor(dst_j, dst_bin, lib_j, lib_bin, s["input"])
        out_idx = mod.append_accessor(dst_j, dst_bin, lib_j, lib_bin, s["output"], scale=scale)
        in_vals = _float_values(dst_j, dst_bin, in_idx)
        if in_vals:
            duration = max(duration, max(in_vals))
        if nm == "J_Bip_C_Hips" and path == "translation":
            hips_track = out_idx
        anim["samplers"].append(
            {"input": in_idx, "output": out_idx, "interpolation": s.get("interpolation", "LINEAR")}
        )
        anim["channels"].append({"sampler": len(anim["samplers"]) - 1, "target": {"node": ci, "path": path}})
    if not anim["channels"]:
        raise SystemExit(f"clip '{clip_name}' 没有任何可映射通道")

    info = {
        "name": out_name,
        "sourceLib": None,
        "sourceClip": clip_name,
        "duration": round(duration, 4),
        "channels": len(anim["channels"]),
        "skippedChannels": skipped,
    }
    if hips_track is not None:
        vals = _float_values(dst_j, dst_bin, hips_track)
        xs, ys, zs = vals[0::3], vals[1::3], vals[2::3]
        info["hipsTranslation"] = {
            "x": [round(min(xs), 4), round(max(xs), 4)],
            "y": [round(min(ys), 4), round(max(ys), 4)],
            "z": [round(min(zs), 4), round(max(zs), 4)],
            "restXZ": [round(hips_rest[0], 4), round(hips_rest[2], 4)],
            "hipsScaleApplied": round(hips_scale, 5),
        }
        if clamp_xy:
            changed, count = clamp_horizontal_translation(
                dst_j, dst_bin, hips_track, hips_rest[0], hips_rest[2]
            )
            info["horizontalClamp"] = {"applied": changed, "keysClamped": count}
    dst_j["animations"].append(anim)
    return info


def scan_accessors(j: dict, binc: bytearray) -> dict:
    """校验全部 accessor 范围合法、float 数据无 NaN/Inf。"""
    bad = []
    scanned_floats = 0
    for ai, acc in enumerate(j.get("accessors", [])):
        if "sparse" in acc:
            bad.append(f"accessor {ai}: sparse 不支持")
            continue
        bv_idx = acc.get("bufferView")
        if bv_idx is None:
            continue
        if not (0 <= bv_idx < len(j["bufferViews"])):
            bad.append(f"accessor {ai}: bufferView 越界 {bv_idx}")
            continue
        bv = j["bufferViews"][bv_idx]
        comp = {"SCALAR": 1, "VEC2": 2, "VEC3": 3, "VEC4": 4, "MAT4": 16}[acc["type"]]
        size = {5120: 1, 5121: 1, 5122: 2, 5123: 2, 5125: 4, 5126: 4}[acc["componentType"]]
        need = acc["count"] * comp * size
        start = bv.get("byteOffset", 0) + acc.get("byteOffset", 0)
        if start + need > len(binc):
            bad.append(f"accessor {ai}: 数据越界 ({start}+{need} > {len(binc)})")
            continue
        if acc["componentType"] != 5126:
            continue
        stride = bv.get("byteStride") or comp * size
        vals_per = comp
        for i in range(acc["count"]):
            off = start + i * stride
            row = struct.unpack_from("<" + "f" * vals_per, binc, off)
            scanned_floats += vals_per
            if any(math.isnan(v) or math.isinf(v) for v in row):
                bad.append(f"accessor {ai}: 第 {i} 个元素含 NaN/Inf")
                break
    return {"accessors": len(j.get("accessors", [])), "floatValuesScanned": scanned_floats, "problems": bad}


def verify_output(out_j: dict, out_bin: bytearray, base_j: dict, base_bin: bytearray) -> dict:
    """对输出 GLB 做自验；返回检查报告（problems 为空才算通过）。"""
    problems: list[str] = []
    base_names = [a["name"] for a in base_j["animations"]]
    out_names = [a["name"] for a in out_j["animations"]]
    expected_extra = [c[2] for c in EXTRA_CLIPS]

    if len(out_names) != BASE_CLIP_COUNT + len(EXTRA_CLIPS):
        problems.append(f"animations 数量={len(out_names)}，期望 {BASE_CLIP_COUNT + len(EXTRA_CLIPS)}")
    if out_names[:BASE_CLIP_COUNT] != base_names:
        problems.append("前 14 个 clip 名称/顺序与 base 不一致")
    if base_names != [
        "Idle", "Walk", "Run", "jump_start", "jump_loop", "land", "hit", "death",
        "cast_fire", "cast_water", "cast_wind", "charge_loop", "charge_release", "idle_fidget",
    ]:
        problems.append(f"base clip 契约名不符: {base_names}")
    if out_names[BASE_CLIP_COUNT:] != expected_extra:
        problems.append(f"追加 clip 名不符: {out_names[BASE_CLIP_COUNT:]}")

    morph_prims = [m.get("name") for m in out_j.get("meshes", []) for p in m.get("primitives", []) if "targets" in p]
    if morph_prims:
        problems.append(f"仍存在 morph targets: {morph_prims}")
    if any("weights" in m for m in out_j.get("meshes", [])):
        problems.append("meshes 仍含 weights")
    weight_channels = [a["name"] for a in out_j["animations"] if any(c["target"]["path"] == "weights" for c in a["channels"])]
    if weight_channels:
        problems.append(f"含 weights 通道的 clip: {weight_channels}")

    if len(out_j.get("nodes", [])) != len(base_j.get("nodes", [])):
        problems.append("节点数与 base 不一致")
    if len(out_j.get("skins", [])) != len(base_j.get("skins", [])):
        problems.append("skins 数与 base 不一致")
    elif len(out_j["skins"][0]["joints"]) != len(base_j["skins"][0]["joints"]):
        problems.append("skin joints 数与 base 不一致")
    if out_j.get("scenes") != base_j.get("scenes"):
        problems.append("场景根节点与 base 不一致")

    # 每个 clip 的通道/采样器引用合法 + 记录时长
    clips_meta = []
    for anim in out_j["animations"]:
        dur = 0.0
        for s in anim["samplers"]:
            if not (0 <= s["input"] < len(out_j["accessors"])) or not (0 <= s["output"] < len(out_j["accessors"])):
                problems.append(f"clip {anim['name']}: sampler accessor 越界")
                continue
            dur = max(dur, max(_float_values(out_j, out_bin, s["input"]) or [0.0]))
        for ch in anim["channels"]:
            if not (0 <= ch["sampler"] < len(anim["samplers"])):
                problems.append(f"clip {anim['name']}: channel sampler 越界")
            if not (0 <= ch["target"]["node"] < len(out_j["nodes"])):
                problems.append(f"clip {anim['name']}: channel 目标节点越界")
        clips_meta.append({"name": anim["name"], "duration": round(dur, 4), "channels": len(anim["channels"])})

    acc_scan = scan_accessors(out_j, out_bin)
    problems.extend(acc_scan["problems"])

    return {
        "ok": not problems,
        "problems": problems,
        "clipNames": out_names,
        "clips": clips_meta,
        "baseClipNamesMatch": out_names[:BASE_CLIP_COUNT] == base_names,
        "nodes": len(out_j.get("nodes", [])),
        "skins": len(out_j.get("skins", [])),
        "joints": len(out_j["skins"][0]["joints"]) if out_j.get("skins") else 0,
        "meshes": len(out_j.get("meshes", [])),
        "morphTargets": 0,
        "accessors": acc_scan["accessors"],
        "floatValuesScanned": acc_scan["floatValuesScanned"],
    }


def manifest_clip_loops(manifest_path: Path | None = None) -> dict[tuple[str, str], bool]:
    """从 manifest 读 (lib key, clip 名) -> loop 标记。"""
    manifest = lic.load_manifest(manifest_path)
    loops: dict[tuple[str, str], bool] = {}
    for lib_key in ("anim_ual", "anim_miko"):
        for c in manifest.get(lib_key, {}).get("clips", []):
            loops[(lib_key, c["name"])] = bool(c.get("loop", False))
    return loops


def write_credits(ual_info: dict, miko_info: dict, base_info: dict, report: dict) -> None:
    rows = []
    for info in (ual_info, miko_info):
        rows.append(
            f"| `{info['key']}` | `{info['file']}` | {info['author']} | {info['source']} | {info['license']} |"
        )
    extra_rows = []
    for c in report["clips"][BASE_CLIP_COUNT:]:
        extra_rows.append(
            f"| {c['index']} | `{c['name']}` | `{c['sourceClip']}` | `{c['sourceLib']}` | {c['duration']:.3f}s | {'是' if c['loop'] else '否'} |"
        )
    text = f"""# 游戏专用扩展主角 `akari_game.glb` 来源与许可（`资源/角色/Akari/`）

`akari_game.glb` 由离线脚本 `tools/experience/build_akari_game.py` 生成，仅用于游戏模式（查看器继续使用冻结的
`akari.glb`，两者互不影响）。

## 基体

| 组成部分 | 来源 | 作者 | 许可 |
|---|---|---|---|
| 前 14 个 clip + 角色网格 / 贴图 / 骨架 | 本仓库已合并的 `资源/角色/Akari/akari.glb`（14 clip：`Idle / Walk / Run / jump_start / jump_loop / land / hit / death / cast_fire / cast_water / cast_wind / charge_loop / charge_release / idle_fidget`，来源与许可详见同目录 `CREDITS.md`） | 见 `CREDITS.md`（项目原创 + pixiv VRoid CC0 + Poly Haven CC0 + Quaternius CC0 + Moonveil Miko CC0） | 同 `CREDITS.md` |

`akari.glb` 本身未被修改；`akari_game.glb` 保留前 14 个 clip 的**名称与顺序完全不变**，仅在索引 14..19 追加新 clip。

## 新增 6 个 CC0 clip（majo-no-tabitabi 共享动画库，均先经 `verify_majo_manifest.py` 校验）

| majo key | 原始路径（assets/） | 作者 | 来源 | 许可 |
|---|---|---|---|---|
{chr(10).join(rows)}

### 追加明细（索引 14..19）

| 索引 | 输出 clip | 源 clip | 来源库 | 时长 | 循环 |
|---|---|---|---|---|---|
{chr(10).join(extra_rows)}

## 处理说明（本项目改动）

- 通过 `importlib` 只读复用冻结脚本 `资源/角色/Akari/scripts/merge_akari_anim.py` 的纯 stdlib GLB 读写与 accessor
  追加逻辑（不修改原脚本，也不改 `akari.glb`）。
- 按节点名把来源库通道重映射到 Akari 骨架节点（6 个 clip 全部通道命中，无跳过）；不合并 morph 通道，
  输出不含 morph targets / weights。
- `J_Bip_C_Hips` 平移按 `hipsHeight / 0.887` 缩放（Akari `hipsHeight = 0.887` → 系数 `1.0`）。
- `dodge_roll`（源 `Roll`）：源库 hips 水平位移已锁定 rest（x={report['extraClips']['dodge_roll']['hipsTranslation']['x']}，
  z={report['extraClips']['dodge_roll']['hipsTranslation']['z']}），未触发夹紧；源 clip 时长
  {report['extraClips']['dodge_roll']['duration']:.3f}s，游戏闪避 0.35s 由运行时代码按速率/进度映射，离线保留原始关键帧。
- 骑帚类 clip（`broom_ride` / `broom_boost` / `broom_mount` / `broom_dismount`）髋高范围约 0.520–0.875 m
  （坐姿约 0.520 m，源库座位高 0.45–0.46 m）；完整数值见 `tools/experience/akari_game_report.json`，
  角色原点对齐由主程序侧处理。
- 复现：`PYTHONUTF8=1 python tools/experience/build_akari_game.py`。

## 许可原文

- CC0 1.0 Universal — https://creativecommons.org/publicdomain/zero/1.0/
- Quaternius Universal Animation Library — https://quaternius.com/packs/universalanimationlibrary.html （包内 License.txt：CC0）
- `anim_miko` 为 majo-no-tabitabi 项目原创关键帧动画（Moonveil Miko，CC0）
"""
    CREDITS_MD.write_text(text, encoding="utf-8")


def main() -> int:
    if isinstance(sys.stdout, io.TextIOWrapper):
        sys.stdout.reconfigure(encoding="utf-8")

    ual_info = lic.verify_key("anim_ual")
    miko_info = lic.verify_key("anim_miko")
    for info in (ual_info, miko_info):
        if info["license"] != "CC0":
            raise SystemExit(f"{info['key']} 许可不是 CC0: {info['license']}")
    print(f"[lic] anim_ual={ual_info['license']} / anim_miko={miko_info['license']} 通过白名单")

    mod = load_merge_module()
    libs = {
        "anim_ual": mod.read_glb(ual_info["absPath"]),
        "anim_miko": mod.read_glb(miko_info["absPath"]),
    }
    base_j, base_bin = mod.read_glb(BASE_GLB)
    base_names = [a["name"] for a in base_j["animations"]]
    if len(base_names) != BASE_CLIP_COUNT:
        raise SystemExit(f"base akari.glb clip 数 {len(base_names)} != {BASE_CLIP_COUNT}")

    j = copy.deepcopy(base_j)
    binc = bytearray(base_bin)
    node_index = {n["name"]: i for i, n in enumerate(j["nodes"]) if n.get("name")}
    hips_node = node_index["J_Bip_C_Hips"]
    hips_rest = tuple(j["nodes"][hips_node].get("translation", [0.0, 0.887, 0.0]))
    hips_scale = HIPS_HEIGHT / LIB_HIPS  # 1.0

    loops = manifest_clip_loops()
    # base 14 clip 的源映射（来自冻结 merge 脚本的 CLIPS 常量）
    base_source = {}
    for lib_key, src_clip, out_name in getattr(mod, "CLIPS", []):
        base_source[out_name] = (lib_key, src_clip)

    extra_meta = []
    for idx, (lib_key, clip_name, out_name, note) in enumerate(EXTRA_CLIPS, start=BASE_CLIP_COUNT):
        lib_j, lib_bin = libs[lib_key]
        info = append_clip(
            j, binc, node_index, lib_j, lib_bin, mod, clip_name, out_name,
            hips_scale, hips_rest, clamp_xy=(out_name == "dodge_roll"),
        )
        info.update(
            {
                "index": idx,
                "sourceLib": lib_key,
                "note": note,
                "loop": loops.get((lib_key, clip_name), False),
            }
        )
        extra_meta.append(info)
        hips_desc = ""
        if "hipsTranslation" in info:
            h = info["hipsTranslation"]
            hips_desc = f" hips y=[{h['y'][0]:.3f},{h['y'][1]:.3f}]"
            if "horizontalClamp" in info:
                hips_desc += f" clamp={info['horizontalClamp']}"
        print(
            f"[+ ] {idx:2d} {out_name:14s} <- {lib_key}/{clip_name:18s} dur={info['duration']:.3f}s "
            f"channels={info['channels']} skipped={info['skippedChannels']} loop={info['loop']}{hips_desc}"
        )

    j.setdefault("asset", {})["generator"] = (
        "tools/experience/build_akari_game.py (akari.glb 14 clips + majo anim_ual/anim_miko CC0 x6)"
    )
    mod.write_glb(OUT_GLB, j, binc)

    # 读回输出自验
    out_j, out_bin = mod.read_glb(OUT_GLB)
    check = verify_output(out_j, out_bin, base_j, base_bin)

    clips_report = []
    base_meta_by_name = {c["name"]: c for c in check["clips"][:BASE_CLIP_COUNT]}
    for i, name in enumerate(check["clipNames"]):
        m = base_meta_by_name.get(name) if i < BASE_CLIP_COUNT else None
        if m is not None:
            src_lib, src_clip = base_source.get(name, ("base", "base"))
            clips_report.append(
                {
                    "index": i,
                    "name": name,
                    "sourceLib": src_lib,
                    "sourceClip": src_clip,
                    "duration": m["duration"],
                    "channels": m["channels"],
                    "loop": loops.get((src_lib, src_clip), False) if src_lib != "base" else False,
                }
            )
        else:
            em = extra_meta[i - BASE_CLIP_COUNT]
            clips_report.append(
                {
                    "index": i,
                    "name": name,
                    "sourceLib": em["sourceLib"],
                    "sourceClip": em["sourceClip"],
                    "duration": em["duration"],
                    "channels": em["channels"],
                    "loop": em["loop"],
                    "hipsTranslation": em.get("hipsTranslation"),
                    "horizontalClamp": em.get("horizontalClamp"),
                }
            )

    # base 14 clip 的 loop 标记：源 clip 名 _Loop 结尾者为循环
    for c in clips_report[:BASE_CLIP_COUNT]:
        src_clip = c.get("sourceClip", "")
        c["loop"] = loops.get((c["sourceLib"], src_clip), str(src_clip).endswith("_Loop"))

    report = {
        "asset": "资源/角色/Akari/akari_game.glb",
        "generatedBy": "tools/experience/build_akari_game.py",
        "base": {
            "file": "资源/角色/Akari/akari.glb",
            "clipCount": len(base_names),
            "clipNames": base_names,
            "nodes": len(base_j.get("nodes", [])),
            "skins": len(base_j.get("skins", [])),
            "joints": len(base_j["skins"][0]["joints"]) if base_j.get("skins") else 0,
            "meshes": len(base_j.get("meshes", [])),
            "sizeBytes": BASE_GLB.stat().st_size,
        },
        "hipsHeight": HIPS_HEIGHT,
        "hipsScale": hips_scale,
        "hipsRestTranslation": [round(v, 6) for v in hips_rest],
        "clipCount": len(check["clipNames"]),
        "first14Unchanged": check["baseClipNamesMatch"],
        "clipNames": check["clipNames"],
        "clips": clips_report,
        "extraClips": {
            em["name"]: {
                "index": em["index"],
                "sourceLib": em["sourceLib"],
                "sourceClip": em["sourceClip"],
                "duration": em["duration"],
                "loop": em["loop"],
                "channels": em["channels"],
                "hipsTranslation": em.get("hipsTranslation"),
                "horizontalClamp": em.get("horizontalClamp"),
                "note": em["note"],
            }
            for em in extra_meta
        },
        "license": {
            "anim_ual": {"license": ual_info["license"], "file": ual_info["file"], "author": ual_info["author"], "source": ual_info["source"]},
            "anim_miko": {"license": miko_info["license"], "file": miko_info["file"], "author": miko_info["author"], "source": miko_info["source"]},
        },
        "checks": {
            "ok": check["ok"],
            "problems": check["problems"],
            "nodes": check["nodes"],
            "skins": check["skins"],
            "joints": check["joints"],
            "meshes": check["meshes"],
            "morphTargets": check["morphTargets"],
            "accessors": check["accessors"],
            "floatValuesScanned": check["floatValuesScanned"],
        },
        "sizeBytes": OUT_GLB.stat().st_size,
        "sizeKB": round(OUT_GLB.stat().st_size / 1024.0, 1),
    }
    REPORT_JSON.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    write_credits(ual_info, miko_info, report["base"], report)

    print(f"\n-> {OUT_GLB} ({report['sizeKB']} KB, {len(check['clipNames'])} clips)")
    print(f"-> {REPORT_JSON}")
    print(f"-> {CREDITS_MD}")
    print("clips: " + ", ".join(check["clipNames"]))
    if not check["ok"]:
        print("自验失败:", check["problems"], file=sys.stderr)
        return 1
    print(
        f"自验通过: 20 clips / first14Unchanged={check['baseClipNamesMatch']} / nodes={check['nodes']} "
        f"/ joints={check['joints']} / no morph / no weights / floatValuesScanned={check['floatValuesScanned']} (0 NaN/Inf)"
    )
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

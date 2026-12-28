#!/usr/bin/env python3
"""收尾总验证：独立重读全部离线资产产物，核对格式/尺寸/clip/字表/音频参数与 CREDITS。

成功时打印 `ALL OK` 并以 0 退出；任一失败打印明细并以 1 退出。
"""
from __future__ import annotations

import json
import math
import struct
import sys
import wave
from array import array
from pathlib import Path

from fontTools.ttLib import TTFont
from PIL import Image

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(HERE))

import verify_majo_manifest as lic  # noqa: E402
from build_miya import skinned_world_bbox  # noqa: E402

EXPECTED_MORPH_FREE_CLIPS = ["idle_loop", "idle_fold_loop", "walk_loop", "talk_loop", "wave"]
EXPECTED_PROP_NODES = ["GP_EP_Flatbread", "GP_EP_Bread_Loaf", "GP_EP_Scarf", "GP_EP_TK_Pad"]
ORIGINAL_22_WAVS = [
    "cast_fire.wav", "cast_water.wav", "cast_wind.wav", "charge.wav", "chime.wav", "enemy_hurt.wav",
    "explosion_large.wav", "explosion_small.wav", "hit_body.wav", "hit_fire.wav", "hit_heavy.wav",
    "hit_water.wav", "hit_wind.wav", "land.wav", "orb.wav", "player_hurt.wav", "steam.wav",
    "ui_cancel.wav", "ui_close.wav", "ui_confirm.wav", "ui_move.wav", "ui_open.wav",
]


def read_glb(path: Path) -> tuple[dict, bytearray]:
    data = path.read_bytes()
    magic, ver, length = struct.unpack_from("<4sII", data, 0)
    assert magic == b"glTF" and ver == 2 and length == len(data), f"GLB 头错误: {path}"
    off = 12
    j = None
    binc = bytearray()
    while off < length:
        clen, ctype = struct.unpack_from("<II", data, off)
        assert clen % 4 == 0, f"chunk 未 4 字节对齐: {path}"
        chunk = data[off + 8: off + 8 + clen]
        if ctype == 0x4E4F534A:
            j = json.loads(chunk.decode("utf-8"))
        elif ctype == 0x004E4942:
            binc = bytearray(chunk)
        off += 8 + clen
    assert j is not None
    return j, binc


def check_glb_accessor_bounds(j: dict, binc: bytearray):
    for acc in j.get("accessors", []):
        bv = acc.get("bufferView")
        if bv is None:
            continue
        v = j["bufferViews"][bv]
        assert v.get("byteOffset", 0) + v["byteLength"] <= len(binc), "bufferView 越界"


def main():
    results = {}

    # 0. 许可核对器接口与 fail-closed 行为
    for key in ("prop_broom", "char_villager_b", "anim_ual", "anim_miko"):
        assert lic.verify_key(key)["license"] == "CC0"
    assert not lic.classify_license("inspired by the anime, CC0")[0]
    assert not lic.classify_license("CC0 Costume design visual reference")[0]
    assert not lic.classify_license("Original project audio")[0]
    assert not lic.classify_license("original (generated)")[0]
    assert not lic.classify_license("CC BY-NC 4.0")[0]
    for good in ("CC0", "CC0-1.0", "CC-BY-4.0", "CC-BY 3.0", "CC-BY-3.0", "OFL-1.1", "  CC0  "):
        assert lic.classify_license(good)[0], good
    lic.verify_path_under_manifest("fonts/zh-CN/LXGWWenKaiLite-Regular.ttf", key="font_zh_wenkai")
    results["manifestVerifier"] = "OK"

    # 1. Akari（已完成产物复核，不重做）
    ak_j, ak_b = read_glb(REPO / "资源/角色/Akari/akari_game.glb")
    base_j, _ = read_glb(REPO / "资源/角色/Akari/akari.glb")
    check_glb_accessor_bounds(ak_j, ak_b)
    assert len(ak_j["animations"]) == 20
    assert [a["name"] for a in ak_j["animations"]][:14] == [a["name"] for a in base_j["animations"]]
    assert len(ak_j["nodes"]) == 239
    assert (REPO / "资源/角色/Akari/akari_game_CREDITS.md").is_file()
    assert (HERE / "akari_game_report.json").is_file()
    results["akari_game"] = {"clips": 20, "nodes": 239, "bytes": (REPO / "资源/角色/Akari/akari_game.glb").stat().st_size}

    # 2. 米娅
    miya_path = REPO / "资源/角色/Miya/miya.glb"
    mj, mb = read_glb(miya_path)
    check_glb_accessor_bounds(mj, mb)
    assert [a["name"] for a in mj["animations"]] == EXPECTED_MORPH_FREE_CLIPS
    for a in mj["animations"]:
        for ch in a["channels"]:
            assert ch["target"]["path"] != "weights"
    assert all("targets" not in p for m in mj["meshes"] for p in m["primitives"])
    bb = skinned_world_bbox(mj, mb)
    assert 1.10 <= bb["height"] <= 1.30
    assert len(mj["skins"][0]["joints"]) > 50
    assert all("scale" not in n or all(abs(float(s) - 1) < 1e-4 for s in n["scale"]) for n in mj["nodes"])
    assert (REPO / "资源/角色/Miya/CREDITS.md").is_file()
    results["miya"] = {"height": bb["height"], "clips": 5, "joints": len(mj["skins"][0]["joints"]), "bytes": miya_path.stat().st_size}

    # 3. Experience 扫帚/箱子/木桶 + 原创小道具
    exp_dir = REPO / "资源/模型/Experience"
    for name in ("prop_broom.glb", "prop_crate_medium.glb", "prop_crate_large.glb", "prop_barrel_large.glb"):
        pj, pb = read_glb(exp_dir / name)
        check_glb_accessor_bounds(pj, pb)
        assert all("scale" not in n or all(abs(float(s) - 1) < 1e-5 for s in n["scale"]) for n in pj["nodes"])
    srcs = json.loads((exp_dir / "SOURCES.json").read_text(encoding="utf-8"))["assets"]
    for k in ("prop_broom", "prop_crate_medium", "prop_crate_large", "prop_barrel_large"):
        assert srcs[k]["license"] == "CC0"
    assert abs(srcs["prop_broom"]["boundsGltfYUp"]["dims"][1] - 1.5) < 0.02
    assert (exp_dir / "CREDITS.md").is_file()

    ep_j, ep_b = read_glb(REPO / "资源/模型/Gameplay/experience_props.glb")
    check_glb_accessor_bounds(ep_j, ep_b)
    assert [n["name"] for n in ep_j["nodes"]] == EXPECTED_PROP_NODES
    assert ep_j["scenes"][0]["nodes"] == [0, 1, 2, 3]
    assert all(m.get("alphaMode") == "OPAQUE" for m in ep_j["materials"])
    assert all(m["pbrMetallicRoughness"]["baseColorFactor"] != [1, 1, 1, 1] for m in ep_j["materials"])
    props_rep = json.loads((HERE / "props_report.json").read_text(encoding="utf-8"))
    assert props_rep["items"][1]["triangles"] < 300
    assert 80 <= props_rep["items"][2]["triangles"] <= 200
    results["props"] = {it["node"]: it["engineZUpBoundsAfterC"]["dims"] for it in props_rep["items"]}

    # 4. 字体与 OFL
    font_dir = REPO / "资源/字体"
    body_font = font_dir / "LXGWWenKaiLite-ThreeTower.ttf"
    title_font = font_dir / "MaShanZheng-ThreeTower.ttf"
    corpus_chars = {chr(c) for c in range(0x20, 0x7F)}
    for p in (REPO / "资源/玩法数据").glob("*.json"):
        corpus_chars.update(ch for ch in p.read_text(encoding="utf-8") if ord(ch) >= 0x20)
    for rel in ("代码/ThreeTower/src/game/hud.cpp", "代码/ThreeTower/src/game/session.cpp", "代码/ThreeTower/src/main.cpp"):
        corpus_chars.update(ch for ch in Path(REPO / rel).read_text(encoding="utf-8") if ord(ch) >= 0x20)
    for fp in (body_font, title_font):
        assert fp.is_file() and fp.stat().st_size < 5 * 1024 * 1024
        tf = TTFont(fp)
        assert tf.flavor is None, f"{fp.name} 非 TTF"
        cmap = tf.getBestCmap() or {}
        missing = [c for c in corpus_chars if ord(c) not in cmap]
        assert not missing, f"{fp.name} 语料缺字 {len(missing)}: {missing[:10]}"
        # 源字体本身使用 prep + gasp 指令（无 fpgm/cvt），subset 保持 hinting=True 后应原样保留
        assert "prep" in tf and "gasp" in tf, f"{fp.name} hinting 表缺失"
    src_font_dir = Path("D:/game/A_Broom_Journey/majo-no-tabitabi/assets/fonts/zh-CN")
    for ofl in ("OFL-LXGWWenKaiLite.txt", "OFL-MaShanZheng.txt"):
        dst = font_dir / "OFL" / ofl
        assert dst.read_bytes() == (src_font_dir / ofl).read_bytes()
    results["fonts"] = {"bodyBytes": body_font.stat().st_size, "titleBytes": title_font.stat().st_size,
                        "corpusCharsChecked": len(corpus_chars), "coverage": 1.0}

    # 5. 地图
    map_path = REPO / "资源/界面/map_outdoor.png"
    im = Image.open(map_path)
    assert im.size == (1024, 1024) and im.mode == "RGB" and map_path.stat().st_size < 1.5 * 1024 * 1024
    results["map"] = {"size": im.size, "mode": im.mode, "bytes": map_path.stat().st_size}

    # 6. 音频与 CREDITS / manifest_audio.json
    sfx_dir = REPO / "资源/音效"
    amb_dir = sfx_dir / "ambience"
    m_audio = json.loads((amb_dir / "manifest_audio.json").read_text(encoding="utf-8"))
    files = m_audio["files"]
    assert m_audio["count"] == 40 and len(files) == 40
    assert sum(1 for e in files if e["loop"]) == 7
    assert sum(1 for e in files if not e["loop"]) == 33
    credits_text = (sfx_dir / "CREDITS.md").read_text(encoding="utf-8")
    assert "**CC BY 4.0**" in credits_text and "charge.wav" in credits_text  # 原内容保留
    for w in ORIGINAL_22_WAVS:
        assert (sfx_dir / w).is_file(), f"原 22 wav 缺失: {w}"

    total_wav_bytes = 0
    for e in files:
        assert e["license"] == "CC0"
        lic.verify_key(e["key"])
        p = REPO / e["path"]
        assert p.is_file() and p.stat().st_size > 44
        with wave.open(str(p), "rb") as wf:
            assert wf.getnchannels() == 1 and wf.getsampwidth() == 2 and wf.getframerate() == 22050
            n = wf.getnframes()
            raw = wf.readframes(n)
        vals = array("h")
        vals.frombytes(raw)
        dur = n / 22050.0
        assert abs(dur - e["durationSeconds"]) < 0.002
        peak = max(abs(v) for v in vals)
        peak_db = 20 * math.log10(peak / 32768)
        target_db = -6.0 if e["loop"] else -3.0
        assert abs(peak_db - target_db) < 0.2, f"{p.name} 峰值 {peak_db} != {target_db}"
        if e["loop"]:
            mean_step = sum(abs(vals[i] - vals[i - 1]) for i in range(1, n)) / (n - 1)
            jump = abs(vals[0] - vals[-1])
            assert jump <= max(8.0 * mean_step, 500), f"{p.name} 循环首尾不连续"
        assert f"`{e['file']}`" in credits_text or f"`{e['relativePath']}`" in credits_text
        assert f"`{e['key']}`" in credits_text
        total_wav_bytes += p.stat().st_size
    results["audio"] = {
        "totalWavs": len(files), "rootWavTotalNow": len(list(sfx_dir.glob('*.wav'))),
        "totalBytes": total_wav_bytes,
        "ambienceFiles": [e["file"] for e in files if e["bus"] == "ambience"],
        "sfxFiles": [e["file"] for e in files if e["bus"] == "sfx"],
    }

    print(json.dumps(results, ensure_ascii=False, indent=2))
    print("ALL OK")


if __name__ == "__main__":
    main()

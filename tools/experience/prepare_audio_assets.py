#!/usr/bin/env python3
"""离线转码 CC0 环境音与音效到 `资源/音效/`（22050Hz / mono / 16-bit PCM）。

流程：逐个 `verify_key(key)`（强制 license == CC0）→ ffmpeg 解码 OGG 到临时 f32le PCM →
Python stdlib array 线性重采样到 22050Hz → 去 DC / 首尾静音修剪 →
循环床：长度不足 6s 先拼接，再做末尾与开头等功率 crossfade（overlap=min(1.5s, 30%长度)），峰值归一 -6 dBFS；
一次性 SFX：5ms 线性淡入淡出，峰值归一 -3 dBFS → 写 RIFF PCM WAV 并回读自验。
"""
from __future__ import annotations

import array
import json
import math
import subprocess
import sys
import tempfile
import wave
from pathlib import Path

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
SFX_DIR = REPO / "资源" / "音效"
AMB_DIR = SFX_DIR / "ambience"
CREDITS_MD = SFX_DIR / "CREDITS.md"
MANIFEST_JSON = AMB_DIR / "manifest_audio.json"
REPORT_JSON = HERE / "audio_report.json"

sys.path.insert(0, str(HERE))
import verify_majo_manifest as lic  # noqa: E402

RATE = 22050
LOOP_TARGET_DB = -6.0
SFX_TARGET_DB = -3.0

AMB_KEYS = ["amb_meadow", "amb_night", "amb_wind_high", "amb_river", "amb_rain", "amb_fire"]
BROOM_LOOP_KEY = "sfx_broom_whoosh_loop"

SFX_KEYS = (
    [f"sfx_step_grass_{i}" for i in range(1, 5)]
    + [f"sfx_step_stone_{i}" for i in range(1, 4)]
    + [f"sfx_step_wood_{i}" for i in range(1, 4)]
    + [f"sfx_step_water_{i}" for i in range(1, 3)]
    + [f"sfx_voice_jump_{i}" for i in range(1, 3)]
    + ["sfx_land"]
    + [f"sfx_whoosh_{i}" for i in range(1, 4)]
    + [f"sfx_splash_{i}" for i in range(1, 4)]
    + ["sfx_steam_sizzle", "sfx_wood_break_1", "sfx_wood_break_2", "sfx_heal_2",
       "sfx_book_open", "sfx_book_close", "sfx_paper_1", "sfx_ui_stamp", "sfx_ui_confirm_2",
       "sfx_wind_chime_1", "sfx_levelup_chime", "sfx_voice_hurt_1"]
)

CREDITS_MARKER = "<!-- experience-audio-begin -->"


def probe_sample_rate(path: Path) -> int:
    proc = subprocess.run(
        ["ffprobe", "-v", "error", "-select_streams", "a:0", "-show_entries", "stream=sample_rate",
         "-of", "csv=p=0", str(path)],
        capture_output=True, text=True, timeout=30,
    )
    if proc.returncode != 0 or not proc.stdout.strip():
        raise RuntimeError(f"ffprobe 失败 {path}: {proc.stderr}")
    return int(proc.stdout.strip().splitlines()[0])


def decode_f32_mono(path: Path, tmp_dir: Path) -> tuple[array.array, int]:
    sr = probe_sample_rate(path)
    raw = tmp_dir / (path.stem + ".f32")
    proc = subprocess.run(
        ["ffmpeg", "-y", "-v", "error", "-i", str(path), "-vn", "-ac", "1", "-acodec", "pcm_f32le", "-f", "f32le", str(raw)],
        capture_output=True, text=True, timeout=60,
    )
    if proc.returncode != 0:
        raise RuntimeError(f"ffmpeg 解码失败 {path}: {proc.stderr}")
    arr = array.array("f")
    arr.frombytes(raw.read_bytes())
    if sys.byteorder != "little":
        arr.byteswap()
    return arr, sr


def resample_to_22050(src: array.array, src_sr: int) -> list[float]:
    if src_sr == RATE:
        return [float(v) for v in src]
    out_n = int(len(src) * RATE / src_sr)
    ratio = src_sr / RATE
    out = [0.0] * out_n
    last = len(src) - 1
    for i in range(out_n):
        pos = i * ratio
        idx = int(pos)
        if idx >= last:
            out[i] = float(src[last])
        else:
            frac = pos - idx
            out[i] = float(src[idx]) * (1.0 - frac) + float(src[idx + 1]) * frac
    return out


def remove_dc_and_trim(samples: list[float]) -> tuple[list[float], float]:
    n = len(samples)
    mean = sum(samples) / max(1, n)
    centered = [v - mean for v in samples]
    peak = max((abs(v) for v in centered), default=0.0)
    if peak <= 1e-9:
        return centered, mean
    thr = peak * 0.008  # -42 dB 相对峰值静音门限
    first = 0
    while first < n - 1 and abs(centered[first]) < thr:
        first += 1
    last = n - 1
    while last > first and abs(centered[last]) < thr:
        last -= 1
    pad = int(0.015 * RATE)
    first = max(0, first - pad)
    last = min(n - 1, last + pad)
    return centered[first: last + 1], mean


def make_loop_seamless(samples: list[float]) -> tuple[list[float], dict]:
    src = list(samples)
    # 源过短（<6s）先拼接重复至 >=6s
    repeats = 1
    while len(src) < 6 * RATE:
        src.extend(samples)
        repeats += 1
    overlap = min(int(1.5 * RATE), int(0.30 * len(src)))
    out_len = len(src) - overlap
    out = src[:out_len]
    half_pi = math.pi / 2.0
    for i in range(overlap):
        w_in = math.sin(half_pi * i / overlap)
        w_out = math.cos(half_pi * i / overlap)
        out[i] = src[i] * w_in + src[out_len + i] * w_out
    # 首尾连续性：out[0] == src[out_len] 与原序列 out[-1]==src[out_len-1] 天然相邻
    wrap_jump = abs(out[0] - out[-1])
    return out, {"repeatsBeforeCrossfade": repeats, "crossfadeSeconds": round(overlap / RATE, 3), "wrapSampleJumpBeforeNorm": round(wrap_jump, 5)}


def apply_fades_and_normalize(samples: list[float], target_db: float, is_loop: bool) -> tuple[list[float], dict]:
    out = list(samples)
    if not is_loop:
        fade_n = int(0.005 * RATE)
        fade_n = min(fade_n, len(out) // 4)
        for i in range(fade_n):
            g = i / max(1, fade_n)
            out[i] *= g
            out[-1 - i] *= g
    peak = max((abs(v) for v in out), default=0.0)
    target = 10.0 ** (target_db / 20.0)
    gain = target / peak if peak > 1e-9 else 1.0
    out = [max(-0.9999, min(0.9999, v * gain)) for v in out]
    wrap_jump_norm = abs(out[0] - out[-1]) if is_loop else None
    return out, {"gain": round(gain, 5), "wrapSampleJumpInt16": round(wrap_jump_norm * 32767, 1) if wrap_jump_norm is not None else None}


def write_pcm_wav(path: Path, samples: list[float]) -> dict:
    path.parent.mkdir(parents=True, exist_ok=True)
    ints = array.array("h", [int(max(-32768, min(32767, round(v * 32767)))) for v in samples])
    if sys.byteorder != "little":
        ints.byteswap()
    with wave.open(str(path), "wb") as wf:
        wf.setnchannels(1)
        wf.setsampwidth(2)
        wf.setframerate(RATE)
        wf.writeframes(ints.tobytes())

    # 回读 RIFF PCM 参数与峰值/首尾跳变
    with wave.open(str(path), "rb") as rf:
        assert rf.getnchannels() == 1
        assert rf.getsampwidth() == 2
        assert rf.getframerate() == RATE
        frames = rf.readframes(rf.getnframes())
        n = len(frames) // 2
    vals = array.array("h")
    vals.frombytes(frames)
    peak_i16 = max(abs(v) for v in vals) if vals else 0
    peak_db = 20.0 * math.log10(max(1, peak_i16) / 32768.0)
    jump_i16 = abs(vals[0] - vals[-1]) if vals else 0
    # 相邻样本平均跳变（估计局部自然波形斜率）
    mean_step = sum(abs(vals[i] - vals[i - 1]) for i in range(1, n)) / max(1, n - 1)
    return {
        "frames": n,
        "durationSeconds": round(n / RATE, 4),
        "bytes": path.stat().st_size,
        "peakDbfsMeasured": round(peak_db, 3),
        "firstLastAbsDiff": jump_i16,
        "meanAdjacentSampleDiff": round(mean_step, 1),
        "firstLastDiffToMeanStepRatio": round(jump_i16 / max(1.0, mean_step), 2),
    }


def build_credits_section(rows: list[dict]) -> str:
    lines = [
        CREDITS_MARKER,
        "",
        "## 新增 CC0 音效与环境音（`tools/experience/prepare_audio_assets.py` 离线转码）",
        "",
        "以下 WAV 全部来自 majo-no-tabitabi `assets/manifest.json` 中许可精确为 **CC0** 的条目，",
        "转码前逐个通过 `verify_majo_manifest.verify_key` 校验并再次确认 `license == CC0`。",
        "处理：ffmpeg 解码 OGG → Python 重采样 22050 Hz 单声道 16-bit → 去 DC / 首尾静音修剪；",
        "SFX 做 5ms 淡入淡出并峰值归一到 -3 dBFS；7 个循环音做等功率 crossfade 无缝循环并峰值归一到 -6 dBFS。",
        "许可链接：<https://creativecommons.org/publicdomain/zero/1.0/>。",
        "",
        "| 输出 WAV（相对 `资源/音效/`） | majo key | 原始 OGG 路径 | 作者 | 来源 | 许可 | 时长(s) | 循环 | 本项目改动 |",
        "|---|---|---|---|---|---|---|---|---|",
    ]
    for r in rows:
        author = str(r["author"]).replace("|", "\\|")
        source = str(r["source"]).replace("|", "\\|")
        lines.append(
            f"| `{r['relativePath']}` | `{r['key']}` | `{r['majoFile']}` | {author} | {source} | "
            f"{r['license']} | {r['durationSeconds']} | {'是' if r['loop'] else '否'} | {r['changeNote']} |"
        )
    lines.append(CREDITS_MARKER + "-end")
    return "\n".join(lines)


def main():
    SFX_DIR.mkdir(parents=True, exist_ok=True)
    AMB_DIR.mkdir(parents=True, exist_ok=True)
    # 现有根目录 WAV（22 个）白名单保护：绝不覆盖
    original_root_wavs = {p.name for p in SFX_DIR.glob("*.wav")}

    tasks = []
    for k in AMB_KEYS:
        tasks.append((k, AMB_DIR / f"{k}.wav", f"{k}.wav", f"ambience/{k}.wav", True, "ambience"))
    tasks.append((BROOM_LOOP_KEY, AMB_DIR / "broom_whoosh_loop.wav", "broom_whoosh_loop.wav",
                  "ambience/broom_whoosh_loop.wav", True, "ambience"))
    for k in SFX_KEYS:
        tasks.append((k, SFX_DIR / f"{k}.wav", f"{k}.wav", f"{k}.wav", False, "sfx"))

    manifest_entries = []
    credit_rows = []
    skipped = []
    with tempfile.TemporaryDirectory(prefix="audio_ogg_") as tmp_s:
        tmp = Path(tmp_s)
        for key, out_path, file_name, rel_path, is_loop, bus in tasks:
            try:
                info = lic.verify_key(key)
            except lic.LicenseError as exc:
                skipped.append({"key": key, "reason": str(exc)})
                print(f"[SKIP] {key}: {exc}", file=sys.stderr)
                continue
            if info["license"] != "CC0":
                skipped.append({"key": key, "reason": f"license={info['license']} 非 CC0"})
                continue
            assert out_path.name not in original_root_wavs, f"拒绝覆盖已有 wav: {out_path}"

            src_path = Path(info["absPath"])
            dec, src_sr = decode_f32_mono(src_path, tmp)
            rs = resample_to_22050(dec, src_sr)
            trimmed, dc_removed = remove_dc_and_trim(rs)
            loop_meta = None
            if is_loop:
                looped, loop_meta = make_loop_seamless(trimmed)
                proc_samples, norm_meta = apply_fades_and_normalize(looped, LOOP_TARGET_DB, True)
                target_db = LOOP_TARGET_DB
            else:
                proc_samples, norm_meta = apply_fades_and_normalize(trimmed, SFX_TARGET_DB, False)
                target_db = SFX_TARGET_DB

            stats = write_pcm_wav(out_path, proc_samples)
            assert stats["frames"] > 0 and stats["durationSeconds"] > 0.02
            if is_loop:
                # 首尾跳变不应明显大于波形自然相邻样本差（< 8 倍平均步长且绝对值小）
                assert stats["firstLastAbsDiff"] <= max(500.0, 8.0 * stats["meanAdjacentSampleDiff"]), (
                    f"{file_name} 循环首尾跳变过大: {stats}"
                )
                assert abs(stats["peakDbfsMeasured"] - LOOP_TARGET_DB) < 0.25

            entry = {
                "file": file_name,
                "relativePath": rel_path,
                "path": str(out_path.relative_to(REPO)).replace("\\", "/"),
                "key": key,
                "license": info["license"],
                "author": info["author"],
                "source": info["source"],
                "duration": stats["durationSeconds"],
                "durationSeconds": stats["durationSeconds"],
                "loop": is_loop,
                "bus": bus,
            }
            manifest_entries.append(entry)
            credit_rows.append({
                **entry,
                "majoFile": info["file"],
                "changeNote": (
                    f"转码 22050Hz 单声道 16-bit、去 DC({dc_removed:+.4f})、等功率 crossfade 循环、峰值 {target_db}dBFS"
                    if is_loop else f"转码 22050Hz 单声道 16-bit、去 DC/首尾静音、5ms 淡入淡出、峰值 {target_db}dBFS"
                ),
            })
            print(f"{rel_path:40s} dur={stats['durationSeconds']:6.3f}s peak={stats['peakDbfsMeasured']:6.2f}dB "
                  f"jump={stats['firstLastAbsDiff'] if is_loop else '-'} size={stats['bytes']//1024}KB")

    if skipped:
        raise SystemExit(f"有 {len(skipped)} 个音频 key 未通过许可/存在性校验: {skipped}")

    manifest_doc = {
        "sampleRate": RATE,
        "channels": 1,
        "bitsPerSample": 16,
        "format": "RIFF WAVE PCM",
        "baseDir": "资源/音效",
        "count": len(manifest_entries),
        "ambienceLoopCount": sum(1 for e in manifest_entries if e["loop"]),
        "sfxCount": sum(1 for e in manifest_entries if not e["loop"]),
        "note": "file 为纯文件名；relativePath 相对 资源/音效/（环境床与 broom_whoosh_loop.wav 在 ambience/ 子目录，其余在根目录）。全部 CC0。",
        "files": manifest_entries,
    }
    MANIFEST_JSON.write_text(json.dumps(manifest_doc, ensure_ascii=False, indent=2), encoding="utf-8")

    # 保留原 CREDITS 内容，幂等替换追加区段
    old_md = CREDITS_MD.read_text(encoding="utf-8")
    if CREDITS_MARKER in old_md:
        prefix = old_md.split(CREDITS_MARKER)[0].rstrip() + "\n\n"
    else:
        prefix = old_md.rstrip() + "\n\n"
    CREDITS_MD.write_text(prefix + build_credits_section(credit_rows) + "\n", encoding="utf-8")

    total_bytes = sum(Path(REPO / e["path"]).stat().st_size for e in manifest_entries)
    amb_bytes = sum(Path(REPO / e["path"]).stat().st_size for e in manifest_entries if e["bus"] == "ambience")
    sfx_bytes = total_bytes - amb_bytes
    REPORT_JSON.write_text(json.dumps({
        "ok": True,
        "wavCount": len(manifest_entries),
        "ambienceWavCount": sum(1 for e in manifest_entries if e["bus"] == "ambience"),
        "rootSfxWavCount": sum(1 for e in manifest_entries if e["bus"] == "sfx"),
        "totalBytes": total_bytes,
        "ambienceBytes": amb_bytes,
        "sfxBytes": sfx_bytes,
        "originalRootWavsPreserved": sorted(original_root_wavs),
        "skipped": skipped,
        "files": manifest_entries,
    }, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"ALL AUDIO OK: {len(manifest_entries)} wavs, ambience={amb_bytes/1024/1024:.2f}MB, sfx={sfx_bytes/1024/1024:.2f}MB")


if __name__ == "__main__":
    main()

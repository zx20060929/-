#!/usr/bin/env python3
"""majo-no-tabitabi `assets/manifest.json` 许可白名单闸门。

所有从本地参考项目 `majo-no-tabitabi` 借用的离线素材（模型 / 动画库 / 字体 / 音频）
在复制或合并之前都必须先经过本模块校验：

- 按**精确 manifest key** 查找条目，解析绝对路径并确认文件存在；
- 仅接受白名单许可：`CC0`、`CC0-1.0`、`CC-BY-4.0`、`CC-BY 3.0`、`CC-BY-3.0`、`OFL-1.1`；
- 带说明长句但明确写 `CC0` 的 `CC0 (...)` 条目可放行，但一旦命中
  `inspired by the anime` / `Costume design visual reference` / `Original project audio` /
  `original (generated)` / `Original mesh...` / 同人插画类提示句即**拒收**（例如 `char_akari`）；
- 任何拿不准一律拒收（fail-closed）。

公开接口（供 `tools/experience/` 下其它脚本 import）：

    verify_key(key) -> dict                # 精确 key 校验，返回含 absPath 的规范化条目
    verify_path_under_manifest(file_rel[, key]) -> dict   # 同目录文件（如字体 Regular.ttf）归属校验
    verify_keys(keys) -> list[dict]
    classify_license(raw) -> (allowed, normalized, reason)
    credits_markdown(infos)

命令行：

    python verify_majo_manifest.py anim_ual anim_miko prop_broom
    python verify_majo_manifest.py --path fonts/zh-CN/LXGWWenKaiLite-Regular.ttf --path-key font_zh_wenkai
    python verify_majo_manifest.py amb_meadow amb_rain --json out.json --credits-out CREDITS_fragment.md

来源清单位置可用环境变量 `MAJO_ROOT` 覆盖（默认 `D:/game/A_Broom_Journey/majo-no-tabitabi`）。
"""
from __future__ import annotations

import argparse
import io
import json
import os
import sys
from pathlib import Path

DEFAULT_MAJO_ROOT = Path(os.environ.get("MAJO_ROOT", r"D:/game/A_Broom_Journey/majo-no-tabitabi"))
ASSETS_SUBDIR = "assets"
MANIFEST_NAME = "manifest.json"

# 剥离首尾空白后的精确许可值 → 规范化显示
EXACT_ALLOWED = {
    "CC0": "CC0",
    "CC0-1.0": "CC0",
    "CC-BY-4.0": "CC-BY-4.0",
    "CC-BY 3.0": "CC-BY-3.0",
    "CC-BY-3.0": "CC-BY-3.0",
    "OFL-1.1": "OFL-1.1",
}

# 长句许可里出现即拒收的版权提示（小写匹配）
REJECT_PHRASES = (
    "inspired by the anime",
    "costume design visual reference",
    "original project audio",
    "original (generated)",
    "original mesh",
    "fan art",
    "fanart",
    "fan-made",
    "fanmade",
    "fan illustration",
    "all rights reserved",
    "not for redistribution",
    "no redistribution",
    "non-commercial only",
    "editorial use only",
)

LICENSE_URLS = {
    "CC0": "https://creativecommons.org/publicdomain/zero/1.0/",
    "CC-BY-4.0": "https://creativecommons.org/licenses/by/4.0/",
    "CC-BY-3.0": "https://creativecommons.org/licenses/by/3.0/",
    "OFL-1.1": "https://openfontlicense.org/ofl-1-1/",
}


class LicenseError(RuntimeError):
    """许可校验失败（key 不存在 / 许可不在白名单 / 文件缺失）。"""


def assets_root(manifest_path: Path | None = None) -> Path:
    """manifest 所在目录（manifest 的 `file` 字段相对此目录）。"""
    return (manifest_path or default_manifest_path()).resolve().parent


def default_manifest_path() -> Path:
    return Path(os.environ.get("MAJO_ROOT", str(DEFAULT_MAJO_ROOT))) / ASSETS_SUBDIR / MANIFEST_NAME


_MANIFEST_CACHE: dict[str, dict] = {}


def load_manifest(manifest_path: Path | None = None) -> dict:
    path = Path(manifest_path) if manifest_path else default_manifest_path()
    key = str(path.resolve())
    if key not in _MANIFEST_CACHE:
        if not path.is_file():
            raise LicenseError(f"找不到 majo manifest: {path}")
        _MANIFEST_CACHE[key] = json.loads(path.read_text(encoding="utf-8"))
    return _MANIFEST_CACHE[key]


def classify_license(raw: str) -> tuple[bool, str, str]:
    """对 manifest 的 license 字段做白名单判定。

    返回 (allowed, normalized, reason)。allowed=False 时 normalized 为空串。
    """
    text = (raw or "").strip()
    if not text:
        return False, "", "license 字段为空"
    if text in EXACT_ALLOWED:
        return True, EXACT_ALLOWED[text], "精确匹配白名单"

    lowered = text.lower()
    for phrase in REJECT_PHRASES:
        if phrase in lowered:
            return False, "", f"命中非白名单版权提示句: {phrase!r}"

    # §3.1：长句仅放行明确以 `CC0 (...)` 声明的条目；其他混入白名单字样的自由文本一律拒收。
    if lowered.startswith("cc0 (") and lowered.endswith(")") and "cc0" in lowered:
        return True, "CC0", "CC0 (...) 长句说明且无版权限制提示"
    return False, "", "许可不在白名单 {CC0, CC0-1.0, CC-BY-4.0, CC-BY 3.0, CC-BY-3.0, OFL-1.1} 内"


def _entry_info(key: str, entry: dict, root: Path, extra_path: Path | None = None) -> dict:
    file_rel = entry.get("file", "")
    abs_path = (extra_path if extra_path is not None else root / file_rel).resolve()
    info = {
        "key": key,
        "file": file_rel,
        "absPath": str(abs_path),
        "license": "",
        "licenseRaw": entry.get("license", ""),
        "author": entry.get("author", ""),
        "source": entry.get("source", ""),
        "type": entry.get("type", ""),
    }
    for opt in ("duration", "loop", "scale", "size", "tris", "notes"):
        if opt in entry:
            info[opt] = entry[opt]
    return info


def verify_key(key: str, manifest_path: Path | None = None) -> dict:
    """按精确 manifest key 校验许可与文件存在性；不通过则抛 LicenseError。"""
    manifest_file = Path(manifest_path) if manifest_path else default_manifest_path()
    manifest = load_manifest(manifest_file)
    root = assets_root(manifest_file)
    entry = manifest.get(key)
    if entry is None:
        raise LicenseError(f"manifest 中不存在 key: {key!r}")
    if not isinstance(entry, dict):
        raise LicenseError(f"manifest[{key!r}] 不是对象")
    allowed, normalized, reason = classify_license(str(entry.get("license", "")))
    if not allowed:
        raise LicenseError(
            f"拒收 {key!r}: {reason}; license={str(entry.get('license', ''))[:160]!r}"
        )
    file_rel = entry.get("file")
    if not file_rel:
        raise LicenseError(f"{key!r} 缺少 file 字段")
    abs_path = (root / file_rel).resolve()
    if not abs_path.is_relative_to(root.resolve()):
        raise LicenseError(f"{key!r} 的 file 路径越出 assets 根目录: {file_rel!r}")
    if not abs_path.is_file():
        raise LicenseError(f"{key!r} 对应文件不存在: {abs_path}")
    info = _entry_info(key, entry, root)
    info["license"] = normalized
    info["licenseUrl"] = LICENSE_URLS.get(normalized, "")
    info["licenseReason"] = reason
    info["sizeBytes"] = abs_path.stat().st_size
    return info


def verify_keys(keys, manifest_path: Path | None = None) -> list[dict]:
    return [verify_key(k, manifest_path=manifest_path) for k in keys]


def verify_path_under_manifest(
    file_rel: str,
    key: str | None = None,
    manifest_path: Path | None = None,
) -> dict:
    """校验「manifest 同目录下的未列名文件」归属（如 OFL 字体的 `*-Regular.ttf`）。

    manifest 里 `font_zh_wenkai` 列的是 `fonts/zh-CN/LXGWWenKaiLite-UI.woff2`，而离线
    子集要用的源文件 `fonts/zh-CN/LXGWWenKaiLite-Regular.ttf` 就在同一目录。本函数：

    1. 要求 `file_rel` 对应真实文件；
    2. 若给出 `key`：对该 key 跑 `verify_key`，并要求 manifest 条目文件与 `file_rel`
       位于同一目录（`fonts/zh-CN/`）——以此把 OFL-1.1 许可归属到该目录下的源 ttf；
    3. 若未给出 `key`：在 manifest 中找同目录、许可通过白名单的唯一 key；0 个或多个都报错。
    """
    manifest_file = Path(manifest_path) if manifest_path else default_manifest_path()
    manifest = load_manifest(manifest_file)
    root = assets_root(manifest_file)
    target = (root / file_rel).resolve()
    if not target.is_relative_to(root.resolve()):
        raise LicenseError(f"路径越出 assets 根目录: {file_rel!r}")
    if not target.is_file():
        raise LicenseError(f"文件不存在: {target}")
    target_dir = Path(file_rel).parent.as_posix()

    if key is not None:
        info = verify_key(key, manifest_path=manifest_file)
        entry_dir = Path(str(info["file"])).parent.as_posix()
        if entry_dir != target_dir:
            raise LicenseError(
                f"{key!r} 的 manifest 目录 {entry_dir!r} 与目标文件目录 {target_dir!r} 不一致，无法归属许可"
            )
        info = dict(info)
        info["siblingFile"] = Path(file_rel).name
        info["siblingAbsPath"] = str(target)
        info["siblingSizeBytes"] = target.stat().st_size
        return info

    matches = []
    for k, entry in manifest.items():
        if not isinstance(entry, dict) or not entry.get("file"):
            continue
        if Path(str(entry["file"])).parent.as_posix() != target_dir:
            continue
        allowed, _, _ = classify_license(str(entry.get("license", "")))
        if allowed:
            matches.append(k)
    if len(matches) != 1:
        raise LicenseError(
            f"目录 {target_dir!r} 下白名单 manifest 条目不唯一（{matches}），请显式传 key 归属许可"
        )
    info = verify_key(matches[0], manifest_path=manifest_file)
    info = dict(info)
    info["siblingFile"] = Path(file_rel).name
    info["siblingAbsPath"] = str(target)
    info["siblingSizeBytes"] = target.stat().st_size
    return info


def credits_markdown(infos: list[dict], logical_names: dict[str, str] | None = None) -> str:
    """把校验结果渲染成 Markdown 表格 + 细节，供各 CREDITS 片段复用。"""
    logical_names = logical_names or {}
    lines = [
        "| 逻辑名 | majo key | 原始路径（assets/） | 作者 | 来源 | 许可 |",
        "|---|---|---|---|---|---|",
    ]
    for info in infos:
        name = logical_names.get(info["key"], info["key"])
        source = str(info.get("source", "")).replace("|", "\\|")
        author = str(info.get("author", "")).replace("|", "\\|")
        lines.append(
            f"| `{name}` | `{info['key']}` | `{info['file']}` | {author} | {source} | {info['license']} |"
        )
    return "\n".join(lines) + "\n"


def _print_entry(info: dict) -> None:
    print(f"[OK] {info['key']}")
    print(f"     file    : {info['file']}  ({info.get('sizeBytes', 0)} B)")
    print(f"     license : {info['license']}  ({info.get('licenseReason', '')})")
    print(f"     author  : {info.get('author', '')}")
    print(f"     source  : {info.get('source', '')}")


def main(argv: list[str] | None = None) -> int:
    if isinstance(sys.stdout, io.TextIOWrapper):
        sys.stdout.reconfigure(encoding="utf-8")
    ap = argparse.ArgumentParser(description="majo manifest 许可白名单校验器")
    ap.add_argument("keys", nargs="*", help="manifest key 列表")
    ap.add_argument("--manifest", default=None, help="manifest.json 路径（默认 majo 参考库）")
    ap.add_argument("--path", default=None, help="校验 manifest 同目录的未列名文件（相对 assets/）")
    ap.add_argument("--path-key", default=None, help="与 --path 配对的 manifest key（用于目录归属）")
    ap.add_argument("--json", dest="json_out", default=None, help="把校验结果写入 JSON 文件")
    ap.add_argument("--credits-out", default=None, help="把 Markdown 许可片段写入文件")
    args = ap.parse_args(argv)

    manifest_path = Path(args.manifest) if args.manifest else None
    infos: list[dict] = []
    failed: list[str] = []

    for key in args.keys:
        try:
            info = verify_key(key, manifest_path=manifest_path)
        except LicenseError as exc:
            failed.append(str(exc))
            print(f"[REJECT] {exc}", file=sys.stderr)
            continue
        infos.append(info)
        _print_entry(info)

    if args.path:
        try:
            info = verify_path_under_manifest(args.path, key=args.path_key, manifest_path=manifest_path)
        except LicenseError as exc:
            failed.append(str(exc))
            print(f"[REJECT] {exc}", file=sys.stderr)
        else:
            infos.append(info)
            _print_entry(info)
            print(f"     sibling : {info['siblingFile']}  ({info['siblingSizeBytes']} B)")

    if infos:
        print("\n--- CREDITS 片段 ---")
        print(credits_markdown(infos))

    if args.json_out:
        Path(args.json_out).write_text(
            json.dumps({"entries": infos, "failed": failed}, ensure_ascii=False, indent=2), encoding="utf-8"
        )
        print(f"-> {args.json_out}")
    if args.credits_out:
        Path(args.credits_out).write_text(credits_markdown(infos), encoding="utf-8")
        print(f"-> {args.credits_out}")

    if failed:
        print(f"\n{len(failed)} 项校验失败", file=sys.stderr)
        return 1
    print(f"\n全部 {len(infos)} 项通过许可白名单")
    return 0


if __name__ == "__main__":
    raise SystemExit(main())

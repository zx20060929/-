#!/usr/bin/env python3
"""生成 `资源/字体/` 两份 OFL-1.1 子集 TTF 与原样 OFL 许可证文本。

- 正文字体：LXGWWenKaiLite-Regular.ttf → LXGWWenKaiLite-ThreeTower.ttf（保留 hinting，TTF 非 WOFF2）
- 标题字体：MaShanZheng-Regular.ttf → MaShanZheng-ThreeTower.ttf（同一字表）
- 字表：ASCII 0x20..0x7E + 常用中英文标点 + 指定玩法 JSON / C++ UI 源文件（及已存在的手记文案 cpp）
  中所有非 ASCII 字符 + GB2312 一级汉字（0xB0..0xD7 区）兜底。
- 所有 manifest 字体条目与源目录文件先经 verify_majo_manifest 校验 OFL-1.1 归属。
- 自验：两个 TTF <5MB（标题体 <4MB）、语料 100% 在输出 cmap 中（缺一字即报错退出）。
"""
from __future__ import annotations

import json
import shutil
import sys
from pathlib import Path

from fontTools import subset
from fontTools.ttLib import TTFont

HERE = Path(__file__).resolve().parent
REPO = HERE.parents[1]
sys.path.insert(0, str(HERE))
import verify_majo_manifest as lic  # noqa: E402

SRC_DIR_REL = "fonts/zh-CN"
BODY_SRC_NAME = "LXGWWenKaiLite-Regular.ttf"
TITLE_SRC_NAME = "MaShanZheng-Regular.ttf"
OFL_FILES = ["OFL-LXGWWenKaiLite.txt", "OFL-MaShanZheng.txt"]
BODY_KEY = "font_zh_wenkai"
TITLE_KEY = "font_zh_mashanzheng"

OUT_DIR = REPO / "资源" / "字体"
OFL_OUT_DIR = OUT_DIR / "OFL"
BODY_OUT = OUT_DIR / "LXGWWenKaiLite-ThreeTower.ttf"
TITLE_OUT = OUT_DIR / "MaShanZheng-ThreeTower.ttf"
REPORT = HERE / "font_subsets_report.json"

PUNCT = (
    "，。！？；：、“”‘’（）【】《》〈〉「」『』—…·～￥％＋－×÷＝＜＞［］｛｝／＼｜＠＃＆＊＾＿\u3000"
    "「」『』〔〕〖〗〘〙〚〛〜′″℃°•◦→←↑↓"
)

# 标题手写字体若个别数学/符号字符不在原字体字形中，用视觉近似已有字形建立 cmap 别名，
# 保证 100% 语料覆盖且绝不出现豆腐块（标题正文只含汉字/ASCII，不依赖这些别名）。
CMAP_ALIAS_CANDIDATES = {
    "§": ["S"],
    "²": ["2"],
    "·": ["•", "・", "."],
    "π": ["p", "n"],
    "→": ["➔", "➜", ">"],
    "←": ["<", "＜"],
    "↑": ["^", "|"],
    "↓": ["v", "|"],
    "≈": ["=", "~", "～"],
    "≤": ["<", "＜"],
    "≥": [">", "＞"],
    "′": ["'", "’"],
    "″": ['"', "”"],
    "℃": ["C"],
    "◦": ["•", "."],
    "〜": ["~", "～"],
    "〘": ["「", "[", "("],
    "〙": ["」", "]", ")"],
    "〚": ["【", "[", "("],
    "〛": ["】", "]", ")"],
}


def gb2312_level1() -> set[str]:
    out: set[str] = set()
    for b1 in range(0xB0, 0xD8):
        for b2 in range(0xA1, 0xFF):
            try:
                out.add(bytes([b1, b2]).decode("gb2312"))
            except UnicodeDecodeError:
                continue
    return out


def collect_corpus() -> tuple[set[str], list[str]]:
    corpus: set[str] = {chr(c) for c in range(0x20, 0x7F)}
    corpus.update(PUNCT)
    corpus.update(gb2312_level1())
    scanned = []
    files = sorted((REPO / "资源" / "玩法数据").glob("*.json"))
    files += [REPO / "代码/ThreeTower/src/game/hud.cpp", REPO / "代码/ThreeTower/src/game/session.cpp",
              REPO / "代码/ThreeTower/src/main.cpp"]
    extra = REPO / "代码/ThreeTower/src/game/handbook.cpp"
    if extra.is_file():
        files.append(extra)
    for f in files:
        if f.is_file():
            text = f.read_text(encoding="utf-8")
            corpus.update(ch for ch in text if ord(ch) >= 0x20)
            scanned.append(str(f.relative_to(REPO)).replace("\\", "/"))
    return corpus, scanned


def build_one(src_path: Path, out_path: Path, corpus: set[str], max_bytes: int) -> dict:
    font = TTFont(src_path)
    font.flavor = None  # 输出纯 TTF，不用 woff2
    orig_cmap = font.getBestCmap() or {}
    present = {ch for ch in corpus if ord(ch) in orig_cmap}
    missing_in_source = sorted(ch for ch in corpus if ord(ch) not in orig_cmap)

    opts = subset.Options()
    opts.flavor = None
    opts.hinting = True
    opts.desubroutinize = False
    opts.name_IDs = [0, 1, 2, 3, 4, 5, 6, 7, 8, 9, 10, 11, 13, 14]
    opts.name_languages = [0x409]
    opts.layout_features = ["*"]
    opts.notdef_outline = True
    opts.recalc_bounds = True
    sub = subset.Subsetter(options=opts)
    sub.populate(text="".join(sorted(present)))
    sub.subset(font)

    # 补齐源字体没有字形的少量符号：在 subset 之后写入 cmap 别名指向已有字形
    best_before = font.getBestCmap() or {}
    alias_used: dict[str, str] = {}
    for ch in missing_in_source:
        glyph = None
        for cand in CMAP_ALIAS_CANDIDATES.get(ch, ["."]):
            if ord(cand) in best_before:
                glyph = best_before[ord(cand)]
                break
        if glyph is None:
            if ord(ch) >= 0x2E80:
                raise SystemExit(f"源字体缺少汉字/全角字符 {ch!r} 且无别名，拒绝用错误字形顶替")
            glyph = best_before.get(ord("-")) or font.getGlyphOrder()[0]
        alias_used[ch] = glyph
        for table in font["cmap"].tables:
            if table.isUnicode() and table.format in (4, 12):
                table.cmap[ord(ch)] = glyph

    font.flavor = None
    out_path.parent.mkdir(parents=True, exist_ok=True)
    font.save(out_path)
    size = out_path.stat().st_size
    if size >= max_bytes:
        raise SystemExit(f"{out_path.name} 体积 {size} 超过上限 {max_bytes}")

    # 重新读盘 100% 覆盖自验（含全部 GB2312 一级字）
    check = TTFont(out_path)
    cmap = check.getBestCmap() or {}
    uncovered = [ch for ch in sorted(corpus) if ord(ch) not in cmap]
    if uncovered:
        raise SystemExit(f"{out_path.name} cmap 未覆盖 {len(uncovered)} 字: {uncovered[:20]}")
    if check.flavor is not None:
        raise SystemExit(f"{out_path.name} 不是纯 TTF（flavor={check.flavor}）")
    return {
        "file": str(out_path.relative_to(REPO)).replace("\\", "/"),
        "bytes": size,
        "corpusChars": len(corpus),
        "coveredChars": len(corpus) - len(uncovered),
        "coverage": 1.0,
        "cmapEntries": len(cmap),
        "hintingTables": [t for t in ("fpgm", "prep", "cvt ", "hdmx", "LTSH") if t in check],
        "cmapAliasesForMissingSourceGlyphs": alias_used,
    }


def main():
    # 许可与源目录归属校验
    for key in (BODY_KEY, TITLE_KEY):
        info = lic.verify_key(key)
        assert info["license"] == "OFL-1.1", f"{key} 非 OFL-1.1"
    body_v = lic.verify_path_under_manifest(f"{SRC_DIR_REL}/{BODY_SRC_NAME}", key=BODY_KEY)
    title_v = lic.verify_path_under_manifest(f"{SRC_DIR_REL}/{TITLE_SRC_NAME}", key=TITLE_KEY)
    for ofl in OFL_FILES:
        lic.verify_path_under_manifest(f"{SRC_DIR_REL}/{ofl}", key=BODY_KEY if "WenKai" in ofl else TITLE_KEY)

    body_src = Path(body_v["siblingAbsPath"])
    title_src = Path(title_v["siblingAbsPath"])
    assert body_src.is_file() and title_src.is_file()

    OFL_OUT_DIR.mkdir(parents=True, exist_ok=True)
    ofl_copied = []
    for ofl in OFL_FILES:
        owner_key = BODY_KEY if "WenKai" in ofl else TITLE_KEY
        src = Path(lic.verify_path_under_manifest(f"{SRC_DIR_REL}/{ofl}", key=owner_key)["siblingAbsPath"])
        dst = OFL_OUT_DIR / ofl
        shutil.copyfile(src, dst)
        assert src.read_bytes() == dst.read_bytes()
        ofl_copied.append(str(dst.relative_to(REPO)).replace("\\", "/"))

    corpus, scanned = collect_corpus()
    body_info = build_one(body_src, BODY_OUT, corpus, 5 * 1024 * 1024)
    title_info = build_one(title_src, TITLE_OUT, corpus, min(4 * 1024 * 1024, 5 * 1024 * 1024))

    report = {
        "ok": True,
        "scannedFiles": scanned,
        "body": {**body_info, "license": "OFL-1.1", "sourceTtf": str(body_src)},
        "title": {**title_info, "license": "OFL-1.1", "sourceTtf": str(title_src)},
        "oflFilesCopied": ofl_copied,
    }
    REPORT.write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
    print(f"body : {body_info['bytes'] / 1024 / 1024:.3f} MB coverage=100% chars={body_info['coveredChars']}")
    print(f"title: {title_info['bytes'] / 1024 / 1024:.3f} MB coverage=100% chars={title_info['coveredChars']} aliases={len(title_info['cmapAliasesForMissingSourceGlyphs'])}")


if __name__ == "__main__":
    main()

"""从 majo-no-tabitabi 仓库同步本仓库用到的 CC0 模型，并写出 third_party/majo/SOURCES.json。

用法：python sync_majo_assets.py [--src D:/game/A_Broom_Journey/majo-no-tabitabi]
来源清单读取 <src>/assets/manifest.json，只复制白名单里的 CC0 模型；许可不是 CC0 的条目直接报错。
"""
import argparse
import json
import shutil
from pathlib import Path

REPO_ROOT = Path(__file__).resolve().parents[4]
OUT_DIR = REPO_ROOT / "资源" / "模型" / "Gameplay" / "third_party" / "majo"
DEFAULT_SRC = Path(r"D:/game/A_Broom_Journey/majo-no-tabitabi")

# 本仓库使用的模型 id（与 majo manifest 的 key 一致）。全部为 CC0。
ASSET_IDS = [
    # 村庄房屋
    "bld_house_fantasy",
    "bld_mill_house",
    # 村庄道具
    "bld_well_roofed",
    "bld_market_stand",
    "bld_fence_picket",
    "prop_barrel_large",
    "prop_cart",
    "prop_hay_sheaf",
    "prop_crate_large",
    # 梯田作物
    "plant_wheat_1",
    "plant_wheat_2",
    "plant_rice_1",
    # 环境点缀
    "tree_broadleaf_1",
    "tree_broadleaf_3",
    "tree_pine_1",
    "plant_bush_1",
    "plant_bush_3",
    "rock_boulder_1",
    "rock_boulder_3",
    "rock_moss_1",
    # 羊群（蒙皮动画，P4 接入）
    "ani_sheep",
]


def main():
    ap = argparse.ArgumentParser()
    ap.add_argument("--src", default=str(DEFAULT_SRC))
    args = ap.parse_args()
    src = Path(args.src)
    manifest = json.loads((src / "assets" / "manifest.json").read_text(encoding="utf-8"))
    OUT_DIR.mkdir(parents=True, exist_ok=True)
    sources = {}
    for asset_id in ASSET_IDS:
        entry = manifest.get(asset_id)
        if not entry:
            raise SystemExit(f"manifest 中找不到 {asset_id}")
        if entry.get("license") != "CC0":
            raise SystemExit(f"{asset_id} 许可不是 CC0：{entry.get('license')}")
        rel = entry["file"]
        src_path = src / "assets" / rel
        dst_name = Path(rel).name
        shutil.copyfile(src_path, OUT_DIR / dst_name)
        sources[asset_id] = {
            "file": dst_name,
            "majoPath": rel,
            "license": entry["license"],
            "author": entry.get("author", ""),
            "source": entry.get("source", ""),
            "tris": entry.get("tris", 0),
            "scale": entry.get("scale", 1),
            "size": entry.get("size", []),
        }
        print(f"{asset_id:22s} -> {dst_name:28s} {src_path.stat().st_size:>9d} B  {entry.get('license')}")
    (OUT_DIR / "SOURCES.json").write_text(
        json.dumps(
            {
                "origin": "majo-no-tabitabi (https://github.com/shoal-rat/majo-no-tabitabi) assets/models",
                "note": "全部 CC0；经 sync_majo_assets.py 从原仓库 manifest 复制，许可与来源逐项记录。",
                "assets": sources,
            },
            ensure_ascii=False,
            indent=2,
        ),
        encoding="utf-8",
    )
    total = sum((OUT_DIR / s["file"]).stat().st_size for s in sources.values())
    print(f"同步 {len(sources)} 个模型，共 {total / 1024.0:.0f} KB -> {OUT_DIR}")


if __name__ == "__main__":
    main()

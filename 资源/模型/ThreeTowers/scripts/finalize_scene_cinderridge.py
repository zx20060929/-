# -*- coding: utf-8 -*-
# S6 余烬岗内部 — 第 6 轮验收 / 导出 / GLB 校验 / 报告
import os, sys
sys.path.insert(0, os.path.dirname(os.path.abspath(__file__)))
import scene_lib as lib
import build_scene_cinderridge as B

if __name__ == "__main__":
    lib.run_finalize(B.SPEC)

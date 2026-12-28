#!/usr/bin/env python3
"""《三塔之村》Agent 全流程通关脚本。

流程：标题 → 新游戏 →（可选 NPC 对话）→ 风线（S4→S1）→ 水线（S5→S2）
      → 火线（S6→S3）→ 终章 → 摘要 → 返回标题。

约定：
- 解谜、战斗、交互、宝珠、场景切换、终章均走真实游戏逻辑（真实输入/相机/渲染）。
- 仅使用 debug.teleport 做长距离赶路与站位（整局记录在报告 debug_calls 中）。
- 每阶段输出断言与里程碑截图；失败时保存 failure.png 与快照摘要并返回非 0。
"""
from __future__ import annotations

import argparse
import json
import math
import pathlib
import sys
import time
import traceback
from typing import Any, Optional

sys.path.insert(0, str(pathlib.Path(__file__).resolve().parent))
from agent_client import AgentClient, AgentError  # noqa: E402


class FullClearRunner:
    def __init__(self, client: AgentClient, out_dir: pathlib.Path, verbose: bool = False):
        self.c = client
        self.out_dir = out_dir
        self.verbose = verbose
        self.stages: list[dict] = []
        self.started = time.monotonic()
        self.stage_name = "init"
        self.stage_started = self.started

    # ------------------------------------------------------------------ 基础
    def log(self, msg: str) -> None:
        print(msg, flush=True)

    def begin_stage(self, name: str) -> None:
        self.stage_name = name
        self.stage_started = time.monotonic()
        self.log(f"\n=== {name} ===")

    def end_stage(self, ok: bool = True, note: str = "") -> None:
        rec = {
            "name": self.stage_name,
            "ok": bool(ok),
            "wall_seconds": round(time.monotonic() - self.stage_started, 2),
            "note": note,
        }
        self.stages.append(rec)
        self.log(f"--- {self.stage_name}: {'PASS' if ok else 'FAIL'} ({rec['wall_seconds']}s) {note}")

    def shot(self, name: str) -> str:
        try:
            path = self.c.screenshot(name)
            self.log(f"  [shot] {path}")
            return path
        except Exception as e:
            self.log(f"  [shot failed] {name}: {e}")
            return ""

    def tp(self, target: Any, offset: Optional[list[float]] = None) -> dict:
        return self.c.debug("teleport", target=target, offset=offset)

    def tp_point(self, x: float, y: float, z: float) -> dict:
        return self.c.debug("teleport", target={"kind": "point", "pos": [x, y, z]})

    # ------------------------------------------------------------------ 模态 / 场景
    def ensure_playing(self, timeout: float = 40.0, preserve_ending: bool = False) -> dict:
        """处理叙事/演出/日记/渐黑/死亡/暂停，直到回到可操作状态（或终章状态）。"""
        deadline = time.monotonic() + timeout
        last_mode = "?"
        while time.monotonic() < deadline:
            o = self.c.observe()
            m = o["mode"]
            last_mode = m
            if m == "playing":
                return o
            if m == "story":
                if preserve_ending and o["story"]["name"] == "ending":
                    return o
                self.c.ui("skip_story")
            elif m == "cinematic":
                self.c.ui("skip_cinematic")
            elif m == "diary":
                self.c.ui("close_diary")
            elif m == "ending_summary":
                return o
            elif m == "title":
                raise AssertionError("unexpectedly returned to title menu")
            elif m == "dialogue":
                raise AssertionError(f"unexpected dialogue left open: {o['dialogue']['id']}")
            elif m in ("death", "fade"):
                self.c.step(frames=6)
            elif m == "paused":
                self.c.ui("resume")
            else:
                self.c.step(frames=3)
        raise AssertionError(f"ensure_playing timeout (mode={last_mode})")

    def leave_indoor(self) -> dict:
        o = self.ensure_playing()
        if o["scene"]["kind"] != "indoor":
            return o
        cps = [a for a in o["anchors"] if a["name"].startswith("ANCHOR_checkpoint")]
        if cps:
            self.tp("anchor:" + cps[0]["name"])
            self.c.step(frames=3)
        o = self.c.observe()
        assert o["exit"].get("found"), "indoor scene has no exit anchor"
        self.tp("anchor:" + o["exit"]["anchor"])
        o = self.c.wait_for(
            lambda s: s["scene"]["kind"] == "outdoor" and s["mode"] == "playing",
            timeout=30.0,
            description="exit to outdoor",
        )
        return self.ensure_playing()

    def enter_door(self, door_id: str, expect_scene: str) -> dict:
        o = self.ensure_playing()
        doors = [d for d in o["doors"] if d["id"] == door_id]
        assert doors, f"door not found: {door_id}"
        d = doors[0]
        assert d["found"] and d["gate_open"], f"door {door_id} locked (requires_orb={d['requires_orb']})"
        self.tp("anchor:" + d["anchor"])
        self.c.wait_for(
            lambda s: s["scene"]["id"] == expect_scene and s["mode"] == "playing",
            timeout=40.0,
            description=f"enter {door_id} -> {expect_scene}",
        )
        o = self.ensure_playing()
        assert o["scene"]["id"] == expect_scene, f"scene mismatch: {o['scene']['id']}"
        return o

    def heal_at_arena(self) -> dict:
        """利用真实检查点交互回满生命（守护者战斗前常用；同时隔离一次攻击距离）。"""
        o = self.c.observe()
        cps = [a for a in o["anchors"] if a["name"].startswith("ANCHOR_checkpoint")]
        if cps:
            best = max(cps, key=lambda a: (round(a["pos"][2], 2), a["name"]))
            self.tp("anchor:" + best["name"])
            self.c.step(frames=2)
        return self.c.observe()

    def safe_point_near(self, cx: float, cy: float, cz: float, radius: float) -> dict:
        """在 (cx, cy) 周围找有地面支撑的站位：传送后步进 3 帧，要求 grounded 且未明显下坠。"""
        for ang in (90, 60, 120, 45, 135, 0, 180, 30, 150, 270, 225, 315):
            for rad in (radius, radius - 1.5, radius + 1.5):
                if rad <= 0.5:
                    continue
                a = math.radians(ang)
                x, y = cx + rad * math.cos(a), cy + rad * math.sin(a)
                try:
                    self.tp_point(x, y, cz)
                except AgentError:
                    continue
                o = self.c.step(frames=3)
                if o["mode"] != "playing" or o["player"]["dead"]:
                    self.ensure_playing()
                    continue
                pp = o["player"]["pos"]
                if o["player"].get("grounded", True) and abs(pp[2] - cz) <= 0.25:
                    return o
        return self.c.observe()

    # ------------------------------------------------------------------ 战斗
    def kill_minions(self, targets: list[tuple[str, str]], tag: str) -> None:
        """击杀普通杂兵。targets: [(enemy_id, element)]。自动寻找可站立且不被水淹的传送点。"""
        directions = [270, 0, 180, 315, 45, 225, 135, 90]
        radii = (6.5, 5.5, 7.5)
        for eid, elem in targets:
            killed = False
            for attempt in range(30):
                o = self.ensure_playing()
                e = next((x for x in o["enemies"] if x["id"] == eid), None)
                if e is None or not e["alive"]:
                    killed = True
                    break
                if o["player"]["dead"]:
                    continue
                base = e["pos"]
                cast_ok = False
                for ang in directions:
                    if cast_ok:
                        break
                    for rad in radii:
                        a = math.radians(ang)
                        pos = [base[0] + rad * math.cos(a), base[1] + rad * math.sin(a), base[2]]
                        try:
                            self.tp_point(*pos)
                        except AgentError:
                            continue
                        o2 = self.c.step(frames=2)
                        if o2["mode"] != "playing" or o2["player"]["dead"]:
                            self.ensure_playing()
                            continue
                        pp = o2["player"]["pos"]
                        if abs(pp[2] - pos[2]) > 1.2:
                            continue  # 无地面支撑（坠落中）
                        e2 = next((x for x in o2["enemies"] if x["id"] == eid), None)
                        if not e2 or not e2["alive"]:
                            cast_ok = True
                            killed = True
                            break
                        before_hits = e2["same_hits_taken"] + e2["other_hits_taken"]
                        try:
                            r = self.c.cast("actor:" + eid, element=elem, mode="basic", wait=3.0)
                        except AgentError as ex:
                            if ex.code in ("WRONG_MODE", "DEAD"):
                                self.ensure_playing()
                                continue
                            raise
                        e3 = next(x for x in r["enemies"] if x["id"] == eid)
                        after_hits = e3["same_hits_taken"] + e3["other_hits_taken"]
                        if not e3["alive"] or e3["hp"] < e2["hp"] - 1e-4 or after_hits > before_hits:
                            cast_ok = True
                        if cast_ok:
                            break
                if not cast_ok and attempt >= 5:
                    # 兜底：从最近检查点方向尝试一次
                    self.log(f"  [warn] {eid} auto-stand retry attempt={attempt}")
            if not killed:
                o = self.ensure_playing()
                e = next((x for x in o["enemies"] if x["id"] == eid), None)
                killed = bool(e and not e["alive"])
            assert killed, f"{tag}: minion {eid} still alive"
            self.ensure_playing()
            self.log(f"  [ok] {eid} defeated")

    def fight_captain(self, tag: str, element: str, trigger_anchor: str) -> dict:
        self.tp("anchor:" + trigger_anchor)
        o = self.ensure_playing()
        for _ in range(5):
            if o["boss"]["phase"] != "dormant":
                break
            self.c.step(frames=6)
            o = self.ensure_playing(preserve_ending=True)
            if o["boss"]["phase"] == "dormant":
                self.tp("anchor:" + trigger_anchor)
                self.c.step(frames=4)
                o = self.ensure_playing(preserve_ending=True)
        assert o["boss"]["phase"] != "dormant" or o["boss"]["defeated"], f"{tag}: captain did not activate"
        for it in range(180):
            o = self.ensure_playing(preserve_ending=True)
            b = o["boss"]
            if b["defeated"] or b["phase"] in ("outro", "done"):
                break
            if o["player"]["dead"]:
                continue
            if b["phase"] == "dormant":
                self.tp("anchor:" + trigger_anchor)
                self.c.step(frames=4)
                continue
            be = next((x for x in o["enemies"] if x["is_boss"]), None)
            if be is None:
                continue
            bx, by, bz = be["pos"]
            self.tp_point(bx, by - 8.0, bz)
            o2 = self.c.observe()
            if o2["mode"] != "playing" or o2["player"]["dead"]:
                self.ensure_playing(preserve_ending=True)
                continue
            try:
                self.c.cast("actor:boss", element=element, mode="basic", wait=2.5)
            except AgentError as ex:
                if ex.code in ("WRONG_MODE", "DEAD"):
                    self.ensure_playing(preserve_ending=True)
                    continue
                raise
            if self.verbose and it % 5 == 0:
                b2 = self.c.observe()["boss"]
                self.log(f"  [cap] {tag} it={it} phase={b2['phase']} hp_frac={b2['hp_fraction']:.2f}")
        else:
            raise AssertionError(f"{tag}: captain fight timeout")
        o = self.ensure_playing(preserve_ending=True)
        if o["mode"] == "story" or o["mode"] == "ending_summary":
            # 异常：队长战不应直接触发终章
            raise AssertionError(f"{tag}: unexpected ending state after captain")
        assert o["boss"]["defeated"], f"{tag}: captain not defeated"
        return o

    def fight_guardian(self, tag: str, element: str, trigger_anchor: str, preserve_ending: bool = False) -> dict:
        self.tp("anchor:" + trigger_anchor)
        o = self.ensure_playing(preserve_ending=preserve_ending)
        for _ in range(5):
            if o["mode"] != "playing" or o["boss"]["phase"] != "dormant" or o["boss"]["defeated"]:
                break
            self.c.step(frames=6)
            o = self.ensure_playing(preserve_ending=preserve_ending)
        for it in range(240):
            o = self.ensure_playing(preserve_ending=preserve_ending)
            if o["mode"] in ("story", "ending_summary"):
                break
            b = o["boss"]
            if b["defeated"] or b["phase"] in ("outro", "done"):
                break
            if o["player"]["dead"]:
                continue
            if b["phase"] == "dormant":
                self.tp("anchor:" + trigger_anchor)
                self.c.step(frames=4)
                continue
            be = next((x for x in o["enemies"] if x["is_boss"]), None)
            if be is None:
                continue
            floor_z = be["pos"][2]
            if b["shield_washing"]:
                idx = b["next_shield_index"]
                points = b["shield_points"]
                if idx < 0 or idx >= len(points):
                    self.c.step(frames=3)
                    continue
                pt = points[idx]
                pid = pt["target_id"]
                # P0-09：不再每点一盏灯都传送回检查点回血；仅血量告急（<=3 心）才回检查点。
                if o["player"]["hp_half"] <= 6:
                    o = self.heal_at_arena()
                else:
                    self.c.step(frames=1)
                    o = self.c.observe()
                if o["mode"] != "playing":
                    continue
                if tag == "S3":
                    # AshGuard：站在最高层检查点（checkpoint_04）即可覆盖四盏灯（<=14m）。
                    pass
                else:
                    self.tp_point(pt["pos"][0], pt["pos"][1] - 5.5, floor_z)
                try:
                    # G6 守护者：磨盘 / 泥沼怪 need 2.0s / 3.0s 的持续通道（decay 1.5/s），一次按住必须盖满；
                    # 灰烬守卫灯座只需 0.3s，沿用默认 1.2s 喷射即可。
                    r = self.c.cast(
                        "target:" + pid,
                        element=element,
                        mode="charged",
                        wait=5.0,
                        hold_s=(3.4 if tag in ("S1", "S2") else None),
                    )
                except AgentError as ex:
                    if ex.code in ("WRONG_MODE", "DEAD"):
                        self.ensure_playing(preserve_ending=preserve_ending)
                        continue
                    raise
                if self.verbose:
                    b2 = r["boss"]
                    lit = [i for i, p in enumerate(b2["shield_points"]) if p["hidden"]]
                    self.log(
                        f"  [shield] {tag} it={it} target={pid} -> idx={b2['next_shield_index']} "
                        f"phase={b2['phase']} lit={lit} hp={r['player']['hp_half']}"
                    )
            elif b["window_open"]:
                o = self.heal_at_arena()
                if o["mode"] != "playing":
                    continue
                be = next((x for x in o["enemies"] if x["is_boss"]), be)
                bx, by, bz = be["pos"]
                # 站位必须落在有地面支撑的场地内：Boss 会移动，固定方向偏移可能踩空坠落（坠亡即重置战斗）。
                self.safe_point_near(bx, by, bz, 5.5)
                try:
                    self.c.cast("actor:boss", element=element, mode="basic", wait=3.0)
                except AgentError as ex:
                    if ex.code in ("WRONG_MODE", "DEAD"):
                        self.ensure_playing(preserve_ending=preserve_ending)
                        continue
                    raise
                if self.verbose and it % 4 == 0:
                    b2 = self.c.observe()["boss"]
                    self.log(f"  [window] {tag} it={it} phase={b2['phase']} gate={b2['damage_gate_remaining']:.1f}")
            elif b.get("enraged") or b["damage_gate_remaining"] < 0.0:
                # 狂怒阶段（二轮窗口超时）：伤害门已移除，正常基础施法输出兜底。
                o = self.heal_at_arena()
                if o["mode"] != "playing":
                    continue
                be = next((x for x in o["enemies"] if x["is_boss"]), be)
                bx, by, bz = be["pos"]
                self.safe_point_near(bx, by, bz, 5.5)
                try:
                    self.c.cast("actor:boss", element=element, mode="basic", wait=3.0)
                except AgentError as ex:
                    if ex.code in ("WRONG_MODE", "DEAD"):
                        self.ensure_playing(preserve_ending=preserve_ending)
                        continue
                    raise
            else:
                self.c.step(frames=6)
        else:
            raise AssertionError(f"{tag}: guardian fight timeout")
        if not preserve_ending:
            o = self.ensure_playing()
            assert o["boss"]["defeated"], f"{tag}: guardian not defeated"
        return o

    # ------------------------------------------------------------------ 取宝珠 / 解谜
    def take_orb(self, interaction_id: str, orb: str) -> dict:
        o = self.ensure_playing()
        it = next((i for i in o["interactables"] if i["id"] == interaction_id), None)
        assert it is not None, f"interaction not found: {interaction_id}"
        assert it["available"], f"{interaction_id} not available yet"
        x, y, z = it["pos"]
        self.tp_point(x, y - 2.0, z)
        o = self.ensure_playing()
        r = self.c.interact(interaction_id, approach=False)
        assert orb in r["progress"]["orbs"], f"orb {orb} not granted"
        self.log(f"  [ok] orb {orb} granted; scene={r['scene']['id']} toast={r['last_toast']}")
        return r

    def cast_until_solved(
        self,
        puzzle_id: str,
        target: str,
        element: str,
        mode: str,
        stands: list[list[float]],
        tag: str,
        element_for_check: bool = True,
    ) -> dict:
        for attempt in range(6):
            o = self.ensure_playing()
            solved = next((p["solved"] for p in o["puzzles"] if p["id"] == puzzle_id), False)
            if solved:
                return o
            pos = stands[attempt % len(stands)]
            self.tp_point(*pos)
            o = self.ensure_playing()
            try:
                r = self.c.cast(target, element=element if element_for_check else None, mode=mode, wait=5.0)
            except AgentError as ex:
                if ex.code in ("WRONG_MODE", "DEAD"):
                    continue
                raise
            o = self.ensure_playing()
            pz = next((p for p in o["puzzles"] if p["id"] == puzzle_id), None)
            if pz and pz["solved"]:
                self.log(f"  [ok] {puzzle_id} solved via {target} ({mode})")
                return o
            if self.verbose:
                self.log(f"  [retry] {tag} {puzzle_id} attempt={attempt} pz={pz}")
        raise AssertionError(f"{tag}: puzzle {puzzle_id} not solved")

    # ------------------------------------------------------------------ 阶段
    def stage_start(self) -> dict:
        self.begin_stage("S0 启动与标题/新游戏")
        hello = self.c.hello()
        self.c.step(frames=6)   # 标题菜单首帧完成布局/淡入
        o = self.c.observe()
        assert o["mode"] == "title", f"expected title menu, got {o['mode']}"
        assert not o["progress"]["orbs"], "fresh run should have no orbs"
        self.shot("00_title")
        self.c.ui("new_game")
        o = self.c.observe()
        assert o["mode"] == "story" and o["story"]["name"] == "opening", f"opening story missing: {o['mode']}"
        self.c.ui("skip_story")
        o = self.ensure_playing()
        assert o["scene"]["id"] == "outdoor" and o["mode"] == "playing"
        start_pos = o["player"]["pos"]
        # 顺带覆盖村庄 NPC 对话（模态键 1/2 选择 + E 关闭）
        try:
            self.tp_point(4.5, 1.0, 11.0)
            o = self.ensure_playing()
            r = self.c.interact("M6_npc_chief", approach=False)
            if r["dialogue"]["open"]:
                self.c.ui("dialogue_choice_1")
                self.c.ui("close_dialogue")
                o = self.ensure_playing()
                if self.verbose:
                    self.log("  [ok] village chief dialogue choice/close")
            else:
                self.log("  [warn] village chief dialogue did not open; continuing")
        except AgentError as ex:
            self.log(f"  [warn] village dialogue skipped: {ex.code} {ex.message}")
            self.ensure_playing()
        self.shot("01_outdoor_village")
        self.end_stage(True, f"protocol={hello.get('protocol')} start_pos={start_pos}")
        return o

    def stage_s4(self) -> dict:
        self.begin_stage("S1 风线堡垒 · S4 风语哨垒")
        self.enter_door("gate_windwatch", "scene_wind_outpost")
        self.kill_minions(
            [("S4_shade_01", "wind"), ("S4_shade_02", "wind"), ("S4_knight_01", "wind"), ("S4_knight_02", "wind")],
            "S4",
        )
        self.shot("s4_minions_cleared")
        bells = [
            ("S4_bell_01", [-8.0, 40.0, 0.0]),
            ("S4_bell_02", [8.0, 46.0, 0.0]),
            ("S4_bell_03", [-3.0, 51.0, 0.0]),
        ]
        for bid, stand in bells:
            self.tp_point(*stand)
            o = self.ensure_playing()
            r = self.c.cast("target:" + bid, element="wind", mode="basic", wait=3.0)
            pz = next(p for p in r["puzzles"] if p["id"] == "S4_bell_gate")
            self.log(f"  [bell] {bid} seq={pz['seq_index']}/{pz['seq_len']} solved={pz['solved']}")
            self.ensure_playing()
        o = self.ensure_playing()
        pz = next(p for p in o["puzzles"] if p["id"] == "S4_bell_gate")
        assert pz["solved"], "S4_bell_gate not solved"
        self.shot("s4_bell_gate_open")
        self.fight_captain("S4", "wind", "ANCHOR_checkpoint_WindOutpost_03")
        o = self.ensure_playing()
        assert "boss:S4_captain" in o["progress"]["flags"], "missing boss:S4_captain"
        self.shot("s4_captain_defeated")
        o = self.take_orb("S4_orb_wind", "wind")
        assert "diary.WindOutpost_02" in o["progress"]["diaries"], "S4 orb diary missing"
        self.end_stage(True, "bells+2 minions+captain+wind orb")
        return o

    def stage_s1(self) -> dict:
        self.begin_stage("S2 风车磨坊 · S1")
        self.leave_indoor()
        self.enter_door("door_windmill", "scene_windmill")
        self.cast_until_solved("S1_vane", "target:S1_vane", "wind", "charged", [[0.0, -2.0, 0.0], [0.0, -3.0, 0.0]], "S1")
        self.c.wait(1.0)
        o = self.ensure_playing()
        assert next(p for p in o["puzzles"] if p["id"] == "S1_lift")["solved"], "S1_lift chain not solved"
        # G4 去 E：追踪木箱实时 arc 位置，用风基础弹连续吹推压板 → S1_door / S1_path_open 自动 chain
        crate_ok = False
        for attempt in range(12):
            o = self.ensure_playing(preserve_ending=True)
            if next(p for p in o["puzzles"] if p["id"] == "S1_crate")["solved"]:
                crate_ok = True
                break
            if o["mode"] != "playing":
                continue
            tmap = {t["id"]: t["center"] for t in o.get("targets", [])}
            tc = tmap.get("S1_crate", [-7.39, 1.3, 7.72])
            self.tp_point(tc[0] - 2.2, tc[1] - 1.4, 7.0)
            o = self.ensure_playing(preserve_ending=True)
            if o["mode"] != "playing":
                continue
            try:
                r = self.c.cast("target:S1_crate", element="wind", mode="basic", wait=2.2)
            except AgentError as ex:
                if ex.code in ("WRONG_MODE", "DEAD"):
                    continue
                raise
            if next(p for p in r["puzzles"] if p["id"] == "S1_crate")["solved"]:
                crate_ok = True
                break
        assert crate_ok, "S1_crate not solved by wind push"
        self.c.wait(1.8)
        o = self.ensure_playing()
        pz_ids = {p["id"]: p["solved"] for p in o["puzzles"]}
        assert pz_ids.get("S1_path_open"), f"S1_path_open missing: {pz_ids}"
        self.shot("s1_core_door_open")
        self.fight_guardian("S1", "wind", "ANCHOR_checkpoint_03")
        o = self.ensure_playing()
        assert "boss:S1_millstone" in o["progress"]["flags"], "missing boss:S1_millstone"
        assert o["progress"]["clean"][0], "clean[0] not set after Millstone"
        assert o["progress"]["seal_broken"][0], "seal_broken[0] not set"
        self.shot("s1_millstone_liberated")
        self.end_stage(True, "vane/lift/crate/door + Millstone + clean[0]")
        return o

    def stage_s5(self) -> dict:
        self.begin_stage("S3 水线堡垒 · S5 潮闸堡")
        self.leave_indoor()
        self.enter_door("gate_tidegate", "scene_tide_fort")
        self.kill_minions(
            [("S5_shade_01", "water"), ("S5_shade_02", "water"), ("S5_knight_01", "wind"), ("S5_knight_02", "wind")],
            "S5",
        )
        self.shot("s5_minions_cleared")
        # 注水阀：水基础命中两次 -> counter=2 -> 浮桥/内门开启
        for i in range(2):
            self.tp_point(-9.6, 38.0, 0.9)
            self.ensure_playing()
            r = self.c.cast("target:S5_valve_fill", element="water", mode="basic", wait=3.0)
            pz = next(p for p in r["puzzles"] if p["id"] == "S5_tide_valve")
            self.log(f"  [valve] mode=basic counter={pz['counter']} solved={pz['solved']}")
        self.c.wait(0.5)
        o = self.ensure_playing()
        pz = next(p for p in o["puzzles"] if p["id"] == "S5_tide_valve")
        assert pz["solved"], "S5_tide_valve not solved"
        assert o["progress"]["tide_level"] == 2, f"tide_level expected 2, got {o['progress']['tide_level']}"
        self.shot("s5_tide_valve_solved")
        self.fight_captain("S5", "water", "ANCHOR_checkpoint_TideFort_03")
        o = self.ensure_playing()
        assert "boss:S5_captain" in o["progress"]["flags"], "missing boss:S5_captain"
        self.shot("s5_captain_defeated")
        o = self.take_orb("S5_orb_water", "water")
        self.end_stage(True, "4 minions+valve=2+captain+water orb")
        return o

    def stage_s2(self) -> dict:
        self.begin_stage("S4 水车磨坊 · S2")
        self.leave_indoor()
        self.enter_door("door_watermill", "scene_watermill")
        self.cast_until_solved("S2_trough", "target:S2_trough", "water", "charged", [[1.0, 2.0, 0.0], [1.0, 1.0, 0.0]], "S2")
        self.c.wait(1.5)
        o = self.ensure_playing()
        pz0 = {p["id"]: p["solved"] for p in o["puzzles"]}
        assert pz0.get("S2_well"), "S2_well chain should auto-solve after S2_trough"
        # G4 去 E：站上浮台自动乘上二层（停留 0.7s 后启动，~4.5s 到位）
        rode_up = False
        for _ in range(4):
            self.tp_point(-8.0, 0.0, 0.05)
            self.c.wait(5.5)
            o = self.ensure_playing()
            if o["player"]["pos"][2] > 6.3:
                rode_up = True
                break
        assert rode_up, f"S2 float platform did not carry player to floor 2: {o['player']['pos']}"
        self.shot("s2_float_platform_top")
        self.cast_until_solved("S2_tank", "target:S2_tank_l", "water", "charged", [[-2.5, -3.0, 7.0], [-2.5, -4.0, 7.0]], "S2")
        self.c.wait(1.6)
        o = self.ensure_playing()
        assert next(p for p in o["puzzles"] if p["id"] == "S2_switch")["solved"], "S2_switch chain not solved"
        pz_ids = {p["id"]: p["solved"] for p in o["puzzles"]}
        assert pz_ids.get("S2_path_open"), f"S2_path_open missing: {pz_ids}"
        self.shot("s2_core_door_open")
        self.fight_guardian("S2", "water", "ANCHOR_checkpoint_Watermill_03")
        o = self.ensure_playing()
        assert "boss:S2_sludge" in o["progress"]["flags"], "missing boss:S2_sludge"
        assert o["progress"]["clean"][1], "clean[1] not set after Sludge"
        assert o["progress"]["seal_broken"][1], "seal_broken[1] not set"
        self.shot("s2_sludge_liberated")
        self.end_stage(True, "trough/well/tank/climb/switch + Sludge + clean[1]")
        return o

    def stage_s6(self) -> dict:
        self.begin_stage("S5 火线堡垒 · S6 余烬岗")
        self.leave_indoor()
        self.enter_door("gate_emberhold", "scene_cinder_ridge")
        self.kill_minions(
            [("S6_shade_01", "fire"), ("S6_shade_02", "fire"), ("S6_knight_01", "wind"), ("S6_knight_02", "wind")],
            "S6",
        )
        self.shot("s6_minions_cleared")
        braziers = [
            ("S6_brazier_01", [0.0, 33.0, 3.2]),
            ("S6_brazier_02", [8.0, 41.0, 3.2]),
            ("S6_brazier_03", [-8.0, 41.0, 3.2]),
            ("S6_brazier_04", [0.0, 49.0, 3.2]),
        ]
        for bid, stand in braziers:
            ok = False
            for attempt in range(3):
                self.tp_point(*stand)
                o = self.ensure_playing()
                try:
                    r = self.c.cast("target:" + bid, element="fire", mode="basic", wait=3.0)
                except AgentError as ex:
                    if ex.code in ("WRONG_MODE", "DEAD"):
                        continue
                    raise
                pz = next(p for p in r["puzzles"] if p["id"] == "S6_brazier_gate")
                self.log(f"  [brazier] {bid} seq={pz['seq_index']}/{pz['seq_len']} solved={pz['solved']}")
                if pz["seq_index"] > 0 or pz["solved"]:
                    ok = True
                    break
            assert ok, f"S6 brazier {bid} did not light"
            self.c.wait(0.4)
            self.ensure_playing()
        o = self.ensure_playing()
        pz = next(p for p in o["puzzles"] if p["id"] == "S6_brazier_gate")
        assert pz["solved"], "S6_brazier_gate not solved"
        self.shot("s6_brazier_gate_open")
        self.fight_captain("S6", "fire", "ANCHOR_checkpoint_CinderRidge_03")
        o = self.ensure_playing()
        assert "boss:S6_captain" in o["progress"]["flags"], "missing boss:S6_captain"
        self.shot("s6_captain_defeated")
        o = self.take_orb("S6_orb_fire", "fire")
        assert "diary.CinderRidge_02" in o["progress"]["diaries"], "S6 orb diary missing"
        self.end_stage(True, "4 minions+braziers 1..4+captain+fire orb")
        return o

    def stage_s3(self) -> dict:
        self.begin_stage("S6 烽火塔 · S3")
        self.leave_indoor()
        self.enter_door("door_beacon", "scene_beacon")
        o = self.ensure_playing(preserve_ending=True)
        # 注意：S3 entry 与 boss 触发点 checkpoint_04 水平接近，进入后 boss intro 可能已触发（真实逻辑）。
        targets = {t["id"]: t["center"] for t in o["targets"]}
        braziers = [
            ("S3_brazier_01", [targets["S3_brazier_01"][0] + 4.0, targets["S3_brazier_01"][1], targets["S3_brazier_01"][2]]),
            ("S3_brazier_02", [targets["S3_brazier_02"][0] + 2.8, targets["S3_brazier_02"][1] + 2.8, targets["S3_brazier_02"][2]]),
            ("S3_brazier_03", [targets["S3_brazier_03"][0] + 2.8, targets["S3_brazier_03"][1] + 2.8, targets["S3_brazier_03"][2]]),
        ]
        for tid, stand in braziers:
            solved = False
            for attempt in range(4):
                self.tp_point(*stand)
                o = self.ensure_playing(preserve_ending=True)
                if o["mode"] != "playing":
                    continue
                try:
                    r = self.c.cast("target:" + tid, element="fire", mode="basic", wait=3.0)
                except AgentError as ex:
                    if ex.code in ("WRONG_MODE", "DEAD"):
                        continue
                    raise
                pz = next(p for p in r["puzzles"] if p["id"] == tid)
                self.log(f"  [brazier] {tid} progress={pz['progress']} solved={pz['solved']}")
                if pz["solved"]:
                    solved = True
                    break
            assert solved, f"S3 brazier {tid} not lit"
            self.c.wait(0.4)
        # G3：每层先点火盆再烧藤蔓（火盆不自动去藤；烧毁写入 flag S3:vineBurnedX）
        for i in range(1, 4):
            tid = f"S3_vine_0{i}"
            flag_key = f"S3:vineBurned{i}"
            fallback = [5.545, 3.2, 4.27 + (i - 1) * 9.0]
            vine_ok = False
            for attempt in range(5):
                o = self.ensure_playing(preserve_ending=True)
                if flag_key in o.get("progress", {}).get("flags", []):
                    vine_ok = True
                    break
                if o["mode"] != "playing":
                    continue
                tmap = {t["id"]: t["center"] for t in o.get("targets", [])}
                tp = tmap.get(tid, fallback)
                # 藤蔓位于东侧螺旋踏步旁：从南侧踏步平视 +Y 射火视线无遮挡（西侧会被螺旋梯踏步挡住）
                offsets = [(0.0, -2.8, -1.07), (-1.4, -2.5, -1.0), (0.8, -2.6, -0.9)]
                ox, oy, oz = offsets[attempt % len(offsets)]
                self.tp_point(tp[0] + ox, tp[1] + oy, tp[2] + oz)
                o = self.ensure_playing(preserve_ending=True)
                if o["mode"] != "playing":
                    continue
                try:
                    r = self.c.cast("target:" + tid, element="fire", mode="basic", wait=2.5)
                except AgentError as ex:
                    if ex.code in ("WRONG_MODE", "DEAD"):
                        continue
                    raise
                vine_ok = flag_key in r.get("progress", {}).get("flags", [])
                if vine_ok:
                    self.log(f"  [vine] {tid} burned (brazier lit first)")
                    break
            assert vine_ok, f"{tid} not burned after brazier lit"
        # 干草带：火点燃 → 风助燃
        hay_solved = False
        for attempt in range(4):
            self.tp_point(5.2, 5.8, 32.8)
            o = self.ensure_playing(preserve_ending=True)
            if o["mode"] != "playing":
                continue
            pz = next((p for p in o["puzzles"] if p["id"] == "S3_hay_ignite"), None)
            if pz and pz["solved"]:
                hay_solved = True
                break
            try:
                r = self.c.cast("target:S3_hay", element="fire", mode="basic", wait=3.0)
            except AgentError as ex:
                if ex.code in ("WRONG_MODE", "DEAD"):
                    continue
                raise
            if next(p for p in r["puzzles"] if p["id"] == "S3_hay_ignite")["solved"]:
                hay_solved = True
                break
        assert hay_solved, "S3_hay_ignite not solved"
        spread_solved = False
        for attempt in range(14):
            o = self.ensure_playing(preserve_ending=True)
            if o["mode"] != "playing":
                continue
            # 站到干草东侧（火场→远端火盆连线反方向），风把球沿火蔓延路径吹向对岸远端火盆
            self.tp_point(5.2, 5.8, 32.8)
            o = self.ensure_playing(preserve_ending=True)
            if o["mode"] != "playing":
                continue
            try:
                if attempt % 3 == 0:
                    self.c.cast("target:S3_hay", element="fire", mode="basic", wait=0.8)
                r = self.c.cast("target:S3_hay", element="wind", mode="basic", wait=2.2)
            except AgentError as ex:
                if ex.code in ("WRONG_MODE", "DEAD"):
                    continue
                raise
            if next(p for p in r["puzzles"] if p["id"] == "S3_hay_spread")["solved"]:
                spread_solved = True
                break
        assert spread_solved, "S3_hay_spread not solved"
        o = self.ensure_playing(preserve_ending=True)
        pz_ids = {p["id"]: p["solved"] for p in o["puzzles"]}
        assert pz_ids.get("S3_path_open"), f"S3_path_open missing: {pz_ids}"
        self.shot("s3_bridge_open")
        # AshGuard（保留终章，不自动跳过 ending 叙事）
        self.fight_guardian("S3", "fire", "ANCHOR_checkpoint_Beacon_04", preserve_ending=True)
        o = self.ensure_playing(preserve_ending=True)
        # 等 Boss 结束 / 终章叙事 / 摘要出现
        deadline = time.monotonic() + 40.0
        while time.monotonic() < deadline:
            o = self.c.observe()
            if o["mode"] == "story" and o["story"]["name"] == "ending":
                break
            if o["mode"] == "ending_summary":
                break
            if o["mode"] == "cinematic":
                self.c.ui("skip_cinematic")
            elif o["mode"] == "story":
                self.c.ui("skip_story")
            elif o["mode"] in ("death", "fade"):
                self.c.step(frames=6)
            else:
                self.c.step(frames=6)
        assert o["progress"]["clean"][2], "clean[2] not set after AshGuard"
        assert "boss:S3_ashguard" in o["progress"]["flags"], "missing boss:S3_ashguard"
        assert "m6:finale" in o["progress"]["flags"], "m6:finale flag missing"
        if o["mode"] == "story" and o["story"]["name"] == "ending":
            self.log(f"  [ending] story active lines={o['story']['line_count']}")
            self.shot("s7_ending_story")
            self.c.ui("skip_story")
        o = self.c.wait_for(
            lambda s: s["mode"] == "ending_summary" or (s["mode"] == "story" and s["story"]["name"] == "ending"),
            timeout=20.0,
            description="ending summary",
        )
        if o["mode"] == "story":
            self.c.ui("skip_story")
            o = self.c.wait_for(lambda s: s["mode"] == "ending_summary", timeout=20.0, description="ending summary")
        assert o["mode"] == "ending_summary", f"ending summary not reached: {o['mode']}"
        self.log(f"  [ending] summary play_time={o['ending_summary']['play_time']} deaths={o['ending_summary']['death_count']} diaries={o['ending_summary']['diary_count']}/{o['ending_summary']['diary_total']}")
        self.shot("s7_ending_summary")
        self.c.ui("ending_return")
        o = self.c.observe()
        assert o["mode"] == "title", f"did not return to title: {o['mode']}"
        assert o["progress"]["clean"] == [True, True, True], f"clean != all true: {o['progress']['clean']}"
        self.shot("s7_title_after_clear")
        self.end_stage(True, "S3 puzzles+AshGuard+ending story+summary+return title")
        return o

    # ------------------------------------------------------------------ 总控
    def run(self) -> bool:
        ok = True
        try:
            self.stage_start()
        except Exception as e:
            ok = False
            self.end_stage(False, f"{type(e).__name__}: {e}")
            self.log(traceback.format_exc())
            self._capture_failure()
            return False
        stages = [
            self.stage_s4,
            self.stage_s1,
            self.stage_s5,
            self.stage_s2,
            self.stage_s6,
            self.stage_s3,
        ]
        for fn in stages:
            try:
                fn()
            except Exception as e:
                ok = False
                self.end_stage(False, f"{type(e).__name__}: {e}")
                self.log(traceback.format_exc())
                self._capture_failure()
                break
        return ok

    def _capture_failure(self) -> None:
        try:
            self.shot("failure")
            o = self.c.observe()
            summary = {
                "mode": o.get("mode"),
                "scene": o.get("scene"),
                "player": o.get("player"),
                "boss": {k: v for k, v in o.get("boss", {}).items() if k != "shield_points"},
                "progress": o.get("progress"),
                "last_toast": o.get("last_toast"),
                "enemies": [
                    {k: e[k] for k in ("id", "kind", "alive", "dormant", "hp", "pos", "distance") if k in e}
                    for e in o.get("enemies", [])
                ],
                "puzzles": [
                    {k: p[k] for k in ("id", "solved", "seq_index", "progress", "counter") if k in p}
                    for p in o.get("puzzles", [])
                ],
            }
            self.log("[failure snapshot] " + json.dumps(summary, ensure_ascii=False))
        except Exception as e:
            self.log(f"[failure snapshot failed] {e}")


def main() -> int:
    ap = argparse.ArgumentParser(description="ThreeTower Agent full clear")
    ap.add_argument("--exe", default=None, help="ThreeTower.exe path (default: 代码/ThreeTower/x64/Release/ThreeTower.exe)")
    ap.add_argument("--out", default=None, help="output directory (default: temp dir)")
    ap.add_argument("--verbose", action="store_true")
    ap.add_argument("--keep-open", action="store_true", help="do not send quit on exit (debug)")
    args = ap.parse_args()

    started = time.monotonic()
    client = AgentClient(exe=args.exe, out_dir=args.out, verbose=args.verbose)
    runner = FullClearRunner(client, client.out_dir, verbose=args.verbose)
    ok = False
    try:
        client.launch()
        ok = runner.run()
    except Exception as e:
        runner.log(f"[fatal] {type(e).__name__}: {e}")
        runner.log(traceback.format_exc())
        runner._capture_failure()
    finally:
        elapsed = round(time.monotonic() - started, 2)
        report = {
            "ok": ok,
            "wall_seconds": elapsed,
            "exe": str(client.exe),
            "out_dir": str(client.out_dir),
            "stages": runner.stages,
            "debug_calls": client.debug_calls,
            "debug_count": len(client.debug_calls),
            "shots": sorted(str(p.name) for p in client.shots_dir.glob("*.png")),
        }
        try:
            (client.out_dir / "report.json").write_text(json.dumps(report, ensure_ascii=False, indent=2), encoding="utf-8")
            lines = [f"ok={ok} wall={elapsed}s debug_calls={len(client.debug_calls)}"]
            for s in runner.stages:
                lines.append(f"[{'PASS' if s['ok'] else 'FAIL'}] {s['name']} ({s['wall_seconds']}s) {s['note']}")
            (client.out_dir / "summary.txt").write_text("\n".join(lines) + "\n", encoding="utf-8")
            runner.log("\n" + "\n".join(lines))
            runner.log(f"output: {client.out_dir}")
        except Exception as e:
            runner.log(f"[report write failed] {e}")
        if args.keep_open:
            runner.log("[keep-open] leaving game running; kill manually if needed")
        else:
            client.close()
    return 0 if ok else 1


if __name__ == "__main__":
    raise SystemExit(main())

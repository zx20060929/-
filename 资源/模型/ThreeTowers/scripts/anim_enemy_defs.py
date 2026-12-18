# -*- coding: utf-8 -*-
# 《三塔之村》敌人 · 阶段 B（骨骼动画）资产定义: 骨架 / 蒙皮映射 / 锚点父级 / 各 clip 关键帧 (clip 名与时长按 敌人动画设计.md §2-§3)
from mathutils import Vector
from anim_rig_lib import K

PLACE_DEFAULT = (0.0, -16.0, 10.0)
PLACES = {"Knight": (0.0, -16.0, 10.0), "CaptainMessenger": (3.2, -16.0, 10.0), "CaptainWarden": (6.4, -16.0, 10.0),
          "CaptainNightwatch": (9.6, -16.0, 10.0), "Millstone": (-7.6, -16.0, 10.0), "Sludge": (-11.0, -16.0, 10.0),
          "AshGuard": (-14.4, -16.0, 10.0)}


# ============================================================================ humanoid helpers
def _bones_humanoid(armR, armL, legR, legL, zs, weapon_pivot=None, cape_pivot=None):
    hips_z, spine_z, chest_z, chest_top, head_z, head_top = zs
    b = [("root", (0, 0, 0), (0, 0, 0.28), None),
         ("hips", (0, 0, hips_z - 0.10), (0, 0, hips_z + 0.10), "root"),
         ("spine", (0, 0, spine_z), (0, 0, chest_z), "hips"),
         ("chest", (0, 0, chest_z), (0, 0, chest_top), "spine"),
         ("head", (0, 0, head_z), (0, 0, head_top), "chest")]
    for side, arm in (("L", armL), ("R", armR)):
        S, E, W, H = [Vector(arm[k]) for k in ("S", "E", "W", "H")]
        b += [("arm_%s_upper" % side, tuple(S), tuple(E), "chest"),
              ("arm_%s_fore" % side, tuple(E), tuple(W), "arm_%s_upper" % side),
              ("arm_%s_hand" % side, tuple(W), tuple(H + Vector((0, 0, -0.10))), "arm_%s_fore" % side)]
    for side, leg in (("L", legL), ("R", legR)):
        H, Kk, A = [Vector(leg[k]) for k in ("H", "K", "A")]
        b += [("leg_%s_upper" % side, tuple(H), tuple(Kk), "hips"),
              ("leg_%s_lower" % side, tuple(Kk), tuple(A), "leg_%s_upper" % side),
              ("leg_%s_foot" % side, tuple(A), (A.x, A.y - 0.19, 0.03), "leg_%s_lower" % side)]
    if weapon_pivot is not None:
        wp = Vector(weapon_pivot)
        b.append(("weapon", tuple(wp), (wp.x, wp.y, wp.z + 0.32), "arm_R_hand"))
    if cape_pivot is not None:
        cp = Vector(cape_pivot)
        b.append(("cape", tuple(cp), (cp.x, cp.y, cp.z - 0.45), "chest"))
    return b


# ---------------------------------------------------------------------------- generic humanoid clips
def _cl_idle(dur=3.0, sway=1.0, cape=False):
    h = dur / 2.0
    keys = {
        "hips": [(0, K(0)), (h, K(0, 0, 0, loc=(0, 0, 0.012 * sway))), (dur, K(0))],
        "spine": [(0, K(0)), (h, K(1.6 * sway)), (dur, K(0))],
        "chest": [(0, K(0)), (h, K(-2.6 * sway)), (dur, K(0))],
        "head": [(0, K(0)), (h, K(1.8 * sway, 0, 1.2 * sway)), (dur, K(0))],
        "arm_R_upper": [(0, K(0)), (h, K(1.8 * sway, 0, 1.2 * sway)), (dur, K(0))],
        "arm_L_upper": [(0, K(0)), (h, K(-1.6 * sway, 0, -1.2 * sway)), (dur, K(0))],
    }
    if cape:
        keys["cape"] = [(0, K(0)), (dur * 0.25, K(3.0 * sway, 0, 2.0 * sway)), (dur * 0.55, K(-2.4 * sway, 0, -2.0 * sway)),
                        (dur * 0.8, K(2.8 * sway, 0, 1.8 * sway)), (dur, K(0))]
    return dict(name="Idle_loop", dur=dur, keys=keys, loop=True, notes="循环; 呼吸/微摆%s" % ("; 披风微飘" if cape else ""))


def _cl_move(dur, leg=24.0, knee=22.0, arm=14.0, bob=0.02, lean=4.0, cape=False):
    q = dur / 4.0; h = dur / 2.0; q3 = 3.0 * dur / 4.0
    keys = {
        "leg_L_upper": [(0, K(-leg)), (q, K(0)), (h, K(leg)), (q3, K(0)), (dur, K(-leg))],
        "leg_R_upper": [(0, K(leg)), (q, K(0)), (h, K(-leg)), (q3, K(0)), (dur, K(leg))],
        "leg_L_lower": [(0, K(4)), (q, K(10)), (h, K(knee)), (q3, K(8)), (dur, K(4))],
        "leg_R_lower": [(0, K(knee)), (q, K(8)), (h, K(4)), (q3, K(10)), (dur, K(knee))],
        "leg_L_foot": [(0, K(leg * 0.35)), (h, K(-leg * 0.20)), (dur, K(leg * 0.35))],
        "leg_R_foot": [(0, K(-leg * 0.20)), (h, K(leg * 0.35)), (dur, K(-leg * 0.20))],
        "arm_R_upper": [(0, K(-arm, 0, -3)), (q, K(0)), (h, K(arm, 0, -3)), (q3, K(0)), (dur, K(-arm, 0, -3))],
        "arm_L_upper": [(0, K(arm, 0, 3)), (q, K(0)), (h, K(-arm, 0, 3)), (q3, K(0)), (dur, K(arm, 0, 3))],
        "hips": [(0, K(0, 0, 3, loc=(0, 0, -bob * 0.7))), (q, K(0, 0, 0, loc=(0, 0, bob))), (h, K(0, 0, -3, loc=(0, 0, -bob * 0.7))),
                 (q3, K(0, 0, 0, loc=(0, 0, bob))), (dur, K(0, 0, 3, loc=(0, 0, -bob * 0.7)))],
        "spine": [(0, K(lean)), (h, K(lean)), (dur, K(lean))],
        "chest": [(0, K(0, 0, -4.5)), (h, K(0, 0, 4.5)), (dur, K(0, 0, -4.5))],
        "head": [(0, K(0, 0, 2.5)), (h, K(0, 0, -2.5)), (dur, K(0, 0, 2.5))],
    }
    if cape:
        keys["cape"] = [(0, K(6, 0, 2)), (q, K(2, 0, 0)), (h, K(-4, 0, -2)), (q3, K(2, 0, 0)), (dur, K(6, 0, 2))]
    return dict(name="Move_loop", dur=dur, keys=keys, loop=True, notes="原地行走循环 (位移由代码); 腿摆 ±%.0f° 臂反摆 ±%.0f°; 前倾 %.0f°" % (leg, arm, lean))


def _cl_hurt(dur=0.5, cape=False):
    keys = {
        "hips": [(0, K(0)), (0.12, K(0, 0, 0, loc=(0, 0, -0.025))), (0.30, K(0, 0, 0, loc=(0, 0, -0.01))), (dur, K(0))],
        "spine": [(0, K(0)), (0.12, K(-6)), (0.30, K(-2)), (dur, K(0))],
        "chest": [(0, K(0)), (0.12, K(-13, 0, 3)), (0.30, K(-6)), (dur, K(0))],
        "head": [(0, K(0)), (0.12, K(-9, 0, 4)), (0.30, K(-4)), (dur, K(0))],
        "arm_R_upper": [(0, K(0)), (0.12, K(-12, 0, -8)), (0.30, K(-5)), (dur, K(0))],
        "arm_L_upper": [(0, K(0)), (0.12, K(-10, 0, 8)), (0.30, K(-4)), (dur, K(0))],
    }
    if cape:
        keys["cape"] = [(0, K(0)), (0.12, K(-9, 0, 3)), (0.30, K(3)), (dur, K(0))]
    return dict(name="Hurt", dur=dur, keys=keys, notes="后仰硬直 (前摇可被打断)")


def _cl_death(dur, cape=False):
    t1 = 0.22 * dur; t2 = 0.60 * dur
    keys = {
        "hips": [(0, K(0)), (t1, K(0, 0, 0, loc=(0, 0, -0.05))), (t2, K(18, 0, 8, loc=(0, 0, -0.42))), (dur, K(28, 0, 10, loc=(0, 0, -0.60)))],
        "spine": [(0, K(0)), (t1, K(-7)), (t2, K(20)), (dur, K(28))],
        "chest": [(0, K(0)), (t1, K(-9)), (t2, K(18)), (dur, K(22))],
        "head": [(0, K(0)), (t1, K(-6)), (t2, K(24)), (dur, K(32))],
        "arm_R_upper": [(0, K(0)), (t1, K(-10, 0, -6)), (t2, K(-28, 0, -10)), (dur, K(-36, 0, -12))],
        "arm_L_upper": [(0, K(0)), (t1, K(-8, 0, 6)), (t2, K(-24, 0, 10)), (dur, K(-32, 0, 12))],
        "arm_R_fore": [(0, K(0)), (t2, K(18)), (dur, K(26))],
        "arm_L_fore": [(0, K(0)), (t2, K(16)), (dur, K(24))],
        "leg_L_upper": [(0, K(0)), (t2, K(-22)), (dur, K(-27))],
        "leg_L_lower": [(0, K(0)), (t2, K(38)), (dur, K(46))],
        "leg_R_upper": [(0, K(0)), (t2, K(12)), (dur, K(16))],
        "leg_R_lower": [(0, K(0)), (t2, K(28)), (dur, K(34))],
    }
    if cape:
        keys["cape"] = [(0, K(0)), (t1, K(-6)), (t2, K(-22)), (dur, K(-32))]
    return dict(name="Death", dur=dur, keys=keys, notes="倒地/铠甲散落 (角色死亡; 铠甲散片由引擎/特效处理)")


def _cl_summon(dur=1.2, weapon=None):
    keys = {
        "hips": [(0, K(0)), (0.45, K(0, 0, 0, loc=(0, 0, 0.04))), (0.8, K(0, 0, 0, loc=(0, 0, 0.035))), (1.0, K(0, 0, 0, loc=(0, 0, -0.015))), (dur, K(0))],
        "spine": [(0, K(0)), (0.45, K(-5)), (0.8, K(-5)), (dur, K(0))],
        "chest": [(0, K(0)), (0.45, K(-10)), (0.8, K(-10)), (1.0, K(4)), (dur, K(0))],
        "head": [(0, K(0)), (0.45, K(-14)), (0.8, K(-14)), (dur, K(0))],
        "arm_R_upper": [(0, K(0)), (0.20, K(-80, 0, -8)), (0.45, K(-150, 0, -6)), (0.8, K(-150, 0, -6)), (1.0, K(-60, 0, -6)), (dur, K(0))],
        "arm_R_fore": [(0, K(0)), (0.45, K(-18)), (0.8, K(-18)), (dur, K(0))],
        "arm_L_upper": [(0, K(0)), (0.20, K(-75, 0, 8)), (0.45, K(-140, 0, 6)), (0.8, K(-140, 0, 6)), (1.0, K(-55, 0, 6)), (dur, K(0))],
        "arm_L_fore": [(0, K(0)), (0.45, K(-15)), (0.8, K(-15)), (dur, K(0))],
        "weapon": [(0, K(0)), (0.45, K(178)), (0.8, K(178)), (1.0, K(80)), (dur, K(0))],
        "cape": [(0, K(0)), (0.45, K(-8)), (0.8, K(-6)), (dur, K(0))],
    }
    if weapon is None: keys.pop("weapon")
    return dict(name="Skill_Summon", dur=dur, keys=keys, notes="可选·二阶段: 举武器向天召唤 (左右臂高举, 披风微扬)")


# ---------------------------------------------------------------------------- humanoid clip sets
def _cl_slash(dur, wind, strike, recover, power=1.0):
    """shared overhead-to-front slash (Knight 1.4 / captains 1.2)"""
    w0 = wind * 0.25; w = wind; hit = wind + strike; rec1 = hit + 0.25 * recover
    keys = {
        "arm_R_upper": [(0, K(0)), (w0, K(-45 * power, 0, -8)), (w, K(-118 * power, 0, -12)), (hit, K(-40 * power, 0, 0)), (hit + 0.07, K(-26 * power, 0, 6)), (dur, K(0))],
        "arm_R_fore": [(0, K(0)), (w, K(-26 * power)), (hit, K(10)), (hit + 0.07, K(8)), (dur, K(0))],
        "weapon": [(0, K(0)), (w0, K(8)), (w, K(16)), (hit, K(100 * power)), (hit + 0.07, K(70 * power)), (dur, K(0))],
        "chest": [(0, K(0)), (w, K(-13 * power, 0, -11)), (hit, K(16 * power, 0, 10)), (hit + 0.07, K(14 * power, 0, 8)), (dur, K(0))],
        "spine": [(0, K(0)), (w, K(-6 * power, 0, -6)), (hit, K(8 * power, 0, 6)), (dur, K(0))],
        "hips": [(0, K(0)), (w, K(0, 0, -6, loc=(0, 0, 0.02))), (hit, K(4, 0, 8, loc=(0, 0, -0.05))), (hit + 0.07, K(3, 0, 5, loc=(0, 0, -0.03))), (dur, K(0))],
        "head": [(0, K(0)), (w, K(4, 0, -6)), (hit, K(8, 0, 6)), (dur, K(0))],
        "arm_L_upper": [(0, K(0)), (w, K(-10, 0, 8)), (hit, K(18, 0, -14)), (hit + 0.07, K(14, 0, -10)), (dur, K(0))],
        "arm_L_fore": [(0, K(0)), (w, K(-6)), (hit, K(6)), (dur, K(0))],
        "leg_L_upper": [(0, K(0)), (w, K(-8)), (hit, K(-18)), (hit + 0.07, K(-14)), (dur, K(0))],
        "leg_R_upper": [(0, K(0)), (w, K(6)), (hit, K(14)), (hit + 0.07, K(10)), (dur, K(0))],
        "leg_L_lower": [(0, K(0)), (w, K(8)), (hit, K(24)), (hit + 0.07, K(18)), (dur, K(0))],
        "leg_R_lower": [(0, K(0)), (w, K(6)), (hit, K(20)), (hit + 0.07, K(15)), (dur, K(0))],
    }
    return dict(name="Attack_Slash", dur=dur, keys=keys, notes="前摇 %.1fs 举剑过顶后仰 → 出手 %.1fs 下劈 (ANCHOR_sword_tip/武器前锋扫过) → 后摇 %.1fs 收剑" % (wind, strike, recover))


def _cl_charge(dur=2.2):
    keys = {
        "hips": [(0, K(0)), (0.2, K(6, 0, -8, loc=(0, 0, -0.05))), (1.0, K(12, 0, -14, loc=(0, 0, -0.16))), (1.2, K(24, 0, -8, loc=(0, 0, -0.13))),
                 (1.5, K(26, 0, -6, loc=(0, 0, -0.12))), (1.8, K(12, 0, -4, loc=(0, 0, -0.06))), (1.95, K(-3, 0, 0, loc=(0, 0, 0.015))), (dur, K(0))],
        "spine": [(0, K(0)), (1.0, K(14, 0, -10)), (1.2, K(15, 0, -4)), (1.5, K(15, 0, -4)), (1.8, K(6, 0, -2)), (dur, K(0))],
        "chest": [(0, K(0)), (1.0, K(10, 0, -16)), (1.2, K(11, 0, -8)), (1.5, K(11, 0, -8)), (1.8, K(4, 0, -4)), (dur, K(0))],
        "head": [(0, K(0)), (1.0, K(-12, 0, 12)), (1.5, K(-18, 0, 4)), (1.8, K(-8, 0, 2)), (dur, K(0))],
        "arm_R_upper": [(0, K(0)), (0.2, K(10, 0, -8)), (1.0, K(38, 0, -16)), (1.2, K(-60, 0, -6)), (1.5, K(-88, 0, -6)), (1.8, K(-40, 0, -4)), (dur, K(0))],
        "arm_R_fore": [(0, K(0)), (1.0, K(12)), (1.5, K(2)), (dur, K(0))],
        "weapon": [(0, K(0)), (1.0, K(24)), (1.2, K(140)), (1.5, K(176)), (1.8, K(70)), (dur, K(0))],
        "arm_L_upper": [(0, K(0)), (1.0, K(22, 0, 10)), (1.2, K(36, 0, 12)), (1.5, K(40, 0, 12)), (1.8, K(18, 0, 8)), (dur, K(0))],
        "arm_L_fore": [(0, K(0)), (1.0, K(10)), (1.5, K(14)), (dur, K(0))],
        "leg_L_upper": [(0, K(0)), (1.0, K(-30)), (1.2, K(-30)), (1.5, K(-32)), (1.8, K(-14)), (dur, K(0))],
        "leg_L_lower": [(0, K(0)), (1.0, K(42)), (1.5, K(30)), (1.8, K(14)), (dur, K(0))],
        "leg_L_foot": [(0, K(0)), (1.0, K(-14)), (1.5, K(0)), (dur, K(0))],
        "leg_R_upper": [(0, K(0)), (1.0, K(16)), (1.2, K(20)), (1.5, K(26)), (1.8, K(12)), (dur, K(0))],
        "leg_R_lower": [(0, K(0)), (1.0, K(30)), (1.5, K(36)), (1.8, K(18)), (dur, K(0))],
        "leg_R_foot": [(0, K(0)), (1.0, K(10)), (1.5, K(14)), (dur, K(0))],
        "cape": [(0, K(0)), (1.0, K(-16)), (1.2, K(24)), (1.5, K(38)), (1.8, K(8)), (dur, K(0))],
    }
    return dict(name="Skill_Charge", dur=dur, keys=keys, notes="前摇 1.0s 压低重心/剑收腰侧蓄力 → 冲刺 0.5s 前倾剑前指 (位移由代码直线冲) → 后摇 0.7s 急停收剑")


def _cl_swing(dur=1.3):
    keys = {
        "chest": [(0, K(0)), (0.35, K(-5, 0, -20)), (0.7, K(-6, 0, -30)), (0.9, K(8, 0, 26)), (1.05, K(5, 0, 14)), (dur, K(0))],
        "spine": [(0, K(0)), (0.7, K(-4, 0, -14)), (0.9, K(4, 0, 12)), (1.05, K(2, 0, 6)), (dur, K(0))],
        "hips": [(0, K(0)), (0.7, K(0, 0, -14, loc=(0, 0, 0.01))), (0.9, K(2, 0, 12, loc=(0, 0, -0.04))), (1.05, K(1, 0, 6, loc=(0, 0, -0.02))), (dur, K(0))],
        "head": [(0, K(0)), (0.7, K(2, 0, 18)), (0.9, K(0, 0, -16)), (1.05, K(0, 0, -8)), (dur, K(0))],
        "arm_R_upper": [(0, K(0)), (0.7, K(55, 0, -28)), (0.9, K(-62, 0, 26)), (1.05, K(-34, 0, 14)), (dur, K(0))],
        "arm_R_fore": [(0, K(0)), (0.7, K(16)), (0.9, K(6)), (dur, K(0))],
        "weapon": [(0, K(0)), (0.7, K(30)), (0.9, K(140)), (1.05, K(70)), (dur, K(0))],
        "arm_L_upper": [(0, K(0)), (0.7, K(-16, 0, 18)), (0.9, K(18, 0, -20)), (1.05, K(10, 0, -12)), (dur, K(0))],
        "arm_L_fore": [(0, K(0)), (0.7, K(-10)), (0.9, K(8)), (dur, K(0))],
        "leg_L_upper": [(0, K(0)), (0.7, K(-12, 0, -8)), (0.9, K(-6, 0, 6)), (dur, K(0))],
        "leg_R_upper": [(0, K(0)), (0.7, K(10, 0, -6)), (0.9, K(4, 0, 6)), (dur, K(0))],
        "leg_L_lower": [(0, K(0)), (0.7, K(12)), (0.9, K(18)), (dur, K(0))],
        "leg_R_lower": [(0, K(0)), (0.7, K(14)), (0.9, K(20)), (dur, K(0))],
        "cape": [(0, K(0)), (0.7, K(0, 0, -12)), (0.9, K(8, 0, 20)), (1.05, K(4, 0, 10)), (dur, K(0))],
    }
    return dict(name="Attack_Swing", dur=dur, keys=keys, notes="前摇 0.7s 权杖后摆/身体右转蓄力 → 出手 0.2s 横挥扫过身前 → 后摇 0.4s")


def _cl_waterring(dur=1.8):
    keys = {
        "arm_R_upper": [(0, K(0)), (0.4, K(-70, 0, -4)), (0.8, K(-140, 0, -4)), (1.0, K(-95, 0, 2)), (1.3, K(-28, 0, 4)), (1.55, K(-12, 0, 2)), (dur, K(0))],
        "arm_R_fore": [(0, K(0)), (0.8, K(-25)), (1.0, K(-8)), (1.3, K(6)), (dur, K(0))],
        "weapon": [(0, K(0)), (0.8, K(175)), (1.0, K(140)), (1.3, K(95)), (1.55, K(45)), (dur, K(0))],
        "chest": [(0, K(0)), (0.8, K(-8)), (1.3, K(22)), (1.55, K(10)), (dur, K(0))],
        "spine": [(0, K(0)), (0.8, K(-4)), (1.3, K(10)), (1.55, K(4)), (dur, K(0))],
        "head": [(0, K(0)), (0.8, K(-10)), (1.3, K(10)), (dur, K(0))],
        "hips": [(0, K(0)), (0.8, K(0, 0, 0, loc=(0, 0, 0.03))), (1.3, K(6, 0, 0, loc=(0, 0, -0.17))), (1.55, K(3, 0, 0, loc=(0, 0, -0.07))), (dur, K(0))],
        "arm_L_upper": [(0, K(0)), (0.8, K(-10, 0, 8)), (1.3, K(20, 0, -12)), (dur, K(0))],
        "leg_L_upper": [(0, K(0)), (0.8, K(-4)), (1.3, K(-18)), (1.55, K(-8)), (dur, K(0))],
        "leg_L_lower": [(0, K(0)), (0.8, K(4)), (1.3, K(30)), (1.55, K(12)), (dur, K(0))],
        "leg_R_upper": [(0, K(0)), (0.8, K(-4)), (1.3, K(-16)), (1.55, K(-7)), (dur, K(0))],
        "leg_R_lower": [(0, K(0)), (0.8, K(4)), (1.3, K(28)), (1.55, K(11)), (dur, K(0))],
        "cape": [(0, K(0)), (0.8, K(-6)), (1.3, K(16)), (dur, K(0))],
    }
    return dict(name="Skill_WaterRing", dur=dur, keys=keys, notes="前摇 0.8s 权杖高举聚水 → 出手 0.5s 砸地 (水圈特效/伤害由代码在 ANCHOR_fx_skill 生成) → 后摇 0.5s 拔杖起身")


def _cl_thrust(dur=1.2):
    keys = {
        "chest": [(0, K(0)), (0.3, K(0, 0, -14)), (0.6, K(0, 0, -24)), (0.8, K(8, 0, 12)), (1.0, K(4, 0, 6)), (dur, K(0))],
        "spine": [(0, K(0)), (0.6, K(0, 0, -12)), (0.8, K(4, 0, 6)), (dur, K(0))],
        "hips": [(0, K(0)), (0.6, K(0, 0, -10, loc=(0, 0, 0.01))), (0.8, K(5, 0, 8, loc=(0, 0, -0.05))), (1.0, K(2, 0, 4, loc=(0, 0, -0.02))), (dur, K(0))],
        "head": [(0, K(0)), (0.6, K(0, 0, 14)), (0.8, K(0, 0, -8)), (dur, K(0))],
        "arm_R_upper": [(0, K(0)), (0.3, K(14, 0, -8)), (0.6, K(30, 0, -16)), (0.8, K(-72, 0, 4)), (1.0, K(-34, 0, 2)), (dur, K(0))],
        "arm_R_fore": [(0, K(0)), (0.6, K(22)), (0.8, K(-12)), (1.0, K(-4)), (dur, K(0))],
        "weapon": [(0, K(0)), (0.6, K(24)), (0.8, K(168)), (1.0, K(80)), (dur, K(0))],
        "arm_L_upper": [(0, K(0)), (0.6, K(-52, 0, 10)), (0.8, K(24, 0, -6)), (1.0, K(10, 0, -2)), (dur, K(0))],
        "arm_L_fore": [(0, K(0)), (0.6, K(-14)), (0.8, K(8)), (dur, K(0))],
        "leg_L_upper": [(0, K(0)), (0.6, K(-10, 0, -6)), (0.8, K(-24, 0, 4)), (1.0, K(-12, 0, 2)), (dur, K(0))],
        "leg_L_lower": [(0, K(0)), (0.6, K(8)), (0.8, K(18)), (dur, K(0))],
        "leg_R_upper": [(0, K(0)), (0.6, K(8, 0, -6)), (0.8, K(14, 0, 4)), (1.0, K(6, 0, 2)), (dur, K(0))],
        "leg_R_lower": [(0, K(0)), (0.6, K(12)), (0.8, K(26)), (dur, K(0))],
        "cape": [(0, K(0)), (0.6, K(-6)), (0.8, K(22)), (1.0, K(8)), (dur, K(0))],
    }
    return dict(name="Attack_Thrust", dur=dur, keys=keys, notes="前摇 0.6s 长枪后收/右转蓄力 → 出手 0.2s 直线突刺 (枪尖前伸) → 后摇 0.4s")


def _cl_firering(dur=1.6):
    keys = {
        "hips": [(0, K(0)), (0.4, K(6, 0, -14, loc=(0, 0, -0.08))), (0.7, K(10, 0, -24, loc=(0, 0, -0.14))), (0.9, K(9, 0, 4, loc=(0, 0, -0.15))),
                 (1.1, K(8, 0, 24, loc=(0, 0, -0.16))), (1.35, K(3, 0, 8, loc=(0, 0, -0.06))), (dur, K(0))],
        "spine": [(0, K(0)), (0.7, K(8, 0, -16)), (1.1, K(6, 0, 14)), (1.35, K(2, 0, 4)), (dur, K(0))],
        "chest": [(0, K(0)), (0.7, K(16, 0, -32)), (0.9, K(15, 0, 0)), (1.1, K(14, 0, 30)), (1.35, K(4, 0, 8)), (dur, K(0))],
        "head": [(0, K(0)), (0.7, K(4, 0, 20)), (1.1, K(2, 0, -18)), (dur, K(0))],
        "arm_R_upper": [(0, K(0)), (0.4, K(-30, 0, -24)), (0.7, K(-50, 0, -34)), (0.9, K(-50, 0, 6)), (1.1, K(-50, 0, 30)), (1.35, K(-18, 0, 8)), (dur, K(0))],
        "arm_R_fore": [(0, K(0)), (0.7, K(-14)), (1.1, K(-10)), (dur, K(0))],
        "weapon": [(0, K(0)), (0.7, K(150)), (1.1, K(150)), (1.35, K(50)), (dur, K(0))],
        "arm_L_upper": [(0, K(0)), (0.7, K(22, 0, 14)), (1.1, K(20, 0, -16)), (dur, K(0))],
        "arm_L_fore": [(0, K(0)), (0.7, K(10)), (dur, K(0))],
        "leg_L_upper": [(0, K(0)), (0.7, K(-20, 0, -4)), (1.1, K(-20, 0, 4)), (dur, K(0))],
        "leg_L_lower": [(0, K(0)), (0.7, K(32)), (1.1, K(32)), (dur, K(0))],
        "leg_R_upper": [(0, K(0)), (0.7, K(-14, 0, -4)), (1.1, K(-14, 0, 4)), (dur, K(0))],
        "leg_R_lower": [(0, K(0)), (0.7, K(26)), (1.1, K(26)), (dur, K(0))],
        "cape": [(0, K(0)), (0.7, K(8, 0, -16)), (1.1, K(10, 0, 22)), (dur, K(0))],
    }
    return dict(name="Skill_FireRing", dur=dur, keys=keys, notes="前摇 0.7s 俯身/枪尖朝下蓄力 → 出手 0.4s 横扫 (周身火焰环由代码/特效生成) → 后摇 0.5s")


# ---------------------------------------------------------------------------- build configs
def _humanoid_cfg(asset_id, place, armR, armL, legR, legL, zs, names, weapon_pivot, cape_pivot, palette_notes, clips, cam, shot_clips, anchors_parent, parts_rigid):
    body = names["body"]; part = names["part"]; ov = names.get("ov", [])
    bones = _bones_humanoid(armR, armL, legR, legL, zs, weapon_pivot, cape_pivot)
    rigid = {"%s_Helmet" % asset_id: "head", "%s_Pauldrons" % asset_id: "chest"}
    rigid.update(parts_rigid)
    weighted = {
        "%s_Cuirass" % asset_id: ["hips", "spine", "chest", "head"],
        "%s_Gauntlets" % asset_id: ["arm_L_upper", "arm_L_fore", "arm_L_hand", "arm_R_upper", "arm_R_fore", "arm_R_hand"],
        "%s_Greaves" % asset_id: ["leg_L_upper", "leg_L_lower", "leg_L_foot", "leg_R_upper", "leg_R_lower", "leg_R_foot"],
    }
    if ov:
        # ov = [(armor_obj, cape_obj)]
        weighted[ov[0]] = ["hips", "spine", "chest", "head", "leg_L_upper", "leg_L_lower", "leg_R_upper", "leg_R_lower"]
        rigid[ov[1]] = "cape"
    return dict(id=asset_id, place=place, arm_name=asset_id + "_Rig", bones=bones, rigid=rigid, weighted=weighted,
                anchors=anchors_parent, clips=clips, cam=cam, shots=shot_clips, notes=palette_notes,
                asset_objects=body + part + ov, col_obj="COL_" + asset_id)


def _cam(asset_id, loc, tgt, lens):
    return dict(id=asset_id, loc=loc, tgt=tgt, lens=lens)


def build_all_defs():
    D = {}
    # ======================= Knight =======================
    kn_z = (0.98, 1.12, 1.36, 1.62, 1.64, 1.83)
    kn_armR = dict(S=(-0.300, 0.000, 1.405), E=(-0.385, -0.050, 1.155), W=(-0.425, -0.195, 0.915), H=(-0.425, -0.235, 0.885))
    kn_armL = dict(S=(0.300, 0.000, 1.405), E=(0.390, -0.085, 1.150), W=(0.360, -0.315, 1.092), H=(0.352, -0.355, 1.087))
    kn_legL = dict(H=(0.135, 0.010, 0.925), K=(0.160, -0.020, 0.560), A=(0.175, -0.040, 0.105))
    kn_legR = dict(H=(-0.135, 0.015, 0.925), K=(-0.165, 0.030, 0.560), A=(-0.178, 0.050, 0.105))
    kn_clips = [
        _cl_idle(3.0, 1.0, cape=False),
        _cl_move(1.2, leg=22.0, knee=20.0, arm=13.0, bob=0.018, lean=4.0, cape=False),
        _cl_slash(1.4, 0.8, 0.2, 0.4, power=1.0),
        _cl_hurt(0.5, cape=False),
        _cl_death(1.2, cape=False),
    ]
    D["Knight"] = _humanoid_cfg("Knight", PLACE_DEFAULT, kn_armR, kn_armL, kn_legR, kn_legL, kn_z,
        dict(body=["Knight_Helmet", "Knight_Cuirass", "Knight_Pauldrons", "Knight_Gauntlets", "Knight_Greaves"],
             part=["PART_Sword", "PART_Shield"]),
        weapon_pivot=(-0.425, -0.235, 0.885), cape_pivot=None,
        palette_notes="杂兵 · 空甲骑士; 可动件改由骨骼驱动: PART_Sword→weapon(arm_R_hand 子骨), PART_Shield→arm_L_fore 刚性",
        clips=kn_clips,
        cam=_cam("Knight", (3.7, -4.4, 2.0), (0.0, 0.0, 1.12), 48),
        shot_clips=[("Attack_Slash", 0.8, "windup"), ("Attack_Slash", 0.94, "strike")],
        anchors_parent={"ANCHOR_sword_tip": "weapon", "ANCHOR_shield": "arm_L_fore", "ANCHOR_weak": "chest"},
        parts_rigid={"PART_Sword": "weapon", "PART_Shield": "arm_L_fore"})

    # ======================= Captains (shared limbs) =======================
    cp_armR = dict(S=(-0.335, 0.000, 1.585), E=(-0.432, -0.040, 1.300), W=(-0.478, -0.200, 1.085), H=(-0.478, -0.240, 1.050))
    cp_armL = dict(S=(0.335, 0.000, 1.585), E=(0.430, -0.050, 1.300), W=(0.470, -0.130, 1.055), H=(0.475, -0.155, 1.010))
    cp_legL = dict(H=(0.155, 0.010, 1.050), K=(0.182, -0.022, 0.635), A=(0.198, -0.045, 0.118))
    cp_legR = dict(H=(-0.155, 0.015, 1.050), K=(-0.188, 0.034, 0.635), A=(-0.202, 0.056, 0.118))
    cp_z = (1.02, 1.16, 1.46, 1.74, 1.78, 2.05)
    cp_cam = lambda aid: _cam(aid, (3.9, -4.6, 2.15), (0.0, 0.0, 1.18), 46)

    def captain_def(cid, weapon_pivot, skill_clips, skill_name, skill_shot_t, notes, suffixed=False):
        pre = cid; sfx = ("_" + cid) if suffixed else ""
        pw = "PART_Weapon" + sfx; pc = "PART_Cape" + sfx; oa = "OVERLAY_Corruption_Armor" + sfx; oc = "OVERLAY_Corruption_Cape" + sfx
        clips = [_cl_idle(3.0, 1.0, cape=True),
                 _cl_move(1.1, leg=24.0, knee=22.0, arm=14.0, bob=0.02, lean=4.0, cape=True),
                 ] + skill_clips + [
                 _cl_hurt(0.5, cape=True),
                 _cl_death(1.5, cape=True),
                 _cl_summon(1.2, weapon=True)]
        return _humanoid_cfg(cid, PLACES[cid], cp_armR, cp_armL, cp_legR, cp_legL, cp_z,
            dict(body=["%s_Helmet" % pre, "%s_Cuirass" % pre, "%s_Pauldrons" % pre, "%s_Gauntlets" % pre, "%s_Greaves" % pre],
                 part=[pw, pc], ov=[oa, oc]),
            weapon_pivot=weapon_pivot, cape_pivot=(0.0, 0.185, 1.660),
            palette_notes=notes,
            clips=clips, cam=cp_cam(cid),
            shot_clips=[(skill_name, skill_shot_t[0], "windup"), (skill_name, skill_shot_t[1], "strike")],
            anchors_parent={"ANCHOR_weak_%s" % cid: "chest", "ANCHOR_fx_skill_%s" % cid: "root", "ANCHOR_drop_orb_%s" % cid: "root"},
            parts_rigid={pw: "weapon", pc: "cape"})

    D["CaptainMessenger"] = captain_def("CaptainMessenger", (-0.480, -0.295, 1.000),
        [_cl_slash(1.2, 0.6, 0.2, 0.4, power=0.95), _cl_charge(2.2)], "Skill_Charge", (1.0, 1.35),
        "队长 · 风 · 信使长; 主工程 PART_Weapon/PART_Cape/OVERLAY_Corruption_* 为无后缀规范名 (导出 glb 仍为规范名); PART_Weapon→weapon 骨, PART_Cape→cape 骨; 黯蚀覆盖层 Armor 随躯干/腿混权, Cape→cape 骨")
    D["CaptainWarden"] = captain_def("CaptainWarden", (-0.478, -0.240, 1.050),
        [_cl_swing(1.3), _cl_waterring(1.8)], "Skill_WaterRing", (0.8, 1.3),
        "队长 · 水 · 治水官; PART_Weapon_CaptainWarden→weapon 骨 (权杖), PART_Cape_CaptainWarden→cape 骨; 覆盖层同信使长映射", suffixed=True)
    D["CaptainNightwatch"] = captain_def("CaptainNightwatch", (-0.478, -0.240, 1.050),
        [_cl_thrust(1.2), _cl_firering(1.6)], "Skill_FireRing", (0.7, 1.1),
        "队长 · 火 · 守夜长; PART_Weapon_CaptainNightwatch→weapon 骨 (长枪), PART_Cape_CaptainNightwatch→cape 骨; 覆盖层同信使长映射", suffixed=True)

    # ======================= Millstone =======================
    ms_bones = [("root", (0, 0, 0), (0, 0, 0.30), None),
                ("body", (0, 0, 0.85), (0, 0, 1.75), "root"),
                ("head", (0, 0, 2.08), (0, 0, 2.55), "body"),
                ("arm_L", (0.82, 0.0, 1.92), (0.85, -0.25, 0.70), "body"),
                ("arm_R", (-0.82, 0.0, 1.92), (-0.85, -0.25, 0.70), "body"),
                ("mill", (0.0, 0.0, 1.04), (0.0, 0.0, 1.34), "body")]
    ms_clips = [
        dict(name="Idle_loop", dur=3.0, loop=True, notes="僵立; 上磨盘 PART_Mill(mill 骨) 绕 Z 缓慢自转 360°/圈; 微幅呼吸",
             keys={"mill": [(0, K(0)), (0.75, K(0, 0, 90)), (1.5, K(0, 0, 180)), (2.25, K(0, 0, 270)), (3.0, K(0, 0, 360))],
                   "body": [(0, K(0)), (1.5, K(1.2)), (3.0, K(0))],
                   "arm_L": [(0, K(0)), (1.5, K(1.5, 0, 1.0)), (3.0, K(0))],
                   "arm_R": [(0, K(0)), (1.5, K(-1.5, 0, -1.0)), (3.0, K(0))],
                   "head": [(0, K(0)), (1.5, K(-1.5)), (3.0, K(0))]}),
        dict(name="Move_loop", dur=1.4, loop=True, notes="原地沉重挪动 (位移由代码); 左右摇摆 ±3°; 磨盘 360°/1.4s",
             keys={"root": [(0, K(0, 3, 0, loc=(0, 0, -0.02))), (0.35, K(0, 0, 0, loc=(0, 0, 0.02))), (0.7, K(0, -3, 0, loc=(0, 0, -0.02))),
                            (1.05, K(0, 0, 0, loc=(0, 0, 0.02))), (1.4, K(0, 3, 0, loc=(0, 0, -0.02)))],
                   "body": [(0, K(2, 1.5, 0)), (0.7, K(2, -1.5, 0)), (1.4, K(2, 1.5, 0))],
                   "arm_L": [(0, K(-10, 0, 4)), (0.7, K(10, 0, 4)), (1.4, K(-10, 0, 4))],
                   "arm_R": [(0, K(10, 0, -4)), (0.7, K(-10, 0, -4)), (1.4, K(10, 0, -4))],
                   "head": [(0, K(0, 2, 0)), (0.7, K(0, -2, 0)), (1.4, K(0, 2, 0))],
                   "mill": [(0, K(0)), (0.2333, K(0, 0, 60)), (0.4667, K(0, 0, 120)), (0.7, K(0, 0, 180)), (0.9333, K(0, 0, 240)), (1.1667, K(0, 0, 300)), (1.4, K(0, 0, 360))]}),
        dict(name="Attack_Roll", dur=2.5, notes="前摇 1.2s 蹲低收臂团成球 → 滚动 0.8s 前滚一周 360° (位移由代码) → 后摇 0.5s 展开站稳",
             keys={"root": [(0, K(0)), (0.4, K(0)), (0.8, K(8, 0, 0, loc=(0, 0, -0.12))), (1.2, K(15, 0, 0, loc=(0, 0, -0.32))),
                            (1.4, K(105, 0, 0, loc=(0, 0, -0.30))), (1.6, K(195, 0, 0, loc=(0, 0, -0.30))), (1.8, K(285, 0, 0, loc=(0, 0, -0.30))),
                            (2.0, K(375, 0, 0, loc=(0, 0, -0.28))), (2.2, K(368, 0, 0, loc=(0, 0, -0.14))), (2.5, K(360, 0, 0, loc=(0, 0, 0)))],
                   "body": [(0, K(0)), (0.8, K(14)), (1.2, K(26)), (1.4, K(28)), (1.6, K(28)), (1.8, K(28)), (2.0, K(28)), (2.2, K(12)), (2.5, K(0))],
                   "arm_L": [(0, K(0)), (1.2, K(-55, 0, 10)), (1.4, K(-60, 0, 10)), (2.0, K(-60, 0, 10)), (2.2, K(-20)), (2.5, K(0))],
                   "arm_R": [(0, K(0)), (1.2, K(-55, 0, -10)), (1.4, K(-60, 0, -10)), (2.0, K(-60, 0, -10)), (2.2, K(-20)), (2.5, K(0))],
                   "head": [(0, K(0)), (1.2, K(18)), (2.0, K(20)), (2.5, K(0))],
                   "mill": [(0, K(0)), (0.625, K(0, 0, 90)), (1.25, K(0, 0, 180)), (1.875, K(0, 0, 270)), (2.5, K(0, 0, 360))]}),
        dict(name="Attack_Slam", dur=1.8, notes="前摇 1.0s 右臂高举过顶/身体后仰 → 砸地 0.3s 拍地 (冲击波在 ANCHOR_fx_impact) → 后摇 0.5s 收臂起身",
             keys={"arm_R": [(0, K(0)), (0.35, K(-60, 0, -6)), (0.8, K(-150, 0, -10)), (1.0, K(-155, 0, -10)), (1.3, K(-28, 0, 2)), (1.6, K(-8)), (1.8, K(0))],
                   "arm_L": [(0, K(0)), (0.8, K(12, 0, 8)), (1.0, K(14, 0, 8)), (1.3, K(-18, 0, -12)), (1.8, K(0))],
                   "body": [(0, K(0)), (0.8, K(-8, 0, -6)), (1.0, K(-10, 0, -8)), (1.3, K(20, 0, 4)), (1.6, K(8)), (1.8, K(0))],
                   "root": [(0, K(0)), (0.8, K(0, 0, 0, loc=(0, 0, 0.03))), (1.0, K(0, 0, 0, loc=(0, 0, 0.05))), (1.3, K(6, 0, 0, loc=(0, 0, -0.14))),
                            (1.5, K(4, 0, 0, loc=(0, 0, -0.06))), (1.8, K(0))],
                   "head": [(0, K(0)), (0.8, K(-10)), (1.0, K(-12)), (1.3, K(14)), (1.8, K(0))],
                   "mill": [(0, K(0)), (0.36, K(0, 0, 72)), (0.72, K(0, 0, 144)), (1.08, K(0, 0, 216)), (1.44, K(0, 0, 288)), (1.8, K(0, 0, 360))]}),
        dict(name="Hurt", dur=0.6, notes="身躯晃动 (体型大, 硬直弱)",
             keys={"body": [(0, K(0)), (0.1, K(-7, 3, 5)), (0.22, K(-4, -2, -5)), (0.34, K(-2, 2, 4)), (0.46, K(1, -1, -2)), (0.6, K(0))],
                   "arm_L": [(0, K(0)), (0.12, K(-12, 0, 6)), (0.3, K(6, 0, 2)), (0.6, K(0))],
                   "arm_R": [(0, K(0)), (0.12, K(-10, 0, -6)), (0.3, K(5, 0, -2)), (0.6, K(0))],
                   "head": [(0, K(0)), (0.12, K(-8, 0, 4)), (0.3, K(2, 0, -2)), (0.6, K(0))],
                   "root": [(0, K(0)), (0.12, K(0, 0, 0, loc=(0, 0, -0.03))), (0.6, K(0))]}),
        dict(name="Liberate", dur=4.5, notes="解放演出: 三团根须逐团散落(OVERLAY_Roots_01..03 依次隐藏, 由代码/演出) → 傀儡塌坐下垂头 → 磨盘恢复转动(转速加快) → 风车转起(场景侧)",
             keys={"root": [(0, K(0)), (1.0, K(0, 0, 0, loc=(0, 0, -0.12))), (1.8, K(0, 0, 0, loc=(0, 0, -0.35))), (2.6, K(0, 0, 0, loc=(0, 0, -0.70))),
                            (3.4, K(0, 0, 0, loc=(0, 0, -0.76))), (4.5, K(0, 0, 0, loc=(0, 0, -0.78)))],
                   "body": [(0, K(0)), (1.0, K(8, 0, 4)), (1.8, K(10, 0, -4)), (2.6, K(6)), (3.4, K(4)), (4.5, K(3))],
                   "arm_L": [(0, K(0)), (1.0, K(-8, 0, 6)), (1.8, K(-14, 0, 4)), (2.6, K(-12, 0, 4)), (3.4, K(-8, 0, 10)), (4.5, K(-6, 0, 12))],
                   "arm_R": [(0, K(0)), (1.0, K(-6, 0, -6)), (1.8, K(-14, 0, -4)), (2.6, K(-12, 0, -4)), (3.4, K(-8, 0, -10)), (4.5, K(-6, 0, -12))],
                   "head": [(0, K(0)), (1.0, K(8)), (1.8, K(14)), (2.6, K(22)), (3.4, K(28)), (4.5, K(32))],
                   "mill": [(0, K(0)), (1.5, K(0, 0, 90)), (3.0, K(0, 0, 200)), (3.5, K(0, 0, 260)), (4.5, K(0, 0, 360))]}),
    ]
    D["Millstone"] = dict(id="Millstone", place=PLACES["Millstone"], arm_name="Millstone_Rig", bones=ms_bones,
        rigid={"Millstone_Mill": "body", "PART_Arm_L": "arm_L", "PART_Arm_R": "arm_R", "PART_Mill": "mill"},
        weighted={"Millstone_Body": ["body", "head"], "OVERLAY_Roots_01": ["body", "head"], "OVERLAY_Roots_02": ["body", "head"],
                  "OVERLAY_Roots_03": ["body", "mill"]},
        anchors={"ANCHOR_root_01": "body", "ANCHOR_root_02": "body", "ANCHOR_root_03": "body", "ANCHOR_fx_impact": "root"},
        clips=ms_clips, cam=_cam("Millstone", (4.7, -5.5, 2.35), (0.0, 0.0, 1.24), 44),
        shots=[("Attack_Slam", 1.0, "windup"), ("Attack_Slam", 1.32, "strike")],
        notes="建筑 Boss · 风 · 老磨盘; PART_Mill→mill 骨(绕 Z 自转), PART_Arm_L/R→arm_L/R 骨; 覆盖层三团根须随躯干/mill 骨; 根须散落隐藏与风车转动由代码/演出",
        asset_objects=["Millstone_Body", "Millstone_Mill", "PART_Mill", "PART_Arm_L", "PART_Arm_R", "OVERLAY_Roots_01", "OVERLAY_Roots_02", "OVERLAY_Roots_03"],
        col_obj="COL_Millstone")

    # ======================= Sludge =======================
    sl_bones = [("root", (0, 0, 0), (0, 0, 0.30), None),
                ("body_low", (0, 0, 0.25), (0, 0, 0.85), "root"),
                ("body_up", (0, 0, 0.85), (0, 0, 1.55), "body_low"),
                ("head", (0, 0, 1.50), (0, 0, 1.98), "body_up"),
                ("arm_L", (0.74, -0.16, 1.24), (0.80, -0.34, 0.60), "body_up"),
                ("arm_R", (-0.74, -0.16, 1.24), (-0.80, -0.34, 0.60), "body_up")]
    sl_clips = [
        dict(name="Idle_loop", dur=3.0, loop=True, notes="泥团起伏蠕动 (3 发光点明暗由引擎驱动)",
             keys={"root": [(0, K(0)), (1.5, K(0, 0, 0, loc=(0, 0, 0.03))), (3.0, K(0))],
                   "body_low": [(0, K(0)), (1.5, K(2, 2, 2)), (3.0, K(0))],
                   "body_up": [(0, K(0)), (1.0, K(3, -3, 4)), (2.0, K(-3, 3, -4)), (3.0, K(0))],
                   "head": [(0, K(0)), (1.0, K(3, 2, 5)), (2.0, K(-2, -2, -5)), (3.0, K(0))],
                   "arm_L": [(0, K(0)), (1.5, K(4, 0, 3)), (3.0, K(0))],
                   "arm_R": [(0, K(0)), (1.5, K(-4, 0, -3)), (3.0, K(0))]}),
        dict(name="Move_loop", dur=1.4, loop=True, notes="原地泥团拖行 (位移由代码; 地面泥迹由引擎)",
             keys={"root": [(0, K(0, 0, 0, loc=(0, 0, -0.02))), (0.35, K(0, 0, 0, loc=(0, 0, 0.02))), (0.7, K(0, 0, 0, loc=(0, 0, -0.02))), (1.05, K(0, 0, 0, loc=(0, 0, 0.02))), (1.4, K(0, 0, 0, loc=(0, 0, -0.02)))],
                   "body_low": [(0, K(0, 4, 6)), (0.35, K(0)), (0.7, K(0, -4, -6)), (1.05, K(0)), (1.4, K(0, 4, 6))],
                   "body_up": [(0, K(3, -5, -6)), (0.7, K(3, 5, 6)), (1.4, K(3, -5, -6))],
                   "arm_L": [(0, K(-16, 0, 4)), (0.7, K(16, 0, 4)), (1.4, K(-16, 0, 4))],
                   "arm_R": [(0, K(16, 0, -4)), (0.7, K(-16, 0, -4)), (1.4, K(16, 0, -4))],
                   "head": [(0, K(0, 3, 0)), (0.7, K(0, -3, 0)), (1.4, K(0, 3, 0))]}),
        dict(name="Attack_Fling", dur=1.5, notes="前摇 0.8s 聚泥隆起/右臂后举 → 甩出 0.3s 泥团甩向身前 (ANCHOR_fx) → 后摇 0.4s",
             keys={"root": [(0, K(0)), (0.4, K(0, 0, 0, loc=(0, 0, 0.03))), (0.8, K(0, 0, 0, loc=(0, 0, 0.07))), (1.1, K(0, 0, 0, loc=(0, 0, -0.03))), (1.3, K(0, 0, 0, loc=(0, 0, 0.0))), (1.5, K(0))],
                   "body_low": [(0, K(0)), (0.8, K(-4)), (1.1, K(4, 0, 4)), (1.5, K(0))],
                   "body_up": [(0, K(0)), (0.4, K(6, 0, -6)), (0.8, K(-16, 0, -14)), (1.1, K(26, 0, 12)), (1.3, K(10, 0, 4)), (1.5, K(0))],
                   "arm_R": [(0, K(0)), (0.4, K(40, 0, -10)), (0.8, K(142, 0, -14)), (1.1, K(-68, 0, 8)), (1.3, K(-22, 0, 4)), (1.5, K(0))],
                   "arm_L": [(0, K(0)), (0.8, K(-18, 0, 10)), (1.1, K(24, 0, -8)), (1.5, K(0))],
                   "head": [(0, K(0)), (0.8, K(-10, 0, 10)), (1.1, K(12, 0, -8)), (1.5, K(0))]}),
        dict(name="Attack_Leap", dur=2.0, notes="前摇 0.9s 下蹲蓄力 → 腾空 0.5s 伸展举臂 (位移由代码) → 砸地 0.3s (ANCHOR_fx_pool 留淤泥池) → 后摇 0.3s",
             keys={"root": [(0, K(0)), (0.45, K(0, 0, 0, loc=(0, 0, -0.10))), (0.9, K(0, 0, 0, loc=(0, 0, -0.26))), (1.4, K(0, 0, 0, loc=(0, 0, 0.10))),
                            (1.7, K(0, 0, 0, loc=(0, 0, -0.24))), (1.85, K(0, 0, 0, loc=(0, 0, -0.06))), (2.0, K(0))],
                   "body_low": [(0, K(0)), (0.9, K(6)), (1.4, K(-4)), (1.7, K(8)), (2.0, K(0))],
                   "body_up": [(0, K(0)), (0.9, K(20)), (1.4, K(-14)), (1.7, K(26)), (1.85, K(8)), (2.0, K(0))],
                   "head": [(0, K(0)), (0.9, K(10)), (1.4, K(-8)), (1.7, K(12)), (2.0, K(0))],
                   "arm_L": [(0, K(0)), (0.9, K(30, 0, 6)), (1.4, K(-130, 0, 8)), (1.7, K(-18, 0, 10)), (2.0, K(0))],
                   "arm_R": [(0, K(0)), (0.9, K(30, 0, -6)), (1.4, K(-130, 0, -8)), (1.7, K(-18, 0, -10)), (2.0, K(0))]}),
        dict(name="Hurt", dur=0.5, notes="泥壳震裂一下 (后缩)",
             keys={"root": [(0, K(0)), (0.1, K(0, 0, 0, loc=(0, 0, -0.04))), (0.3, K(0, 0, 0, loc=(0, 0, -0.01))), (0.5, K(0))],
                   "body_up": [(0, K(0)), (0.1, K(10, 0, 6)), (0.22, K(4, 0, -5)), (0.34, K(0, 0, 2)), (0.5, K(0))],
                   "head": [(0, K(0)), (0.1, K(8)), (0.3, K(2)), (0.5, K(0))],
                   "arm_L": [(0, K(0)), (0.1, K(-10, 0, 6)), (0.5, K(0))],
                   "arm_R": [(0, K(0)), (0.1, K(-8, 0, -6)), (0.5, K(0))]}),
        dict(name="Liberate", dur=4.0, notes="解放演出: 淤泥壳退去(OVERLAY_SludgeShell 隐藏, 代码) → 泥体收拢下沉/缩成一团温和水光(水蓝 #3B7FC4, 引擎水光球) → 漂回水车方向",
             keys={"root": [(0, K(0)), (0.8, K(0, 0, 0, loc=(0, 0, -0.08), s=1.0)), (1.6, K(0, 0, 0, loc=(0, 0, -0.30), s=0.92)),
                            (2.6, K(0, 0, 0, loc=(0, 0, -0.42), s=0.80)), (3.3, K(0, 0, 0, loc=(0, 0, -0.46), s=0.72)), (4.0, K(0, 0, 0, loc=(0, 0, -0.48), s=0.68))],
                   "body_low": [(0, K(0)), (1.6, K(4)), (2.6, K(6)), (4.0, K(5))],
                   "body_up": [(0, K(0)), (0.8, K(12, 0, 4)), (1.6, K(18, 0, -4)), (2.6, K(22)), (3.3, K(24)), (4.0, K(24))],
                   "head": [(0, K(0)), (0.8, K(12)), (1.6, K(18, 0, 6)), (2.6, K(20)), (4.0, K(26))],
                   "arm_L": [(0, K(0)), (0.8, K(-20, 0, 4)), (1.6, K(-45, 0, 24)), (2.6, K(-55, 0, 30)), (4.0, K(-55, 0, 30))],
                   "arm_R": [(0, K(0)), (0.8, K(-20, 0, -4)), (1.6, K(-45, 0, -24)), (2.6, K(-55, 0, -30)), (4.0, K(-55, 0, -30))]}),
    ]
    D["Sludge"] = dict(id="Sludge", place=PLACES["Sludge"], arm_name="Sludge_Rig", bones=sl_bones,
        rigid={},
        weighted={"Sludge_Body": ["body_low", "body_up", "head", "arm_L", "arm_R"],
                  "Sludge_Core_Glow": ["body_up", "body_low", "head"],
                  "OVERLAY_SludgeShell": ["body_low", "body_up", "head"]},
        anchors={"ANCHOR_glow_01": "body_up", "ANCHOR_glow_02": "body_up", "ANCHOR_glow_03": "body_low", "ANCHOR_fx_pool": "root"},
        clips=sl_clips, cam=_cam("Sludge", (4.2, -4.9, 2.15), (0.0, 0.0, 1.08), 44),
        shots=[("Attack_Fling", 0.8, "windup"), ("Attack_Fling", 1.1, "strike")],
        notes="建筑 Boss · 水 · 泥沼怪; 无 PART 可动件, 全部网格(含发光点与淤泥壳覆盖层)用 6 骨骨架软权重蒙皮; 3 发光珠随 body_up/body_low",
        asset_objects=["Sludge_Body", "Sludge_Core_Glow", "OVERLAY_SludgeShell"], col_obj="COL_Sludge")

    # ======================= AshGuard =======================
    ag_bones = [("root", (0, 0, 0), (0, 0, 0.25), None),
                ("body", (0, 0, 1.00), (0, 0, 1.50), "root"),
                ("chest", (0, 0, 1.50), (0, 0, 1.82), "body"),
                ("head", (0, 0, 1.86), (0, 0, 2.15), "chest"),
                ("arm_R", (-0.56, 0.0, 1.62), (-0.80, -0.40, 1.05), "chest"),
                ("arm_L", (0.56, 0.0, 1.62), (0.80, -0.22, 0.95), "chest")]
    ag_clips = [
        dict(name="Idle_loop", dur=3.0, loop=True, notes="焦黑身躯半悬浮 (root 上下浮动 ±0.07m); 余烬火星点 PART_Ember_* 随骨骼漂移; 裂隙明灭由引擎按 M_Accent 驱动",
             keys={"root": [(0, K(0)), (1.5, K(0, 0, 0, loc=(0, 0, 0.07))), (3.0, K(0))],
                   "body": [(0, K(0)), (1.5, K(2, 0, 1)), (3.0, K(0))],
                   "chest": [(0, K(0)), (1.5, K(-3, 0, -1)), (3.0, K(0))],
                   "head": [(0, K(0)), (0.75, K(0, 0, 4)), (1.5, K(0)), (2.25, K(0, 0, -4)), (3.0, K(0))],
                   "arm_L": [(0, K(0)), (1.5, K(4, 0, 3)), (3.0, K(0))],
                   "arm_R": [(0, K(0)), (1.5, K(-4, 0, -3)), (3.0, K(0))]}),
        dict(name="Move_loop", dur=1.2, loop=True, notes="原地漂浮逼近 (前倾 8°, 位移由代码)",
             keys={"root": [(0, K(0, 0, 0, loc=(0, 0, -0.02))), (0.3, K(0, 0, 0, loc=(0, 0, 0.05))), (0.6, K(0, 0, 0, loc=(0, 0, 0.0))), (0.9, K(0, 0, 0, loc=(0, 0, 0.05))), (1.2, K(0, 0, 0, loc=(0, 0, -0.02)))],
                   "body": [(0, K(8, 0, 2)), (0.6, K(8, 0, -2)), (1.2, K(8, 0, 2))],
                   "chest": [(0, K(2, 0, -2)), (0.6, K(2, 0, 2)), (1.2, K(2, 0, -2))],
                   "head": [(0, K(0, 0, -3)), (0.6, K(0, 0, 3)), (1.2, K(0, 0, -3))],
                   "arm_L": [(0, K(14, 0, 8)), (0.6, K(18, 0, 6)), (1.2, K(14, 0, 8))],
                   "arm_R": [(0, K(16, 0, -8)), (0.6, K(20, 0, -6)), (1.2, K(16, 0, -8))]}),
        dict(name="Attack_Swipe", dur=1.5, notes="前摇 0.7s 聚黑雾于右爪/身体右转 → 挥出 0.3s 爪扫过身前 (黑雾特效自 ANCHOR_fx_smoke 起飞) → 后摇 0.5s",
             keys={"root": [(0, K(0)), (0.7, K(0, 0, 0, loc=(0, 0, 0.04))), (1.0, K(0, 0, 0, loc=(0, 0, -0.04))), (1.5, K(0))],
                   "body": [(0, K(0)), (0.7, K(-6, 0, -8)), (1.0, K(14, 0, 8)), (1.2, K(5, 0, 3)), (1.5, K(0))],
                   "chest": [(0, K(0)), (0.35, K(0, 0, -14)), (0.7, K(0, 0, -32)), (1.0, K(4, 0, 30)), (1.2, K(2, 0, 10)), (1.5, K(0))],
                   "head": [(0, K(0)), (0.7, K(0, 0, 20)), (1.0, K(4, 0, -18)), (1.5, K(0))],
                   "arm_R": [(0, K(0)), (0.35, K(40, 0, -18)), (0.7, K(75, 0, -34)), (1.0, K(-78, 0, 32)), (1.2, K(-30, 0, 12)), (1.5, K(0))],
                   "arm_L": [(0, K(0)), (0.7, K(-12, 0, 10)), (1.0, K(16, 0, -14)), (1.5, K(0))]}),
        dict(name="Attack_Extinguish", dur=1.3, notes="前摇 0.6s 转向目标灯座/右爪高举后收 → 挥黑雾 0.4s 扑向灯座 (ANCHOR_lamp_flame_*; 熄灯由代码) → 后摇 0.3s",
             keys={"root": [(0, K(0)), (0.6, K(0, 0, 0, loc=(0, 0, 0.03))), (1.0, K(0, 0, 0, loc=(0, 0, -0.05))), (1.3, K(0))],
                   "body": [(0, K(0)), (0.6, K(-4, 0, -6)), (1.0, K(16, 0, 6)), (1.3, K(0))],
                   "chest": [(0, K(0)), (0.6, K(0, -4, -22)), (1.0, K(6, 2, 24)), (1.3, K(0))],
                   "head": [(0, K(0)), (0.6, K(0, 0, 16)), (1.0, K(6, 0, -14)), (1.3, K(0))],
                   "arm_R": [(0, K(0)), (0.3, K(35, 0, -14)), (0.6, K(102, 0, -22)), (1.0, K(-88, 0, 26)), (1.3, K(0))],
                   "arm_L": [(0, K(0)), (0.6, K(-10, 0, 8)), (1.0, K(16, 0, -12)), (1.3, K(0))]}),
        dict(name="Hurt", dur=0.5, notes="身形一缩 (后仰)",
             keys={"root": [(0, K(0)), (0.12, K(0, 0, 0, loc=(0, 0, -0.06))), (0.32, K(0, 0, 0, loc=(0, 0, -0.015))), (0.5, K(0))],
                   "body": [(0, K(0)), (0.12, K(-12, 0, 4)), (0.28, K(-4, 0, -2)), (0.5, K(0))],
                   "chest": [(0, K(0)), (0.12, K(-8)), (0.5, K(0))],
                   "head": [(0, K(0)), (0.12, K(-10, 0, 4)), (0.5, K(0))],
                   "arm_L": [(0, K(0)), (0.12, K(-14, 0, 6)), (0.5, K(0))],
                   "arm_R": [(0, K(0)), (0.12, K(-14, 0, -6)), (0.5, K(0))]}),
        dict(name="Liberate", dur=4.0, notes="解放演出: 黑雾散尽(OVERLAY_AshShield 隐藏, 代码) → 身躯收拢下沉缩小 → 缩成一盏暖黄灯 (引擎替换/叠加暖黄灯与烽火点亮)",
             keys={"root": [(0, K(0)), (1.2, K(0, 0, 0, loc=(0, 0, -0.12), s=1.0)), (2.2, K(0, 0, 0, loc=(0, 0, -0.32), s=0.80)),
                            (3.0, K(0, 0, 0, loc=(0, 0, -0.48), s=0.64)), (4.0, K(0, 0, 0, loc=(0, 0, -0.55), s=0.58))],
                   "body": [(0, K(0)), (1.2, K(8, 0, 3)), (2.2, K(10)), (3.0, K(8)), (4.0, K(6))],
                   "chest": [(0, K(0)), (1.2, K(2)), (2.2, K(6)), (3.0, K(10)), (4.0, K(10))],
                   "head": [(0, K(0)), (1.2, K(10)), (2.2, K(16)), (3.0, K(12)), (4.0, K(10))],
                   "arm_L": [(0, K(0)), (1.2, K(-10, 0, 8)), (2.2, K(-35, 0, 22)), (3.0, K(-45, 0, 30)), (4.0, K(-45, 0, 30))],
                   "arm_R": [(0, K(0)), (1.2, K(-10, 0, -8)), (2.2, K(-35, 0, -22)), (3.0, K(-45, 0, -30)), (4.0, K(-45, 0, -30))]}),
    ]
    D["AshGuard"] = dict(id="AshGuard", place=PLACES["AshGuard"], arm_name="AshGuard_Rig", bones=ag_bones,
        rigid={"PART_Ember_01": "arm_R", "PART_Ember_02": "chest", "PART_Ember_03": "head", "PART_Ember_04": "body"},
        weighted={"AshGuard_Body": ["body", "chest", "head", "arm_R", "arm_L"], "OVERLAY_AshShield": ["body", "chest", "head"]},
        anchors={"ANCHOR_weak_AshGuard": "chest", "ANCHOR_fx_smoke": "arm_R"},
        clips=ag_clips, cam=_cam("AshGuard", (3.9, -4.6, 2.25), (0.0, 0.0, 1.12), 44),
        shots=[("Attack_Swipe", 0.7, "windup"), ("Attack_Swipe", 1.0, "strike")],
        notes="建筑 Boss · 火 · 灰烬守卫; PART_Ember_01→arm_R / 02→chest / 03→head / 04→body 骨; 黑烟暗幕覆盖层随躯干; 熄灯/解放暖黄灯/烽火点燃由代码/特效",
        asset_objects=["AshGuard_Body", "PART_Ember_01", "PART_Ember_02", "PART_Ember_03", "PART_Ember_04", "OVERLAY_AshShield"], col_obj="COL_AshGuard")
    return D

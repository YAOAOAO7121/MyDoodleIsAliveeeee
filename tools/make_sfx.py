#!/usr/bin/env python3
"""
《我的塗鴉活啦》音效合成器（12/15，第 10 步）
用法：python3 make_sfx.py <輸出資料夾>
每個音效都是一個函式，回傳 -1～1 的 numpy 陣列（22050 Hz 單聲道），最後統一正規化、存成 16-bit wav。
風格：紙、鉛筆、橡皮擦的擬音（濾波過的雜訊）＋ 柔和的復古電子音（三角波、正弦波）。
"""
import sys, os, wave
import numpy as np
from scipy import signal

SR = 22050
rng = np.random.default_rng(1215)   # 固定種子：每次產生的檔案一模一樣


# ───────────── 基本零件 ─────────────
def N(d):
    """秒數 → 取樣點數（四捨五入：0.3 秒不會因為浮點誤差變成少一點）"""
    return int(round(SR * d))

def T(d):
    return np.arange(N(d)) / SR

def sweep(f0, f1, d, curve=1.0):
    """頻率從 f0 滑到 f1（curve > 1 = 前面變得慢）"""
    k = np.linspace(0, 1, N(d)) ** curve
    return f0 + (f1 - f0) * k

def osc(freq, shape='sine', duty=0.5):
    """freq 可以是陣列（每個取樣點的頻率）：相位 = 頻率的累積，滑音才不會有斷點"""
    ph = np.cumsum(freq) / SR
    frac = ph % 1.0
    if shape == 'sine':   return np.sin(2 * np.pi * ph)
    if shape == 'tri':    return 4 * np.abs(frac - 0.5) - 1
    if shape == 'saw':    return 2 * frac - 1
    if shape == 'square': return np.where(frac < duty, 1.0, -1.0) * 0.6
    raise ValueError(shape)

def tone(f, d, shape='sine'):
    return osc(np.full(N(d), float(f)), shape)

def noise(d):
    return rng.uniform(-1, 1, N(d))

def env(n, a=0.005, r=None, curve=3.0):
    """起音 a 秒的線性上升，接著指數衰減到 0（curve 越大掉越快）"""
    if not isinstance(n, int): n = len(n)
    e = np.ones(n)
    na = max(1, N(a))
    e[:na] = np.linspace(0, 1, na)
    rest = n - na
    if rest > 0:
        e[na:] = np.exp(-curve * np.linspace(0, 1, rest))
        e[na:] *= np.linspace(1, 0, rest) ** 0.3   # 最後一定收到 0，不會「啪」一聲
    return e

def lp(x, fc, order=2):
    return signal.sosfilt(signal.butter(order, fc, 'low', fs=SR, output='sos'), x)

def hp(x, fc, order=2):
    return signal.sosfilt(signal.butter(order, fc, 'high', fs=SR, output='sos'), x)

def bp(x, lo, hi, order=2):
    return signal.sosfilt(signal.butter(order, [lo, hi], 'band', fs=SR, output='sos'), x)

def sweep_bp(x, f0, f1, q=3.0, steps=24):
    """會移動的帶通（風聲、咻）：切成很多小段，每段用不同中心頻率，再交叉淡化接起來"""
    n = len(x); out = np.zeros(n); seg = n // steps
    for i in range(steps):
        fc = f0 + (f1 - f0) * (i / max(1, steps - 1))
        lo, hi = fc / (1 + 1 / q), min(fc * (1 + 1 / q), SR / 2 - 100)
        y = bp(x, max(30, lo), hi)
        w = np.zeros(n)
        c = i * seg
        win = np.hanning(seg * 2)
        s0, s1 = max(0, c - seg // 2), min(n, c - seg // 2 + seg * 2)
        w[s0:s1] = win[s0 - (c - seg // 2): s1 - (c - seg // 2)]
        out += y * w
    return out

def mix(*xs):
    """長度不同的幾段聲音疊在一起（短的後面補 0）"""
    n = max(len(x) for x in xs)
    out = np.zeros(n)
    for x in xs: out[:len(x)] += x
    return out

def at(total, *parts):
    """把好幾段聲音放到時間軸上：parts = (開始秒數, 陣列)"""
    out = np.zeros(N(total))
    for start, x in parts:
        s = N(start)
        e = min(len(out), s + len(x))
        out[s:e] += x[:e - s]
    return out

def note(n):
    """音名 → 頻率：note('C5')"""
    names = {'C': 0, 'D': 2, 'E': 4, 'F': 5, 'G': 7, 'A': 9, 'B': 11}
    semi = names[n[0]] + (1 if '#' in n else 0)
    octave = int(n[-1])
    return 440.0 * 2 ** ((semi + 12 * (octave + 1) - 69) / 12)

def pluck(f, d, shape='tri', curve=5):
    x = tone(f, d, shape)
    return x * env(x, 0.003, curve=curve)

def arp(notes, step, d_each, shape='tri', curve=5, tail=0.0):
    total = step * (len(notes) - 1) + d_each + tail
    return at(total, *[(i * step, pluck(note(n), d_each, shape, curve)) for i, n in enumerate(notes)])

def pencil_grain(d, density=1.0):
    """鉛筆在紙上：高頻雜訊 ＋ 隨機的小顆粒（紙的纖維）"""
    n = N(d)
    base = bp(noise(d), 1800, 7000) * 0.5
    grains = np.zeros(n)
    k = int(n / SR * 120 * density)
    for p in rng.integers(0, n, k):
        g = rng.uniform(0.3, 1.0)
        L = N(0.004)
        seg = noise(0.004) * np.exp(-np.linspace(0, 6, L)) * g
        grains[p:p + L] += seg[:max(0, min(L, n - p))]
    grains = hp(grains, 1200)
    return base + grains * 1.2


# ───────────── 戰鬥 ─────────────
def shoot_normal():
    f = sweep(1100, 380, 0.09, 0.6)
    x = osc(f, 'square', 0.35) * 0.7 + osc(f * 0.5, 'tri') * 0.4
    return lp(x, 4000) * env(x, 0.002, curve=4) + lp(noise(0.09), 3000) * env(N(.09), 0.001, curve=12) * 0.3

def shoot_lance():
    d = 0.2
    f = sweep(500, 1500, d, 0.7)
    zing = osc(f, 'saw') * 0.35 + osc(f * 1.01, 'saw') * 0.35
    zing = lp(zing, 3500) * env(zing, 0.01, curve=3)
    air = sweep_bp(noise(d), 800, 3500, q=2) * env(N(d), 0.02, curve=2) * 0.8
    return zing + air

def shoot_spread():
    one = lambda f: (lambda x: x * env(x, 0.002, curve=5))(osc(sweep(f, f * 0.45, 0.06), 'square', 0.4))
    return lp(at(0.13, (0, one(1300)), (0.03, one(1100)), (0.06, one(950))), 4500)

def shoot_bounce():
    d = 0.14
    f = sweep(260, 640, d, 0.5) * (1 + 0.04 * np.sin(2 * np.pi * 30 * T(d)))
    x = osc(f, 'sine') + 0.3 * osc(f * 2, 'tri')
    return x * env(x, 0.004, curve=3)

def shoot_homing():
    d = 0.17
    f = 820 + 160 * np.sin(2 * np.pi * 22 * T(d)) + np.linspace(0, 300, N(d))
    x = osc(f, 'tri') * 0.8 + osc(f * 1.5, 'sine') * 0.25
    return x * env(x, 0.004, curve=2.5)

def ink_empty():
    x = bp(noise(0.06), 400, 2500) * env(N(.06), 0.001, curve=7)
    return mix(x, pluck(180, 0.05, 'tri', 9) * 0.4)

def enemy_hit():
    d = 0.07
    thud = osc(sweep(320, 120, d), 'sine') * env(N(d), 0.001, curve=5)
    snap = bp(noise(d), 1500, 6000) * env(N(d), 0.0005, curve=14)
    return thud * 0.8 + snap * 0.7

def crumple(d, density=40, lo=900, hi=6000):
    """紙揉掉：很多短短的爆裂聲，越來越稀疏"""
    n = N(d); out = np.zeros(n)
    times = np.sort(rng.uniform(0, 1, int(density * d)) ** 1.8) * (n - 600)
    for p in times.astype(int):
        L = int(rng.uniform(0.004, 0.018) * SR)
        out[p:p + L] += noise(L / SR) * np.exp(-np.linspace(0, 5, L)) * rng.uniform(0.3, 1)
    return bp(out, lo, hi) * env(n, 0.002, curve=1.5)

def enemy_down():
    pop = osc(sweep(700, 160, 0.18, 0.5), 'tri') * env(N(.18), 0.002, curve=4)
    return at(0.32, (0, pop * 0.7), (0.0, crumple(0.32, 90)))

def boss_down():
    d = 1.6
    f = sweep(420, 55, d, 0.8)
    groan = (osc(f, 'saw') + osc(f * 1.02, 'saw')) * 0.3
    groan = lp(groan, 1400) * env(N(d), 0.02, curve=1.5)
    crumbs = crumple(1.6, 70, 700, 5000)
    boom = lp(noise(0.8), 300) * env(N(.8), 0.002, curve=3) * 1.5
    return at(1.7, (0, groan), (0.05, crumbs * 0.9), (0, boom))

def player_hurt():
    d = 0.22
    f = sweep(620, 210, d, 0.6)
    x = osc(f, 'square', 0.3) * 0.7 + osc(f * 0.995, 'tri') * 0.5
    x = lp(x, 3000) * env(x, 0.002, curve=3.5)
    return x + bp(noise(d), 600, 3000) * env(N(d), 0.001, curve=10) * 0.5

def rub(d, rate=9, lo=500, hi=3500):
    """橡皮擦來回搓：雜訊的音量跟著來回的節奏起伏"""
    n = N(d)
    stroke = 0.5 - 0.5 * np.cos(2 * np.pi * rate * T(d))
    return bp(noise(d), lo, hi) * (0.25 + 0.75 * stroke ** 1.5)

def player_death():
    d = 1.25
    x = rub(d, 7.5) * env(N(d), 0.05, curve=1.2)
    sad = osc(sweep(520, 180, d, 1.4), 'tri') * env(N(d), 0.02, curve=2) * 0.35
    return x + sad

def fall_pit():
    d = 0.65
    f = sweep(1300, 170, d, 0.9)
    x = osc(f, 'sine') + 0.15 * osc(f * 2, 'sine')
    return x * env(x, 0.01, curve=1.6) * 0.9

def drawn_break():
    snap = hp(noise(0.03), 2500) * env(N(.03), 0.0005, curve=8)
    return at(0.35, (0, snap * 1.2), (0.01, crumple(0.3, 160, 1500, 8000)))

def perfect():
    bell = lambda f, d: (np.sin(2 * np.pi * f * T(d)) + 0.4 * np.sin(2 * np.pi * f * 2.76 * T(d))) * env(N(d), 0.002, curve=4)
    return at(0.65, (0, bell(note('E6'), 0.4)), (0.06, bell(note('G#6'), 0.4)),
              (0.12, bell(note('B6'), 0.45)), (0.18, bell(note('E7'), 0.47)))

def boss_throw():
    d = 0.32
    return sweep_bp(noise(d), 500, 2200, q=2.5) * env(N(d), 0.08, curve=2)

def boss_cross():
    # 麥克筆用力畫兩筆：粗糙的中高頻 ＋ 一點點「吱」
    one = lambda d: (bp(noise(d), 1200, 4500) + 0.2 * osc(sweep(900, 1300, d), 'saw')) * env(N(d), 0.01, curve=1.2)
    return at(0.36, (0, one(0.14)), (0.18, one(0.16)))

def boss_phase2():
    d = 1.0
    f = sweep(70, 120, d) * (1 + 0.02 * np.sin(2 * np.pi * 6 * T(d)))
    growl = (osc(f, 'saw') + osc(f * 1.5, 'saw') * 0.5) * (0.6 + 0.4 * np.sin(2 * np.pi * 11 * T(d)))
    growl = lp(growl, 900) * env(N(d), 0.06, curve=1.5)
    alarm = at(1.0, *[(i * 0.22, pluck(note('A5') if i % 2 == 0 else note('D#5'), 0.2, 'square', 3) * 0.35) for i in range(4)])
    return growl + alarm

def ring_pop():
    return osc(sweep(950, 300, 0.07), 'sine') * env(N(.07), 0.001, curve=5)

def plane_dive():
    d = 0.55
    whoosh = sweep_bp(noise(d), 2600, 700, q=3) * env(N(d), 0.1, curve=2)
    whine = osc(sweep(1400, 600, d), 'tri') * env(N(d), 0.05, curve=2) * 0.12
    return whoosh + whine

def eraser_rub():
    d = 0.08
    return bp(noise(d), 500, 2500) * np.sin(np.pi * np.linspace(0, 1, N(d))) ** 2

def erased():
    d = 0.3
    puff = lp(noise(d), 1800) * env(N(d), 0.005, curve=4)
    return mix(puff, crumple(0.25, 60, 1200, 6000) * 0.5)


# ───────────── 移動與道具 ─────────────
def jump():
    d = 0.13
    f = sweep(280, 760, d, 0.7)
    x = osc(f, 'square', 0.5) * 0.5 + osc(f, 'tri') * 0.6
    return lp(x, 3500) * env(x, 0.003, curve=3)

def land():
    d = 0.09
    thump = osc(sweep(150, 60, d), 'sine') * env(N(d), 0.001, curve=5)
    dust = lp(noise(d), 1200) * env(N(d), 0.001, curve=8) * 0.5
    return thump + dust

def spring():
    d = 0.45
    wob = 1 + 0.18 * np.sin(2 * np.pi * 16 * T(d)) * np.exp(-6 * T(d))
    f = sweep(190, 560, d, 0.4) * wob
    x = osc(f, 'sine') + 0.25 * osc(f * 2, 'tri')
    return x * env(x, 0.002, curve=3)

def pick_charcoal():
    return arp(['E5', 'B5'], 0.06, 0.14, 'tri', 5)

def pick_whiteout():
    return mix(arp(['C5', 'E5', 'G5', 'C6', 'E6'], 0.05, 0.22, 'sine', 4),
           at(0.45, (0.1, hp(noise(0.3), 6000) * env(N(.3), 0.05, curve=3) * 0.15)))

def bomb():
    d = 0.8
    boom = lp(noise(d), 500) * env(N(d), 0.002, curve=3) * 2.0
    body = osc(sweep(120, 35, d), 'sine') * env(N(d), 0.002, curve=3)
    poof = bp(noise(0.4), 800, 4000) * env(N(.4), 0.01, curve=4) * 0.5
    return at(0.85, (0, boom + body), (0.0, poof))

def swap_erase():
    d = 0.5
    return rub(d, 10) * env(N(d), 0.03, curve=1.0)

def swap_draw():
    d = 0.5
    scribble = pencil_grain(d, 2.0) * (0.5 + 0.5 * np.abs(np.sin(2 * np.pi * 6 * T(d))))
    return scribble * env(N(d), 0.02, curve=1.2) + at(0.5, (0.35, pluck(note('G5'), 0.15, 'sine', 4) * 0.4))

def drawn_made():
    d = 0.16
    f = sweep(330, 990, d, 0.3)
    x = osc(f, 'tri') * env(N(d), 0.002, curve=4)
    return x + at(d, (0.0, hp(noise(0.05), 3000) * env(N(.05), 0.001, curve=6) * 0.3))

def draw_fail():
    d = 0.25
    fizz = bp(noise(d), 700, 2500) * env(N(d), 0.005, curve=3) * 0.6
    down = osc(sweep(400, 150, d), 'square', 0.3) * env(N(d), 0.005, curve=3) * 0.35
    return lp(fizz + down, 3500)

def pencil_loop():
    """畫線的沙沙聲：要循環播放，所以頭尾要接得起來 —— 做長一點，再把尾巴疊到頭上交叉淡化"""
    d, xf = 1.2, 0.2
    x = pencil_grain(d + xf, 1.0)
    n, nx = N(d), N(xf)
    fade = np.linspace(0, 1, nx)
    head = x[:nx] * fade + x[n:n + nx] * (1 - fade)
    return np.concatenate([head, x[nx:n]])


# ───────────── 介面、過關、家 ─────────────
def ui_move():
    return pluck(1250, 0.035, 'tri', 6) * 0.8

def ui_ok():
    return arp(['A5', 'E6'], 0.05, 0.1, 'tri', 5)

def ui_back():
    return arp(['E6', 'A5'], 0.05, 0.1, 'tri', 5)

def ui_deny():
    d = 0.16
    x = osc(np.full(N(d), 140.0), 'square', 0.5) + osc(np.full(N(d), 147.0), 'square', 0.5)
    return lp(x, 1500) * env(N(d), 0.003, curve=2)

def level_clear():
    return mix(arp(['C5', 'E5', 'G5', 'C6'], 0.09, 0.25, 'tri', 4),
               at(0.6, (0.27, pluck(note('E6'), 0.3, 'sine', 3) * 0.5)))

def page_flip():
    d = 0.45
    sw = sweep_bp(noise(d), 1200, 4500, q=1.5) * np.sin(np.pi * np.linspace(0, 1, N(d))) ** 1.5
    flap = at(d, (0.33, lp(noise(0.06), 900) * env(N(.06), 0.001, curve=6) * 1.2))
    return sw + flap

def game_over():
    seq = [('G4', 0.0), ('E4', 0.28), ('C4', 0.56), ('B3', 0.84)]
    out = at(1.7, *[(t, pluck(note(n), 0.5 if i < 3 else 0.85, 'tri', 3)) for i, (n, t) in enumerate(seq)])
    return lp(out, 2500)

def game_clear():
    mel = [('C5', 0.0, 0.14), ('E5', 0.14, 0.14), ('G5', 0.28, 0.14), ('C6', 0.42, 0.3),
           ('A5', 0.74, 0.14), ('C6', 0.88, 0.14), ('E6', 1.02, 0.7)]
    lead = at(2.0, *[(t, pluck(note(n), d + 0.1, 'square', 3) * 0.5) for n, t, d in mel])
    bass = at(2.0, (0, pluck(note('C3'), 0.7, 'tri', 2)), (0.74, pluck(note('F3'), 0.3, 'tri', 2)),
              (1.02, pluck(note('G3'), 0.2, 'tri', 2)), (1.22, pluck(note('C3'), 0.75, 'tri', 2)))
    sparkle = at(2.0, (1.02, hp(noise(0.9), 6000) * env(N(.9), 0.05, curve=3) * 0.12))
    return lp(lead, 5000) + bass * 0.8 + sparkle

def unlock():
    bell = lambda f, d: (np.sin(2 * np.pi * f * T(d)) + 0.5 * np.sin(2 * np.pi * f * 3.01 * T(d))) * env(N(d), 0.002, curve=3)
    return at(0.9, (0, bell(note('G5'), 0.6)), (0.12, bell(note('D6'), 0.7)))

def hero_done():
    up = arp(['C5', 'G5', 'C6', 'E6', 'G6'], 0.045, 0.3, 'sine', 4)
    shimmer = at(0.6, (0.05, hp(noise(0.45), 5000) * env(N(.45), 0.1, curve=2) * 0.2))
    return at(0.6, (0, up)) + shimmer

def pet_hop():
    d = 0.11
    f = sweep(420, 900, d, 0.6)
    return osc(f, 'sine') * env(N(d), 0.002, curve=3) * 0.9

def pet_grab():
    return osc(sweep(700, 1100, 0.05), 'tri') * env(N(.05), 0.002, curve=4)

def pet_throw():
    d = 0.22
    return sweep_bp(noise(d), 900, 2500, q=2.5) * env(N(d), 0.03, curve=2.5)

def chirp(f0, f1, d=0.09, vib=0.0):
    f = sweep(f0, f1, d, 0.6) * (1 + vib * np.sin(2 * np.pi * 25 * T(d)))
    return osc(f, 'sine') * np.sin(np.pi * np.linspace(0, 1, N(d))) ** 0.7

def pet_note():      # 哼歌：兩個音
    return at(0.24, (0, chirp(note('E6'), note('E6'), 0.09)), (0.11, chirp(note('A6'), note('A6'), 0.11)))

def pet_heart():     # 啊～：往上再往下
    return np.concatenate([chirp(800, 1250, 0.12, 0.02), chirp(1250, 950, 0.14, 0.02)])

def pet_bang():      # !：短促往上
    return chirp(900, 1700, 0.06)

def pet_question():  # 嗯？：先平再往上翹
    return np.concatenate([chirp(700, 720, 0.09), chirp(720, 1150, 0.12)])

def door_open():
    d = 0.5
    f = 95 + 40 * np.sin(2 * np.pi * 3 * T(d)) + np.linspace(0, 60, N(d))
    gate = np.repeat(rng.uniform(0.2, 1.0, N(d) // N(0.012) + 1), N(0.012))[:N(d)]   # 每 12 ms 換一次大小：一頓一頓的嘎吱
    creak = osc(f, 'saw') * gate
    creak = bp(creak, 300, 2200) * env(N(d), 0.04, curve=1.5)
    return creak * 0.8

def door_close():
    thump = osc(sweep(110, 55, 0.15), 'sine') * env(N(.15), 0.001, curve=5)
    click = at(0.2, (0.07, bp(noise(0.02), 2000, 6000) * env(N(.02), 0.0005, curve=6) * 0.5))
    return at(0.2, (0, thump + lp(noise(0.15), 600) * env(N(.15), 0.001, curve=6) * 0.4)) + click

def whistle():
    a = chirp(note('G5') * 2, note('G5') * 2, 0.16, 0.01)
    b = chirp(note('D6') * 1.0, note('G6'), 0.2, 0.01)
    return at(0.42, (0, a), (0.2, b))


def ball_kick():      # 紙球被踢：軟軟的「噗」＋ 一點紙的沙沙
    d = 0.12
    thud = osc(sweep(260, 120, d), 'sine') * env(N(d), 0.001, curve=6)
    paper = bp(noise(d), 1200, 5000) * env(N(d), 0.001, curve=9) * 0.5
    return thud + paper

def bed_boing():      # 彈簧床：比關卡的彈簧短、軟一點
    d = 0.3
    wob = 1 + 0.12 * np.sin(2 * np.pi * 14 * T(d)) * np.exp(-8 * T(d))
    f = sweep(240, 480, d, 0.5) * wob
    return osc(f, 'sine') * env(N(d), 0.002, curve=4)


# ───────────── 特殊地形與衝撞（12/21 第 13 步）─────────────
def dash():           # BALL 衝撞起步：低沉的「轟」往上滑 ＋ 風聲
    d = 0.45
    rev = osc(sweep(90, 260, d, 0.6), 'saw') * env(N(d), 0.01, curve=2.5)
    rev = lp(rev, 1400)
    wind = sweep_bp(noise(d), 600, 2600, q=2.5) * env(N(d), 0.05, curve=2) * 0.8
    return rev + wind

def wall_tink():      # 一般子彈打在草稿牆上彈開：小小、硬硬的「叮」
    d = 0.09
    return (osc(sweep(2400, 1900, d), 'tri') * 0.6 + hp(noise(d), 4000) * 0.3) * env(N(d), 0.0005, curve=9)

def wall_crack():     # 重擊打裂：鉛筆芯折斷的「喀」＋ 碎碎的紙
    snap = hp(noise(0.02), 1800) * env(N(.02), 0.0003, curve=6) * 1.4
    thud = osc(sweep(180, 90, 0.12), 'sine') * env(N(.12), 0.001, curve=6)
    return at(0.3, (0, mix(snap, thud)), (0.02, crumple(0.2, 50, 900, 6000) * 0.6))

def wall_break():     # 草稿牆整面碎掉：大聲的揉紙 ＋ 低頻的倒塌
    boom = lp(noise(0.5), 400) * env(N(.5), 0.002, curve=4) * 1.2
    body = osc(sweep(140, 50, 0.4), 'sine') * env(N(.4), 0.002, curve=4)
    return at(0.7, (0, mix(boom, body)), (0.0, crumple(0.6, 200, 900, 8000)))

def switch_hit():     # 開關被打勾：紅筆「唰」＋ 叮咚兩個音
    tick = (bp(noise(0.08), 1500, 5000) + 0.2 * osc(sweep(900, 1500, 0.08), 'saw')) * env(N(.08), 0.005, curve=2)
    return at(0.55, (0, tick), (0.08, pluck(note('C6'), 0.25, 'sine', 4) * 0.6), (0.2, pluck(note('G6'), 0.35, 'sine', 4) * 0.6))

def gate_open():      # 閘門捲起來：紙板摩擦往上滑 ＋ 最後一聲「答」
    d = 0.6
    slide = sweep_bp(noise(d), 400, 1800, q=2) * env(N(d), 0.05, curve=1.2)
    done = arp(['E5', 'A5'], 0.08, 0.2, 'tri', 5) * 0.5
    return at(0.85, (0, slide), (0.55, done))

def no_draw():        # 筆畫被禁畫區作廢：兩聲低低的「嗶嗶」
    b = lambda: pluck(140, 0.09, 'square', 2) * 0.7
    return at(0.26, (0, b()), (0.13, b()))

def floor_tear():     # Boss 劃掉地板：很長的撕紙聲，越撕越快
    d = 0.9
    rip = sweep_bp(noise(d), 700, 3500, q=1.8) * (0.6 + 0.4 * np.abs(np.sin(2 * np.pi * np.linspace(6, 22, N(d)) * T(d))))
    rip = rip * env(N(d), 0.02, curve=1.3)
    drop = osc(sweep(120, 40, 0.5), 'sine') * env(N(.5), 0.003, curve=3)
    return at(1.1, (0, rip), (0.55, drop))


# ───────────── 打擊感（12/21 第 14 步）─────────────
def slowmo():         # 完美彈反的慢動作：往下沉的「咻——」＋ 很低的轟
    d = 0.7
    whoosh = sweep_bp(noise(d), 3000, 350, q=2.2) * env(N(d), 0.02, curve=1.6)
    sub = osc(sweep(160, 55, d), 'sine') * env(N(d), 0.05, curve=2) * 0.7
    return mix(whoosh, sub)

def pen_snap():       # 紅筆斷成兩截：很脆的「喀啦」＋ 木頭碎掉 ＋ 低頻
    crack = hp(noise(0.03), 2500) * env(N(.03), 0.0002, curve=5) * 1.6
    wood = bp(noise(0.25), 400, 2200) * env(N(.25), 0.001, curve=5)
    body = osc(sweep(220, 60, 0.35), 'tri') * env(N(.35), 0.001, curve=4)
    return at(0.6, (0, mix(crack, body)), (0.01, wood), (0.06, crumple(0.4, 120, 900, 7000) * 0.7))

def stamp():          # 蓋 100 分印章：沉沉的「碰！」＋ 紙震一下
    thump = osc(sweep(120, 45, 0.3), 'sine') * env(N(.3), 0.001, curve=4) * 1.3
    slap = lp(noise(0.06), 1800) * env(N(.06), 0.0005, curve=5)
    return at(0.6, (0, mix(thump, slap)), (0.05, crumple(0.25, 40, 1200, 5000) * 0.4))


# 檔名 → 函式（檔名要跟 audio/Sfx.cpp 裡的表一致）
SOUNDS = {
    'shoot_normal': shoot_normal, 'shoot_lance': shoot_lance, 'shoot_spread': shoot_spread,
    'shoot_bounce': shoot_bounce, 'shoot_homing': shoot_homing, 'ink_empty': ink_empty,
    'enemy_hit': enemy_hit, 'enemy_down': enemy_down, 'boss_down': boss_down,
    'player_hurt': player_hurt, 'player_death': player_death, 'fall_pit': fall_pit,
    'drawn_break': drawn_break, 'perfect': perfect,
    'boss_throw': boss_throw, 'boss_cross': boss_cross, 'boss_phase2': boss_phase2, 'ring_pop': ring_pop,
    'plane_dive': plane_dive, 'eraser_rub': eraser_rub, 'erased': erased,
    'jump': jump, 'land': land, 'spring': spring,
    'pick_charcoal': pick_charcoal, 'pick_whiteout': pick_whiteout, 'bomb': bomb,
    'swap_erase': swap_erase, 'swap_draw': swap_draw,
    'drawn_made': drawn_made, 'draw_fail': draw_fail, 'pencil_loop': pencil_loop,
    'ui_move': ui_move, 'ui_ok': ui_ok, 'ui_back': ui_back, 'ui_deny': ui_deny,
    'level_clear': level_clear, 'page_flip': page_flip, 'game_over': game_over, 'game_clear': game_clear,
    'unlock': unlock, 'hero_done': hero_done,
    'pet_hop': pet_hop, 'pet_grab': pet_grab, 'pet_throw': pet_throw,
    'pet_note': pet_note, 'pet_heart': pet_heart, 'pet_bang': pet_bang, 'pet_question': pet_question,
    'door_open': door_open, 'door_close': door_close, 'whistle': whistle,
    'ball_kick': ball_kick, 'bed_boing': bed_boing,
    'dash': dash, 'wall_tink': wall_tink, 'wall_crack': wall_crack, 'wall_break': wall_break,
    'switch_hit': switch_hit, 'gate_open': gate_open, 'no_draw': no_draw, 'floor_tear': floor_tear,
    'slowmo': slowmo, 'pen_snap': pen_snap, 'stamp': stamp,
}

def save(path, x, peak=0.85, fade=True):
    x = np.asarray(x, dtype=np.float64)
    x = hp(x, 25, 1)                          # 去掉直流偏移（方波的上下不對稱會讓整段往上偏）
    # 每個檔案「聽起來一樣大」：用最響的 100 ms 的 RMS 對齊到 -14 dB；但最大值不能超過 peak（不然會破音）
    # 實際要多大聲，在程式的表（audio/Sfx.cpp）裡調
    win = min(len(x), N(0.1))
    loud = np.sqrt(np.max(np.convolve(x ** 2, np.ones(win) / win, 'valid')))
    if loud > 0: x = x * (10 ** (-14 / 20) / loud)
    m = np.max(np.abs(x))
    if m > peak: x = x / m * peak
    if fade:                                   # 頭尾各 2～4 ms 淡入淡出：從 0 開始、回到 0，播的時候不會「啪」
        a, b = min(len(x), N(0.002)), min(len(x), N(0.004))
        x[:a] *= np.linspace(0, 1, a)
        x[-b:] *= np.linspace(1, 0, b)
    data = (np.clip(x, -1, 1) * 32767).astype('<i2')
    with wave.open(path, 'wb') as w:
        w.setnchannels(1); w.setsampwidth(2); w.setframerate(SR)
        w.writeframes(data.tobytes())

if __name__ == '__main__':
    out = sys.argv[1] if len(sys.argv) > 1 else 'sfx'
    os.makedirs(out, exist_ok=True)
    only = set(sys.argv[2:])
    for name, fn in SOUNDS.items():
        if only and name not in only: continue
        x = fn()
        if name != 'pencil_loop':   # 循環的那個不能動頭尾，否則接縫會「啪」
            fade = min(len(x), N(0.004))
            x[-fade:] *= np.linspace(1, 0, fade)
        save(os.path.join(out, name + '.wav'), x)
        print(f'{name:15s} {len(x) / SR:5.2f}s')

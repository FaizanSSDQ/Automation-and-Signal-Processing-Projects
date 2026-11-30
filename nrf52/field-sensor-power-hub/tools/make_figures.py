"""Draw the README figures from the simulator output:  make figures

Author: Faizan Saleem Siddiqui (https://github.com/FaizanSSDQ)
"""

import csv
import logging
from pathlib import Path

import matplotlib

matplotlib.use("Agg")
import matplotlib.pyplot as plt
import numpy as np

logging.getLogger("matplotlib.font_manager").setLevel(logging.ERROR)
ROOT = Path(__file__).resolve().parents[1]
BUILD, DOCS = ROOT / "build", ROOT / "docs"
BLUE, ORANGE, GREEN, PURPLE, GREY, DARK, RED = "#2b6cb0", "#dd6b20", "#2f855a", "#6b46c1", "#a0aec0", "#2d3748", "#c53030"
plt.rcParams.update({"font.size": 11, "axes.spines.top": False, "axes.spines.right": False})
STATES = ["off", "wait-rail", "inrush", "on", "back-off", "lockout"]


def load(name):
    with open(BUILD / f"{name}.csv", newline="") as f:
        rows = list(csv.DictReader(f))
    return {k: np.array([float(r[k]) for r in rows]) for k in rows[0]}


def fig_deploy():
    d = load("deploy")
    t = d["t_h"]
    fig, (a, b, c) = plt.subplots(3, 1, figsize=(13, 9.2), sharex=True,
                                  gridspec_kw={"height_ratios": [1.3, 1, 1]})
    for day, label in enumerate(["sunny", "overcast (8 %)", "storm (2 %)", "sunny"]):
        for ax in (a, b, c):
            ax.axvspan(24 * day + 18, 24 * day + 30, color=GREY, alpha=0.10, lw=0)
        a.text(24 * day + 12, 104, label, ha="center", color=DARK, fontsize=10)
    shed = d["shed"] > 0
    if shed.any():
        on, off = t[np.argmax(shed)], t[len(shed) - 1 - np.argmax(shed[::-1])]
        a.axvspan(on, off, color=ORANGE, alpha=0.12, lw=0)
        a.text((on + off) / 2, 56, "port A shed\n(below 25 %)", ha="center", color=DARK, fontsize=10)
    a.plot(t, d["soc_true"], color=GREY, lw=4, label="true state of charge")
    a.plot(t, d["soc_est"], color=BLUE, lw=1.6, label="hub estimate (coulomb counting + OCV anchor)")
    a.axhline(25, color=ORANGE, ls="--", lw=1)
    a.axhline(10, color=RED, ls="--", lw=1)
    a.text(96.5, 25, "shed port A", color=DARK, fontsize=9, va="center")
    a.text(96.5, 10, "shed all", color=DARK, fontsize=9, va="center")
    a.set_ylim(0, 110)
    a.set_ylabel("battery (%)")
    a.legend(loc="lower left", fontsize=9, frameon=False)
    a.set_title("96 hours in the field on a 2000 mAh cell and a 2 W solar panel")

    hourly = (t // 1).astype(int)
    hrs = np.unique(hourly)
    sun = np.array([d["sun_ma"][hourly == h].mean() for h in hrs])
    chg = np.array([d["chg_ma"][hourly == h].mean() for h in hrs])
    b.fill_between(hrs + 0.5, sun, color=GREEN, alpha=0.15, step="mid", label="solar current available")
    b.step(hrs + 0.5, chg, where="mid", color=GREEN, lw=1.6, label="TP4586 charging the cell")
    b.set_ylabel("current (mA)")
    b.legend(loc="upper right", fontsize=9, frameon=False)

    c.plot(t, d["mwh_a"] / 1000, color=BLUE, lw=2, label="port A: air-quality sensor (normal priority)")
    c.plot(t, d["mwh_b"] / 1000, color=ORANGE, lw=2, ls="--", label="port B: logger + radio (critical)")
    c.set_ylabel("energy delivered (Wh)")
    c.set_xlabel("time (h)")
    c.legend(loc="upper left", fontsize=9, frameon=False)
    c.set_xlim(0, 96)
    c.set_xticks(range(0, 97, 12))
    for ax in (a, b, c):
        ax.grid(alpha=0.25)
    fig.tight_layout()
    fig.savefig(DOCS / "deployment.png", dpi=130)
    plt.close(fig)
    return {
        "shed_hours": float(shed.sum() / 60.0),
        "max_soc_error": float(np.abs(d["soc_true"] - d["soc_est"]).max()),
        "wh_a": float(d["mwh_a"][-1] / 1000),
        "wh_b": float(d["mwh_b"][-1] / 1000),
        "min_soc": float(d["soc_true"].min()),
    }


def fig_cycle():
    d = load("cycle")
    t = d["t_ms"] - 20.0                                     # 0 = schedule edge
    t = np.concatenate([[-10, -0.01], t])
    def pad(k):
        return np.concatenate([[0, 0], d[k]])
    fig, (a, b) = plt.subplots(2, 1, figsize=(11, 6.4), sharex=True, gridspec_kw={"height_ratios": [1, 1.6]})
    a.step(t, pad("rail") + 1.3, where="post", color=GREEN, lw=2)
    a.step(t, pad("sw_a"), where="post", color=BLUE, lw=2)
    a.set_yticks([0.5, 1.8], ["port A switch", "TP4586 boost (EN low)"])
    a.set_ylim(-0.2, 2.6)
    a.set_title("One power-up of port A: rail first, switch after settling, inrush blanked")
    st = pad("state_a")
    labels = ((1, "wait\nfor rail", 250), (2, "inrush\n(limit blanked)", 300), (3, "on, supervised every 10 ms", 300))
    for s0, name, y in labels:
        idx = np.where(st == s0)[0]
        if len(idx):
            x0, x1 = t[idx[0]], t[idx[-1]] + 1
            for ax in (a, b):
                ax.axvspan(x0, x1, color=[GREY, ORANGE, GREEN][s0 - 1], alpha=0.10, lw=0)
            xc = (x0 + x1) / 2 if s0 < 3 else x0 + 60
            b.text(xc, y, name, ha="center", fontsize=9, color=DARK)
    b.plot(t, pad("ma_a"), color=BLUE, lw=1.8, label="port A current (mA)")
    b.axhline(200, color=RED, ls="--", lw=1)
    b.text(175, 205, "software limit 200 mA", ha="right", fontsize=9, color=DARK)
    b2 = b.twinx()
    b2.plot(t, pad("mv_a") / 1000, color=PURPLE, lw=1.4, ls=":")
    b2.set_ylabel("port voltage (V, dotted)", color=PURPLE)
    b2.set_ylim(0, 5.6)
    b2.spines["top"].set_visible(False)
    b.set_ylabel("current (mA)")
    b.set_xlabel("time from the schedule edge (ms)")
    b.set_ylim(-10, 380)
    b.set_xlim(-10, 180)
    for ax in (a, b):
        ax.grid(alpha=0.25)
    fig.tight_layout()
    fig.savefig(DOCS / "power_up.png", dpi=130)
    plt.close(fig)


def fig_faults():
    d = load("faults")
    t = d["t_s"]
    fig, (a, b) = plt.subplots(2, 1, figsize=(13, 6.8), sharex=True, gridspec_kw={"height_ratios": [1.4, 1]})
    a.plot(t, d["ma_b"], color=ORANGE, lw=1.2, label="port B: logger, always on")
    a.plot(t, d["ma_a"], color=BLUE, lw=1.0, alpha=0.8, label="port A: 20 s every 60 s, unaffected")
    a.axhline(200, color=RED, ls="--", lw=1)
    a.text(198, 225, "200 mA limit", ha="right", fontsize=9, color=DARK)
    a.axvline(20, color=DARK, lw=0.8)
    a.axvline(60, color=DARK, lw=0.8)
    a.text(21, 1120, "heater stalls\n(225 mA)", fontsize=9.5, color=DARK, va="top")
    a.text(61, 1120, "cable crushed\n(1.2 A short)", fontsize=9.5, color=DARK, va="top")
    a.set_ylabel("current (mA)")
    a.set_ylim(-20, 1300)
    a.legend(loc="upper right", fontsize=9, frameon=False)
    a.set_title("Port B faults: back-off doubles, lockout after five; port A keeps its schedule")

    b.step(t, d["state_b"], where="post", color=ORANGE, lw=1.8)
    b.set_yticks(range(6), STATES)
    b.set_ylim(-0.4, 6.2)
    faults = np.where(np.diff(d["faults_total_b"]) > 0)[0] + 1
    retries = t[np.where((d["state_b"][1:] == 1) & (d["state_b"][:-1] == 4))[0] + 1]
    lines = []
    for n, i in enumerate(faults, start=1):
        kind = {1: "software over-current", 2: "INA3221 alert", 3: "TP4586 output latch"}.get(int(d["fault_b"][i]), "?")
        b.plot([t[i]], [d["state_b"][i]], "o", color=RED, ms=6, zorder=5)
        b.text(t[i], d["state_b"][i] + 0.35, str(n), ha="center", fontsize=9, color=RED, fontweight="bold")
        lines.append(f"{n}  {t[i]:7.2f} s  {kind}")
    for i, r in zip(faults, retries):
        b.annotate("", (r, 2.6), (t[i], 2.6), arrowprops={"arrowstyle": "<->", "color": DARK, "lw": 0.9})
        b.text((t[i] + r) / 2, 2.75, f"{r - t[i]:.0f} s", ha="center", fontsize=9, color=DARK)
    b.text(197, 0.1, "\n".join(lines), ha="right", va="bottom", fontsize=8.5, family="monospace", color=DARK,
           bbox={"boxstyle": "round", "fc": "white", "ec": GREY})
    b.set_xlabel("time (s)")
    b.set_xlim(0, 200)
    for ax in (a, b):
        ax.grid(alpha=0.25)
    fig.tight_layout()
    fig.savefig(DOCS / "fault_handling.png", dpi=130)
    plt.close(fig)
    ev = [(float(t[i]), int(d["fault_b"][i])) for i in faults]
    return ev


def fig_runtime():
    d = load("nosun")
    t = d["t_h"]
    end = t[-1]
    est = d["runtime_h"]
    fig, (a, b) = plt.subplots(1, 2, figsize=(13, 4.8))
    a.plot(t, d["soc_true"], color=GREY, lw=4, label="true")
    a.plot(t, d["soc_est"], color=BLUE, lw=1.5, label="hub estimate")
    shed = t[np.argmax(d["shed"] > 0)]
    a.axvline(shed, color=ORANGE, ls="--", lw=1)
    a.text(shed + 0.8, 80, f"port A shed\nat {shed:.0f} h", fontsize=9.5, color=DARK)
    a.set_xlabel("time (h)")
    a.set_ylabel("state of charge (%)")
    a.set_title("No sun: full cell down to the 10 % reserve")
    a.legend(frameon=False, fontsize=9)
    b.plot(t, end - t, color=GREY, lw=4, label="actual time left to the reserve")
    b.plot(t, est, color=BLUE, lw=1.5, label="hub runtime estimate (2 h average)")
    b.axvline(shed, color=ORANGE, ls="--", lw=1)
    b.set_xlabel("time (h)")
    b.set_ylabel("runtime left (h)")
    b.set_title("Runtime estimate vs. reality")
    b.set_ylim(0, 70)
    b.legend(frameon=False, fontsize=9)
    for ax in (a, b):
        ax.grid(alpha=0.25)
        ax.set_xlim(0, end + 1)
    fig.tight_layout()
    fig.savefig(DOCS / "runtime.png", dpi=130)
    plt.close(fig)
    after = t > shed + 2
    return {"hours_to_reserve": float(end), "shed_at": float(shed),
            "max_err_after_shed": float(np.abs((end - t) - est)[after].max())}


if __name__ == "__main__":
    DOCS.mkdir(exist_ok=True)
    print("deployment:", fig_deploy())
    fig_cycle()
    print("faults:", fig_faults())
    print("runtime:", fig_runtime())

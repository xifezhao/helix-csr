#!/usr/bin/env python3
"""
Unified Nature (NPG) Publication-Grade Figure Generator for HELIX-CSR (IEEE TC).
Generates all 6 real-data statistical figures (exact 7.16 in double-column width)
and the single-column Epoch-Coupled DelIndex Reclamation diagram (exact 3.50 in width)
directly from archived Colab CSV files in results_colab/.
"""
import csv
import math
import os
from collections import defaultdict

import matplotlib
matplotlib.use("Agg")
import matplotlib.pyplot as plt
from matplotlib.patches import FancyBboxPatch, Rectangle

# =============================================================================
# 1. Shared Nature (NPG) Global Visual Specification
# =============================================================================
DOUBLE_W = 7.16   # IEEEtran \textwidth (182 mm) -> 1:1 embed
SINGLE_W = 3.50   # IEEEtran \columnwidth (89 mm) -> 1:1 embed

plt.rcParams.update({
    "font.family": "sans-serif",
    "font.sans-serif": ["Arial", "Helvetica", "DejaVu Sans"],
    "mathtext.fontset": "dejavusans",
    "pdf.fonttype": 42,
    "ps.fonttype": 42,
    "axes.linewidth": 0.75,
    "axes.edgecolor": "#222222",
    "axes.labelcolor": "#111111",
    "axes.labelsize": 8.0,
    "axes.titlesize": 8.0,
    "axes.titlepad": 4.0,
    "xtick.labelsize": 7.0,
    "ytick.labelsize": 7.0,
    "xtick.direction": "out",
    "ytick.direction": "out",
    "xtick.major.size": 3.0,
    "ytick.major.size": 3.0,
    "xtick.minor.size": 1.6,
    "ytick.minor.size": 1.6,
    "xtick.major.width": 0.75,
    "ytick.major.width": 0.75,
    "xtick.minor.width": 0.55,
    "ytick.minor.width": 0.55,
    "xtick.color": "#222222",
    "ytick.color": "#222222",
    "legend.fontsize": 7.0,
    "legend.frameon": False,
    "legend.handlelength": 1.6,
    "legend.columnspacing": 1.1,
    "legend.handletextpad": 0.45,
    "lines.linewidth": 1.4,
    "lines.markersize": 4.2,
    "patch.linewidth": 0.5,
})

# Locked Okabe-Ito / NPG color, linestyle, and marker map
STYLE = {
    "HELIX-CSR":           {"color": "#0072B2", "ls": "-",  "mk": "o"},
    "RadixGraph":          {"color": "#D55E00", "ls": "--", "mk": "s"},
    "Teseo":               {"color": "#009E73", "ls": "-.", "mk": "^"},
    "LiveGraph":           {"color": "#CC79A7", "ls": ":",  "mk": "D"},
    "HELIX-CSR(no-fence)": {"color": "#56B4E9", "ls": "--", "mk": "v"},
    "PMA-only":            {"color": "#E69F00", "ls": "--", "mk": "s"},
    "Fixed-Log+PMA":       {"color": "#7F7F7F", "ls": "-.", "mk": "^"},
    "w/o-Hysteresis":      {"color": "#4D4D4D", "ls": ":",  "mk": "D"},
}

SCRIPT_DIR = os.path.dirname(os.path.abspath(__file__))
REPO_ROOT = os.path.dirname(SCRIPT_DIR)
BASE = os.path.join(SCRIPT_DIR, "results_colab")
OUT = os.path.join(REPO_ROOT, "figures")
os.makedirs(OUT, exist_ok=True)


def read_csv(name):
    with open(f"{BASE}/{name}", newline="") as f:
        return list(csv.DictReader(f))


def mean_std(vals):
    m = sum(vals) / len(vals)
    if len(vals) <= 1:
        return m, 0.0
    v = sum((x - m) ** 2 for x in vals) / len(vals)
    return m, math.sqrt(v)


def style_ax(ax, right_spine=False, grid_y=True):
    """Apply Nature minimalist axes: no top/right spines, outward ticks, subtle y-grid."""
    ax.spines["top"].set_visible(False)
    ax.spines["right"].set_visible(right_spine)
    ax.spines["left"].set_linewidth(0.75)
    ax.spines["bottom"].set_linewidth(0.75)
    if right_spine:
        ax.spines["right"].set_linewidth(0.75)
    ax.tick_params(axis="both", which="both", direction="out")
    if grid_y:
        ax.set_axisbelow(True)
        ax.grid(True, axis="y", which="major", linestyle="--",
                linewidth=0.45, color="#D9D9D9", alpha=0.8)


def panel_tag(ax, letter, x=-0.16, y=1.06):
    """Nature lowercase 9 pt bold panel label outside top-left."""
    ax.text(x, y, letter, transform=ax.transAxes,
            fontsize=9.0, fontweight="bold", color="#111111",
            va="bottom", ha="left")


# =============================================================================
# Fig 1 (Exp-0): Empirical Motivation (7.16 x 2.22 in, 3 panels a, b, c)
# =============================================================================
rows0 = read_csv("exp0_motivation.csv")
acc0 = defaultdict(list)
for r in rows0:
    key = (r["system"], float(r["alpha"]))
    acc0[key].append((float(r["mops"]), float(r["lock_wait_ms"]),
                      float(r["write_amp"]), float(r["hwm_gb"])))

alphas = [0.0, 0.5, 1.0, 1.5, 2.0]
fig, (ax1, ax2, ax3) = plt.subplots(1, 3, figsize=(DOUBLE_W, 2.22), dpi=300)
fig.subplots_adjust(left=0.068, right=0.935, bottom=0.18, top=0.79, wspace=0.36)

for ax in (ax1, ax2):
    ax.axvspan(1.0, 2.08, color="#D55E00", alpha=0.055, zorder=0)
    ax.axvline(1.0, color="#666666", linestyle="--", linewidth=0.75, alpha=0.75)

for sys_name in ["HELIX-CSR", "PMA-only", "Fixed-Log+PMA"]:
    st = STYLE[sys_name]
    mops_m = [mean_std([v[0] for v in acc0[(sys_name, a)]])[0] for a in alphas]
    mops_s = [mean_std([v[0] for v in acc0[(sys_name, a)]])[1] for a in alphas]
    wait_m = [mean_std([v[1] for v in acc0[(sys_name, a)]])[0] for a in alphas]
    hwm_m  = [mean_std([v[3] for v in acc0[(sys_name, a)]])[0] for a in alphas]

    ax1.errorbar(alphas, mops_m, yerr=mops_s, label=sys_name,
                 color=st["color"], linestyle=st["ls"], marker=st["mk"],
                 capsize=1.8, elinewidth=0.8, capthick=0.7)
    ax2.plot(alphas, wait_m, color=st["color"], linestyle=st["ls"], marker=st["mk"])
    ax3.plot(alphas, hwm_m,  color=st["color"], linestyle=st["ls"], marker=st["mk"])

# Panel a
ax1.text(1.05, 11.4, "Crossover\n($\\alpha\\approx 1.0$)", fontsize=6.5, color="#333333", va="top")
ax1.annotate("1.88$\\times$", xy=(2.0, 1.56), xytext=(1.50, 4.1),
             fontsize=6.8, fontweight="bold", color=STYLE["HELIX-CSR"]["color"],
             arrowprops=dict(arrowstyle="->", color=STYLE["HELIX-CSR"]["color"], lw=0.8))
ax1.set_xlabel(r"Zipfian skew ($\alpha$)")
ax1.set_ylabel("Throughput (M edges/s)")
ax1.set_title("Ingestion & crossover")
ax1.set_xticks(alphas)
ax1.set_xlim(-0.08, 2.08)
ax1.set_ylim(0, 14.2)
style_ax(ax1)
panel_tag(ax1, "a")

# Panel b
ax2.annotate("460$\\times$ surge\n(14.75 s)", xy=(2.0, 14749), xytext=(1.04, 24000),
             fontsize=6.5, fontweight="bold", color=STYLE["PMA-only"]["color"],
             arrowprops=dict(arrowstyle="->", color=STYLE["PMA-only"]["color"], lw=0.8))
ax2.annotate("$-$43% wait", xy=(2.0, 8452), xytext=(1.25, 1100),
             fontsize=6.6, fontweight="bold", color=STYLE["HELIX-CSR"]["color"],
             arrowprops=dict(arrowstyle="->", color=STYLE["HELIX-CSR"]["color"], lw=0.8))
ax2.set_yscale("log")
ax2.set_xlabel(r"Zipfian skew ($\alpha$)")
ax2.set_ylabel("Lock wait time (ms)")
ax2.set_title("Lock contention")
ax2.set_xticks(alphas)
ax2.set_xlim(-0.08, 2.08)
ax2.set_ylim(1.0, 2.6e5)
style_ax(ax2)
panel_tag(ax2, "b")

# Panel c: Peak RAM + PMA-only WA bars
ax3_r = ax3.twinx()
wa_pma = [mean_std([v[2] for v in acc0[("PMA-only", a)]])[0] for a in alphas]
ax3_r.bar(alphas, wa_pma, width=0.22, color="#E69F00", alpha=0.25,
          edgecolor="#996300", linewidth=0.5, label="PMA-only WA", zorder=1)
ax3.set_zorder(ax3_r.get_zorder() + 1)
ax3.patch.set_visible(False)

ax3.annotate("1.73$\\times$ RAM\nbloat", xy=(0.5, 0.365), xytext=(0.05, 0.392),
             fontsize=6.5, fontweight="bold", color=STYLE["Fixed-Log+PMA"]["color"],
             arrowprops=dict(arrowstyle="->", color=STYLE["Fixed-Log+PMA"]["color"], lw=0.8))
ax3.set_xlabel(r"Zipfian skew ($\alpha$)")
ax3.set_ylabel("Peak VmHWM (GB)")
ax3_r.set_ylabel(r"PMA write amp. ($\times$)", color="#996300")
ax3_r.tick_params(axis="y", colors="#996300", direction="out")
ax3_r.spines["top"].set_visible(False)
ax3_r.spines["left"].set_visible(False)
ax3_r.spines["right"].set_color("#996300")
ax3_r.spines["right"].set_linewidth(0.75)
ax3.set_title("Memory vs. write amp.")
ax3.set_xticks(alphas)
ax3.set_xlim(-0.22, 2.22)
ax3.set_ylim(0.18, 0.445)
ax3_r.set_ylim(0.0, 3.6)
style_ax(ax3, right_spine=False)
panel_tag(ax3, "c")

h1, l1 = ax1.get_legend_handles_labels()
h3r, l3r = ax3_r.get_legend_handles_labels()
fig.legend(h1 + h3r, l1 + l3r, loc="upper center", bbox_to_anchor=(0.50, 0.995), ncol=4)
fig.savefig(f"{OUT}/fig_motivation.pdf")
plt.close(fig)


# =============================================================================
# Fig 2 (Exp-1): Scalability, 4-Dataset Ingestion & Full-Scale P99 (7.16 x 2.22 in)
# =============================================================================
rows1 = read_csv("exp1_scalability.csv")
acc1 = defaultdict(list)
for r in rows1:
    acc1[(r["system"], int(r["threads"]))].append(float(r["mops"]))
rows1f = read_csv("exp1_datasets_full.csv")
by_ds_sys = {(r["dataset"], r["system"]): r for r in rows1f}

fig, (ax1, ax2, ax3) = plt.subplots(1, 3, figsize=(DOUBLE_W, 2.22), dpi=300)
fig.subplots_adjust(left=0.068, right=0.985, bottom=0.20, top=0.79, wspace=0.33)
threads = [1, 2, 4, 8]
sys_order = ["HELIX-CSR", "RadixGraph", "Teseo", "LiveGraph"]

# Panel a: Multi-thread scaling
for sys_name in sys_order:
    st = STYLE[sys_name]
    ms = [mean_std(acc1[(sys_name, t)]) for t in threads]
    ax1.errorbar(threads, [v[0] for v in ms], yerr=[v[1] for v in ms],
                 label=sys_name, color=st["color"], linestyle=st["ls"], marker=st["mk"],
                 capsize=1.8, elinewidth=0.8, capthick=0.7)

ax1.annotate("14.6$\\times$ vs. Teseo\n55$\\times$ vs. LiveGraph",
             xy=(8, 8.46), xytext=(1.6, 1.25),
             fontsize=6.5, fontweight="bold", color=STYLE["HELIX-CSR"]["color"],
             arrowprops=dict(arrowstyle="->", color=STYLE["HELIX-CSR"]["color"], lw=0.8))
ax1.set_yscale("log")
ax1.set_xticks(threads)
ax1.set_xlim(0.6, 8.5)
ax1.set_ylim(0.02, 24.0)
ax1.set_xlabel("Worker threads")
ax1.set_ylabel("Throughput (M edges/s)")
ax1.set_title("Thread scaling (StackOv. 5M)")
style_ax(ax1)
panel_tag(ax1, "a")

# Panel b: 8T Ingestion (10M)
ds10_keys = ["stackoverflow_10M", "livejournal_10M", "orkut_10M", "twitter_100M_10M"]
ds_short = ["StackOv.", "LiveJ.", "Orkut", "Twitter"]
x = list(range(len(ds_short)))
w4 = 0.19
for idx, sys_name in enumerate(sys_order):
    vals = [float(by_ds_sys[(dk, sys_name)]["mops"]) for dk in ds10_keys]
    ax2.bar([xi + (idx - 1.5) * w4 for xi in x], vals, width=w4,
            color=STYLE[sys_name]["color"], edgecolor="#222222", linewidth=0.5)

for xi, dk, tag in [(1, "livejournal_10M", "1.9$\\times$"),
                    (2, "orkut_10M", "2.8$\\times$"),
                    (3, "twitter_100M_10M", "1.6$\\times$")]:
    top_y = float(by_ds_sys[(dk, "HELIX-CSR")]["mops"])
    ax2.text(xi - 1.5 * w4, top_y * 1.18, tag, ha="center", va="bottom",
             fontsize=6.5, fontweight="bold", color=STYLE["HELIX-CSR"]["color"])

ax2.set_yscale("log")
ax2.set_xticks(x)
ax2.set_xticklabels(ds_short)
ax2.set_ylim(0.08, 48.0)
ax2.set_ylabel("8T throughput (M edges/s)")
ax2.set_title("8-thread ingestion (10M)")
style_ax(ax2)
panel_tag(ax2, "b")

# Panel c: Full-Scale P99 Latency
ds_full_keys = ["stackoverflow_full", "livejournal_full", "orkut_full", "twitter_100M_full"]
ds_full_lbls = ["StackOv.\n(63.5M)", "LiveJ.\n(69.0M)", "Orkut\n(117.2M)", "Twitter\n(100.0M)"]
w2 = 0.34
for idx, sys_name in enumerate(["HELIX-CSR", "RadixGraph"]):
    vals = [float(by_ds_sys[(dk, sys_name)]["q_p99_us"]) for dk in ds_full_keys]
    ax3.bar([xi + (idx - 0.5) * w2 for xi in x], vals, width=w2,
            color=STYLE[sys_name]["color"], edgecolor="#222222", linewidth=0.5)

for xi, dk in enumerate(ds_full_keys):
    h_p99 = float(by_ds_sys[(dk, "HELIX-CSR")]["q_p99_us"])
    r_p99 = float(by_ds_sys[(dk, "RadixGraph")]["q_p99_us"])
    ax3.text(xi, r_p99 + 4.5, f"{r_p99 / h_p99:.1f}$\\times$", ha="center", va="bottom",
             fontsize=6.6, fontweight="bold", color=STYLE["HELIX-CSR"]["color"])

ax3.set_xticks(x)
ax3.set_xticklabels(ds_full_lbls, fontsize=6.6)
ax3.set_ylim(0, 180)
ax3.set_ylabel(r"P99 query latency ($\mu$s)")
ax3.set_title("Full-scale P99 latency")
style_ax(ax3)
panel_tag(ax3, "c")

h1, l1 = ax1.get_legend_handles_labels()
fig.legend(h1, l1, loc="upper center", bbox_to_anchor=(0.50, 0.995), ncol=4)
fig.savefig(f"{OUT}/fig_scalability.pdf")
plt.close(fig)


# =============================================================================
# Fig 3 (Exp-2): Temporal Selectivity & Bounded-Jitter OOO (7.16 x 2.22 in)
# =============================================================================
rows2 = read_csv("exp2_temporal.csv")
fig, (ax1, ax2, ax3) = plt.subplots(1, 3, figsize=(DOUBLE_W, 2.22), dpi=300)
fig.subplots_adjust(left=0.068, right=0.985, bottom=0.19, top=0.79, wspace=0.31)

full_systems = [
    ("HELIX-CSR", "HELIX-CSR (Dual Fence)"),
    ("HELIX-CSR(no-fence)", "HELIX-CSR (No Fence)"),
    ("RadixGraph", "RadixGraph"),
]

# Panel a: In-Order 63.5M
ax1.axvspan(0, 12, color="#0072B2", alpha=0.065, zorder=0)
for sys_name, lbl in full_systems:
    st = STYLE[sys_name]
    pts = [r for r in rows2 if r["dataset"] == "stackoverflow_full"
           and abs(float(r["ooo_ratio"]) - 0.0) < 1e-6 and r["system"] == sys_name]
    pts.sort(key=lambda r: float(r["selectivity"]))
    ax1.plot([float(r["selectivity"]) * 100 for r in pts],
             [float(r["p99_us"]) for r in pts],
             color=st["color"], linestyle=st["ls"], marker=st["mk"])

ax1.annotate("8.8$\\times$ vs. Radix\n3.0$\\times$ vs. No-Fence",
             xy=(1, 5.23), xytext=(22, 4.0),
             fontsize=6.5, fontweight="bold", color=STYLE["HELIX-CSR"]["color"],
             arrowprops=dict(arrowstyle="->", color=STYLE["HELIX-CSR"]["color"], lw=0.8))
ax1.set_yscale("log")
ax1.set_xlabel("Window selectivity (%)")
ax1.set_ylabel(r"P99 latency ($\mu$s)")
ax1.set_title("In-order (StackOv. 63.5M)")
ax1.set_xticks([1, 10, 25, 50, 100])
ax1.set_xlim(-3, 104)
ax1.set_ylim(2.4, 240)
style_ax(ax1)
panel_tag(ax1, "a")

# Panel b: 20% OOO 63.5M
ax2.axvspan(0, 12, color="#0072B2", alpha=0.065, zorder=0)
for sys_name, lbl in full_systems:
    st = STYLE[sys_name]
    pts = [r for r in rows2 if r["dataset"] == "stackoverflow_full"
           and abs(float(r["ooo_ratio"]) - 0.2) < 1e-6 and r["system"] == sys_name]
    pts.sort(key=lambda r: float(r["selectivity"]))
    ax2.plot([float(r["selectivity"]) * 100 for r in pts],
             [float(r["p99_us"]) for r in pts],
             color=st["color"], linestyle=st["ls"], marker=st["mk"])

ax2.annotate("5.0$\\times$ vs. Radix\n(1% window)",
             xy=(1, 8.75), xytext=(22, 3.4),
             fontsize=6.5, fontweight="bold", color=STYLE["HELIX-CSR"]["color"],
             arrowprops=dict(arrowstyle="->", color=STYLE["HELIX-CSR"]["color"], lw=0.8))
ax2.set_yscale("log")
ax2.set_xlabel("Window selectivity (%)")
ax2.set_ylabel(r"P99 latency ($\mu$s)")
ax2.set_title("20% OOO (StackOv. 63.5M)")
ax2.set_xticks([1, 10, 25, 50, 100])
ax2.set_xlim(-3, 104)
ax2.set_ylim(2.4, 240)
style_ax(ax2)
panel_tag(ax2, "b")

# Panel c: 0-50% OOO Sweep (5M, 5% win)
for sys_name, lbl in [
    ("HELIX-CSR", "HELIX-CSR"),
    ("HELIX-CSR(no-fence)", "No-Fence"),
    ("RadixGraph", "RadixGraph"),
    ("Teseo", "Teseo"),
    ("LiveGraph", "LiveGraph"),
]:
    st = STYLE[sys_name]
    pts = [r for r in rows2 if r["dataset"] == "stackoverflow_5M"
           and abs(float(r["selectivity"]) - 0.05) < 1e-6 and r["system"] == sys_name]
    pts.sort(key=lambda r: float(r["ooo_ratio"]))
    ax3.plot([float(r["ooo_ratio"]) * 100 for r in pts],
             [float(r["p99_us"]) for r in pts],
             label=lbl, color=st["color"], linestyle=st["ls"], marker=st["mk"])

ax3.annotate("3.2$\\times$ vs. Teseo",
             xy=(50, 8.94), xytext=(12, 3.9),
             fontsize=6.5, fontweight="bold", color=STYLE["HELIX-CSR"]["color"],
             arrowprops=dict(arrowstyle="->", color=STYLE["HELIX-CSR"]["color"], lw=0.8))
ax3.set_yscale("log")
ax3.set_xlabel("Out-of-order ratio (%)")
ax3.set_ylabel(r"P99 latency ($\mu$s)")
ax3.set_title("OOO sweep (5M, 5% win.)")
ax3.set_xticks([0, 5, 20, 50])
ax3.set_xlim(-3, 53)
ax3.set_ylim(1.2, 48)
style_ax(ax3)
panel_tag(ax3, "c")

h3, l3 = ax3.get_legend_handles_labels()
fig.legend(h3, l3, loc="upper center", bbox_to_anchor=(0.50, 0.995), ncol=5)
fig.savefig(f"{OUT}/fig_temporal_ooo.pdf")
plt.close(fig)


# =============================================================================
# Fig 4 (Exp-3): Graph Analytics 2-Hop, BFS, SSSP (7.16 x 2.22 in)
# =============================================================================
rows3 = read_csv("exp3_analytics.csv")
by3 = {(r["dataset"], r["system"]): r for r in rows3}

fig, (ax1, ax2, ax3) = plt.subplots(1, 3, figsize=(DOUBLE_W, 2.22), dpi=300)
fig.subplots_adjust(left=0.068, right=0.985, bottom=0.20, top=0.79, wspace=0.33)
ds3_keys = ["stackoverflow_5M", "livejournal_5M", "orkut_5M", "twitter_5M"]
ds3_short = ["StackOv.", "LiveJ.", "Orkut", "Twitter"]
ds3_vis = ["StackOv.\n(3.8M)", "LiveJ.\n(13.2M)", "Orkut\n(7.2M)", "Twitter\n(173K)"]
x = list(range(len(ds3_keys)))
w = 0.19

for idx, sys_name in enumerate(sys_order):
    two_us  = [float(by3[(dk, sys_name)]["two_hop_ms"]) * 1000.0 for dk in ds3_keys]
    bfs_ms  = [float(by3[(dk, sys_name)]["bfs_ms"]) for dk in ds3_keys]
    sssp_ms = [float(by3[(dk, sys_name)]["sssp_ms"]) for dk in ds3_keys]
    pos = [xi + (idx - 1.5) * w for xi in x]
    ax1.bar(pos, two_us,  width=w, label=sys_name,
            color=STYLE[sys_name]["color"], edgecolor="#222222", linewidth=0.5)
    ax2.bar(pos, bfs_ms,  width=w,
            color=STYLE[sys_name]["color"], edgecolor="#222222", linewidth=0.5)
    ax3.bar(pos, sssp_ms, width=w,
            color=STYLE[sys_name]["color"], edgecolor="#222222", linewidth=0.5)

lbl_bbox = dict(boxstyle="round,pad=0.05", fc="white", ec="none", alpha=0.88)
for xi, dk in enumerate(ds3_keys):
    h_2h = float(by3[(dk, "HELIX-CSR")]["two_hop_ms"]) * 1000.0
    r_2h = float(by3[(dk, "RadixGraph")]["two_hop_ms"]) * 1000.0
    if r_2h / h_2h >= 1.35:
        ax1.text(xi - 1.55 * w, h_2h * 1.18, f"{r_2h / h_2h:.1f}$\\times$",
                 ha="center", va="bottom", fontsize=6.3, fontweight="bold",
                 color=STYLE["HELIX-CSR"]["color"], bbox=lbl_bbox, zorder=6)

    h_bfs = float(by3[(dk, "HELIX-CSR")]["bfs_ms"])
    r_bfs = float(by3[(dk, "RadixGraph")]["bfs_ms"])
    ax2.text(xi - 1.55 * w, h_bfs * 1.24, f"{r_bfs / h_bfs:.1f}$\\times$",
             ha="center", va="bottom", fontsize=6.3, fontweight="bold",
             color=STYLE["HELIX-CSR"]["color"], bbox=lbl_bbox, zorder=6)

    h_sssp = float(by3[(dk, "HELIX-CSR")]["sssp_ms"])
    r_sssp = float(by3[(dk, "RadixGraph")]["sssp_ms"])
    if r_sssp / h_sssp >= 1.15:
        ax3.text(xi - 1.55 * w, h_sssp * 1.18, f"{r_sssp / h_sssp:.1f}$\\times$",
                 ha="center", va="bottom", fontsize=6.3, fontweight="bold",
                 color=STYLE["HELIX-CSR"]["color"], bbox=lbl_bbox, zorder=6)

ax1.set_yscale("log")
ax1.set_xticks(x)
ax1.set_xticklabels(ds3_short)
ax1.set_ylim(1.2, 1000)
ax1.set_ylabel(r"2-hop latency ($\mu$s)")
ax1.set_title("2-hop causal traversal")
style_ax(ax1)
panel_tag(ax1, "a")

ax2.set_yscale("log")
ax2.set_xticks(x)
ax2.set_xticklabels(ds3_vis, fontsize=6.6)
ax2.set_ylim(5.0, 7000)
ax2.set_ylabel("BFS latency (ms)")
ax2.set_title("Full-span BFS")
style_ax(ax2)
panel_tag(ax2, "b")

ax3.set_yscale("log")
ax3.set_xticks(x)
ax3.set_xticklabels(ds3_vis, fontsize=6.6)
ax3.set_ylim(30.0, 7000)
ax3.set_ylabel("SSSP latency (ms)")
ax3.set_title("Full-span SSSP (Dijkstra)")
style_ax(ax3)
panel_tag(ax3, "c")

h1, l1 = ax1.get_legend_handles_labels()
fig.legend(h1, l1, loc="upper center", bbox_to_anchor=(0.50, 0.995), ncol=4)
fig.savefig(f"{OUT}/fig_analytics.pdf")
plt.close(fig)


# =============================================================================
# Fig 5 (Exp-4 & Exp-5): Ablation & Sensitivity (7.16 x 2.20 in, 3 panels)
# =============================================================================
rows4 = read_csv("exp4_ablation.csv")
ab_so = {r["system"]: r for r in rows4 if r["dataset"] == "stackoverflow_full"}
rows5 = read_csv("exp5_sensitivity.csv")

fig, (ax1, ax2, ax3) = plt.subplots(1, 3, figsize=(DOUBLE_W, 2.20), dpi=300)
fig.subplots_adjust(left=0.056, right=0.942, bottom=0.20, top=0.84, wspace=0.60)

# Panel a: Ablation
order = ["HELIX-CSR", "PMA-only", "Fixed-Log+PMA", "w/o-Hysteresis", "HELIX-CSR+BIT"]
short_lbl = ["Full\nHELIX", "PMA\nOnly", "Fixed\nLog", "w/o\nHyst.", "With\nBIT"]
mops_v = [float(ab_so[s]["mops"]) for s in order]
hwm_v  = [float(ab_so[s]["hwm_gb"]) for s in order]
x = list(range(len(order)))

ax1.bar([xi - 0.18 for xi in x], mops_v, width=0.35, color="#0072B2",
        edgecolor="#222222", linewidth=0.5, label="Throughput")
ax1_r = ax1.twinx()
ax1_r.bar([xi + 0.18 for xi in x], hwm_v, width=0.35, color="#D55E00", alpha=0.88,
          edgecolor="#222222", linewidth=0.5, label="Peak RAM")

ax1_r.text(2 + 0.18, 9.7, "2.0$\\times$\nRAM", ha="center", va="bottom",
           fontsize=6.3, fontweight="bold", color="#D55E00")
ax1.text(3, 6.7, "2.46$\\times$\nthrash", ha="center", va="bottom",
         fontsize=6.2, fontweight="bold", color="#4D4D4D")
ax1.annotate("9.9$\\times$\ndrop", xy=(4 - 0.18, 0.72), xytext=(3.72, 3.2),
             ha="center", fontsize=6.2, fontweight="bold", color="#0072B2",
             bbox=lbl_bbox, arrowprops=dict(arrowstyle="->", color="#0072B2", lw=0.8))

ax1.set_xticks(x)
ax1.set_xticklabels(short_lbl, fontsize=6.5)
ax1.set_ylim(0, 12.6)
ax1_r.set_ylim(0, 15.2)
ax1.set_ylabel("Throughput (M/s)", color="#0072B2")
ax1.tick_params(axis="y", colors="#0072B2", direction="out")
ax1_r.set_ylabel("Peak VmHWM (GB)", color="#D55E00")
ax1_r.tick_params(axis="y", colors="#D55E00", direction="out")
ax1_r.spines["top"].set_visible(False)
ax1_r.spines["left"].set_visible(False)
ax1_r.spines["right"].set_color("#D55E00")
ax1_r.spines["right"].set_linewidth(0.75)
ax1.set_title("Ablation (StackOv. 63.5M)")
style_ax(ax1)
panel_tag(ax1, "a", x=-0.20)
h1, l1 = ax1.get_legend_handles_labels()
h2, l2 = ax1_r.get_legend_handles_labels()
ax1.legend(h1 + h2, l1 + l2, loc="upper center", ncol=2, fontsize=6.5, columnspacing=0.7)

# Panel b: Sensitivity to theta_on
s_th = rows5[0:6]
th_vals = [float(r["theta_hot"]) for r in s_th]
ax2.axvline(16, color="#666666", linestyle=":", linewidth=0.9, zorder=1)
ax2.plot(th_vals, [float(r["mops"]) for r in s_th],
         color="#0072B2", linestyle="-", marker="o", label="Throughput")
ax2_r = ax2.twinx()
ax2_r.plot(th_vals, [float(r["hot_ratio"]) * 100 for r in s_th],
           color="#D55E00", linestyle="--", marker="s", label="Hot ratio")

ax2.text(18.0, 6.20, "Default\n($\\theta_{\\mathrm{on}}{=}16$)", fontsize=6.4,
         color="#333333", fontweight="bold", va="bottom")
ax2.set_xscale("log", base=2)
ax2.set_xticks(th_vals)
ax2.set_xticklabels([str(int(v)) for v in th_vals])
ax2.set_xlabel(r"Hot threshold $\theta_{\mathrm{on}}$")
ax2.set_ylabel("Throughput (M/s)", color="#0072B2")
ax2.tick_params(axis="y", colors="#0072B2", direction="out")
ax2_r.set_ylabel("Hot-routed edges (%)", color="#D55E00")
ax2_r.tick_params(axis="y", colors="#D55E00", direction="out")
ax2_r.spines["top"].set_visible(False)
ax2_r.spines["left"].set_visible(False)
ax2_r.spines["right"].set_color("#D55E00")
ax2_r.spines["right"].set_linewidth(0.75)
ax2.set_title(r"Sensitivity to $\theta_{\mathrm{on}}$ (20M)")
ax2.set_ylim(6.0, 9.2)
ax2_r.set_ylim(0, 98)
style_ax(ax2)
panel_tag(ax2, "b", x=-0.20)
h2a, l2a = ax2.get_legend_handles_labels()
h2b, l2b = ax2_r.get_legend_handles_labels()
ax2.legend(h2a + h2b, l2a + l2b, loc="upper right", fontsize=6.5)

# Panel c: Sensitivity to Log Size L
s_lc = rows5[10:14]
lc_vals = [float(r["log_cap"]) for r in s_lc]
ax3.axvline(128, color="#666666", linestyle=":", linewidth=0.9, zorder=1)
ax3.plot(lc_vals, [float(r["mops"]) for r in s_lc],
         color="#0072B2", linestyle="-", marker="o", label="Throughput")
ax3_r = ax3.twinx()
ax3_r.plot(lc_vals, [float(r["write_amp"]) for r in s_lc],
           color="#009E73", linestyle="-.", marker="^", label="Write amp.")

ax3.annotate("+21% M/s\n$-$38% WA", xy=(256, 7.94), xytext=(48, 8.02),
             fontsize=6.4, fontweight="bold", color="#0072B2",
             arrowprops=dict(arrowstyle="->", color="#0072B2", lw=0.8))
ax3.text(138, 5.58, "Default\n($L{=}128$)", fontsize=6.4,
         color="#333333", fontweight="bold", va="bottom")
ax3.set_xscale("log", base=2)
ax3.set_xticks(lc_vals)
ax3.set_xticklabels([str(int(v)) for v in lc_vals])
ax3.set_xlabel(r"Micro-log capacity $L$")
ax3.set_ylabel("Throughput (M/s)", color="#0072B2")
ax3.tick_params(axis="y", colors="#0072B2", direction="out")
ax3_r.set_ylabel(r"Write amp. ($\times$)", color="#009E73")
ax3_r.tick_params(axis="y", colors="#009E73", direction="out")
ax3_r.spines["top"].set_visible(False)
ax3_r.spines["left"].set_visible(False)
ax3_r.spines["right"].set_color("#009E73")
ax3_r.spines["right"].set_linewidth(0.75)
ax3.set_title(r"Sensitivity to log size $L$ (20M)")
ax3.set_ylim(5.4, 9.2)
ax3_r.set_ylim(1.25, 3.25)
style_ax(ax3)
panel_tag(ax3, "c", x=-0.20)
h3a, l3a = ax3.get_legend_handles_labels()
h3b, l3b = ax3_r.get_legend_handles_labels()
ax3.legend(h3a + h3b, l3a + l3b, loc="lower left", fontsize=6.5)

fig.savefig(f"{OUT}/fig_ablation_sensitivity.pdf")
plt.close(fig)


# =============================================================================
# Fig 6 (Exp-6): Memory Progression & Visibility Latency (7.16 x 2.22 in)
# =============================================================================
rows6 = read_csv("exp6_memory_vis.csv")
fig, (ax1, ax2, ax3) = plt.subplots(1, 3, figsize=(DOUBLE_W, 2.22), dpi=300)
fig.subplots_adjust(left=0.068, right=0.985, bottom=0.19, top=0.79, wspace=0.33)

# Panel a: StackOverflow 10M Memory
for sys_name in sys_order:
    st = STYLE[sys_name]
    pts = [r for r in rows6 if r["record_type"] == "MEM"
           and r["dataset"] == "stackoverflow_10M" and r["system"] == sys_name]
    pts.sort(key=lambda r: float(r["col4"]))
    ax1.plot([float(r["col4"]) for r in pts], [float(r["col5"]) for r in pts],
             label=sys_name, color=st["color"], linestyle=st["ls"], marker=st["mk"])

ax1.annotate("$-$42% vs. Teseo\n$-$17% vs. LiveGraph",
             xy=(100, 0.984), xytext=(10, 1.56),
             fontsize=6.4, fontweight="bold", color=STYLE["HELIX-CSR"]["color"],
             arrowprops=dict(arrowstyle="->", color=STYLE["HELIX-CSR"]["color"], lw=0.8))
ax1.set_xlabel("Ingestion progress (%)")
ax1.set_ylabel("Physical VmRSS (GB)")
ax1.set_title("Memory (StackOv. 10M)")
ax1.set_xticks([20, 40, 60, 80, 100])
ax1.set_ylim(0.25, 2.02)
style_ax(ax1)
panel_tag(ax1, "a")

# Panel b: Twitter 20M Memory
for sys_name in sys_order:
    st = STYLE[sys_name]
    pts = [r for r in rows6 if r["record_type"] == "MEM"
           and r["dataset"] == "twitter_20M" and r["system"] == sys_name]
    pts.sort(key=lambda r: float(r["col4"]))
    ax2.plot([float(r["col4"]) for r in pts], [float(r["col5"]) for r in pts],
             color=st["color"], linestyle=st["ls"], marker=st["mk"])

ax2.annotate("$-$18% peak\nvs. Teseo",
             xy=(100, 5.32), xytext=(14, 5.35),
             fontsize=6.5, fontweight="bold", color=STYLE["HELIX-CSR"]["color"],
             arrowprops=dict(arrowstyle="->", color=STYLE["HELIX-CSR"]["color"], lw=0.8))
ax2.set_xlabel("Ingestion progress (%)")
ax2.set_ylabel("Physical VmRSS (GB)")
ax2.set_title("Memory (Twitter 20M)")
ax2.set_xticks([20, 40, 60, 80, 100])
ax2.set_ylim(0.5, 6.6)
style_ax(ax2)
panel_tag(ax2, "b")

# Panel c: Visibility Latency Percentiles
pct_labels = ["P50", "P90", "P95", "P99", "P99.9"]
x = list(range(len(pct_labels)))
for sys_name in sys_order:
    st = STYLE[sys_name]
    r = [row for row in rows6 if row["record_type"] == "VIS"
         and row["dataset"] == "stackoverflow_10M" and row["system"] == sys_name][0]
    vals = [float(r["col4"]), float(r["col5"]), float(r["col6"]), float(r["col7"]), float(r["col8"])]
    ax3.plot(x, vals, color=st["color"], linestyle=st["ls"], marker=st["mk"])

ax3.annotate("0.79 $\\mu$s P99\n(16$\\times$ vs. Radix,\n 66$\\times$ vs. LiveG.)",
             xy=(3, 0.791), xytext=(0.12, 0.72),
             fontsize=6.2, fontweight="bold", color=STYLE["HELIX-CSR"]["color"],
             va="bottom",
             arrowprops=dict(arrowstyle="->", color=STYLE["HELIX-CSR"]["color"], lw=0.8))
ax3.set_yscale("log")
ax3.set_xticks(x)
ax3.set_xticklabels(pct_labels)
ax3.set_xlabel("Latency percentile")
ax3.set_ylabel(r"Visibility latency ($\mu$s)")
ax3.set_title("Visibility latency (10M)")
ax3.set_ylim(0.12, 260)
style_ax(ax3)
panel_tag(ax3, "c")

h1, l1 = ax1.get_legend_handles_labels()
fig.legend(h1, l1, loc="upper center", bbox_to_anchor=(0.50, 0.995), ncol=4)
fig.savefig(f"{OUT}/fig_memory_vis.pdf")
plt.close(fig)


# =============================================================================
# Fig 7 (Section V-B): Epoch-Coupled Deferred DelIndex Reclamation (3.50 x 2.55 in)
# Aligned to NPG sans-serif 7-8 pt typography & low-saturation Okabe-Ito fills
# =============================================================================
fig, ax = plt.subplots(figsize=(SINGLE_W, 2.55), dpi=300)
fig.subplots_adjust(left=0.01, right=0.99, bottom=0.02, top=0.98)
ax.set_xlim(0.0, 11.45)
ax.set_ylim(-0.42, 4.10)
ax.axis("off")

lanes = [
    (3.30, "Writer"),
    (2.25, "Reader\n(r=100)"),
    (1.22, "Bg\nMerger"),
    (0.24, "DelIndex\n& RCU"),
]
for y, lbl in lanes:
    ax.plot([1.45, 11.28], [y, y], color="#D9D9D9", linewidth=0.75, zorder=1)
    ax.text(1.34, y, lbl, ha="right", va="center", fontsize=7.0, fontweight="bold", color="#111111")

ARROW_SOLID = dict(arrowstyle="-|>,head_length=0.40,head_width=0.19", color="#222222", lw=0.85,
                   shrinkA=0, shrinkB=0, mutation_scale=9.5)
ARROW_BLUE  = dict(arrowstyle="-|>,head_length=0.40,head_width=0.19", color="#0072B2", lw=0.85,
                   shrinkA=0, shrinkB=0, mutation_scale=9.5)
ARROW_BI    = dict(arrowstyle="<|-|>,head_length=0.38,head_width=0.18", color="#0072B2", lw=0.85,
                   shrinkA=0, shrinkB=0, mutation_scale=9.5)

# Bottom execution time axis
ax.annotate("", xy=(11.32, -0.25), xytext=(1.45, -0.25), arrowprops=ARROW_SOLID)
ax.text(6.38, -0.34, "Execution time (t)", ha="center", va="top", fontsize=7.0, color="#111111")


def draw_box(x, y, w, h, text, fc="#F2F2F2", ec="#4D4D4D", lw=0.85, fs=6.2, bold=False):
    p = FancyBboxPatch((x, y - h / 2), w, h, boxstyle="round,pad=0.04,rounding_size=0.07",
                       facecolor=fc, edgecolor=ec, linewidth=lw, zorder=4)
    ax.add_patch(p)
    ax.text(x + w / 2, y, text, ha="center", va="center", fontsize=fs,
            fontweight="bold" if bold else "normal", color="#111111", zorder=5)


# 1. Writer lane (NPG warm orange tint)
draw_box(1.55, 3.30, 1.75, 0.48, "Delete(e)\nseq = 50",
         fc="#FDF0E6", ec="#D55E00", bold=True, fs=6.3)
ax.plot([2.42, 2.42], [3.04, 0.62], color="#D55E00", lw=0.85, ls="--", zorder=2)
ax.annotate("", xy=(2.42, 0.45), xytext=(2.42, 0.72),
            arrowprops=dict(arrowstyle="-|>,head_length=0.40,head_width=0.19",
                            color="#D55E00", lw=0.85, shrinkA=0, shrinkB=0, mutation_scale=9.5),
            zorder=3)

# 2. Reader lane (NPG cool blue tint)
rcu_bg = Rectangle((2.72, 1.88), 4.84, 0.74, facecolor="#E6F2F8", edgecolor="#0072B2",
                   linewidth=0.75, linestyle=":", zorder=2)
ax.add_patch(rcu_bg)
ax.text(5.12, 2.68, r"RCU Read Section (Epoch $E_k$, $\mathrm{Chunk}_{\mathrm{old}}$)",
        ha="center", va="bottom", fontsize=5.8, style="italic", color="#005585")

draw_box(2.84, 2.25, 1.98, 0.48, "Enter $E_k$\nLoad $\\mathrm{Chunk}_{\\mathrm{old}}$",
         fc="white", ec="#0072B2", fs=6.1)
draw_box(5.14, 2.25, 2.30, 0.50, "Scan $e \\rightarrow$ Probe\n$50 \\leq 100$: Filtered!",
         fc="#D2E8F5", ec="#0072B2", bold=True, fs=6.1)

# 3. Bg Merger lane (NPG neutral gray)
draw_box(2.84, 1.22, 3.18, 0.50, "Build $\\mathrm{Chunk}_{\\mathrm{new}}$ (no $e$)\nCAS dir ($r_{\\min}{=}100 > 50$)",
         fc="#F2F2F2", ec="#4D4D4D", fs=5.9)

ax.annotate("", xy=(5.10, 0.46), xytext=(4.62, 0.94), arrowprops=ARROW_SOLID, zorder=5)
ax.text(3.66, 0.72, "Defer ($\\mathrm{Chunk}_{\\mathrm{old}}$,\nDelIndex[$e$]) to $E_k$",
        ha="center", va="center", fontsize=5.8, color="#222222",
        bbox=dict(boxstyle="round,pad=0.08", fc="white", ec="none", alpha=0.92))

# Reader Probe <-> DelIndex
ax.annotate("", xy=(6.56, 0.46), xytext=(6.56, 1.94), arrowprops=ARROW_BI, zorder=5)
ax.text(7.16, 1.22, "Probe\nDelIndex", ha="center", va="center", fontsize=5.8, style="italic",
        color="#005585", bbox=dict(boxstyle="round,pad=0.08", fc="white", ec="none", alpha=0.92))

# 4. DelIndex & RCU lane (NPG orange-tinted retained tombstone)
ret_bar = Rectangle((1.75, 0.04), 5.81, 0.40, facecolor="#FDF0E6", edgecolor="#D55E00",
                    linewidth=0.85, zorder=3)
ax.add_patch(ret_bar)
ax.text(4.655, 0.24, "DelIndex[$e$]=50 Retained (Early Erase Blocked)",
        ha="center", va="center", fontsize=5.9, fontweight="bold", color="#111111", zorder=5)

# Grace Period vertical dashed line
ax.plot([7.84, 7.84], [-0.15, 3.62], color="#222222", linewidth=1.0, linestyle="--", zorder=6)
ax.text(7.84, 3.68, "Grace Period End\n(all $E_k$ readers exit)", ha="center", va="bottom",
        fontsize=6.3, fontweight="bold", color="#111111")

# Safe Reclamation box (NPG green tint)
draw_box(8.34, 0.24, 2.90, 0.62, "Safe RCU Reclaim:\nFree $\\mathrm{Chunk}_{\\mathrm{old}}$ &\nErase DelIndex[$e$]",
         fc="#E6F5F0", ec="#009E73", lw=0.95, fs=6.0, bold=True)

ax.annotate("", xy=(8.28, 0.24), xytext=(7.58, 0.24), arrowprops=ARROW_SOLID, zorder=7)

# Callout box on right
ax.text(9.78, 2.25, "Prevents ghost edge\nresurrection for\n$r=100$ reader",
        ha="center", va="center", fontsize=6.0, style="italic", color="#00664B",
        bbox=dict(boxstyle="round,pad=0.20", fc="#E6F5F0", ec="#009E73", lw=0.65, ls="--"))

fig.savefig(f"{OUT}/fig_delindex_reclamation.pdf")
plt.close(fig)

print("All 7 NPG publication-grade PDF figures generated successfully!")
